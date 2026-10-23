// context_frame.cpp - 每帧的命令录制与提交：BeginFrame/EndFrame/AbortFrame、顶点缓冲、裁剪与五条绘制入口
#include "context_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace vu
{
using namespace detail;

namespace
{

// 把一笔绘制的顶点写进本帧的顶点缓冲并返回它的缓冲与偏移；装不下就换一块更大的，旧的一块要留到
// 本槽位的 fence 被等待过（本帧已记下的命令仍引用着它）；换缓冲失败抛 vu::Error，所以每一笔绘制都可能抛
void AllocVertices(VulkanContextState& s, const void* data, std::size_t bytes,
                          VkBuffer* out_buffer, VkDeviceSize* out_offset)
{
    const uint32_t frame = s.current_frame;
    const VkDeviceSize aligned = (s.vertex_cursor + 3) & ~VkDeviceSize(3);
    if (aligned + bytes > s.vertex_buffers[frame].capacity)
    {
        VkDeviceSize size =
            std::max<VkDeviceSize>(aligned + bytes, s.vertex_buffers[frame].capacity * 2);
        ReplaceVertexBuffer(s, frame, std::max<VkDeviceSize>(size, 64 * 1024));
        // 新的一块是空的，本帧后面的顶点从偏移 0 起；先前那些绘制指向的仍是旧的一块里的偏移
        s.vertex_cursor = 0;
    }

    const VkDeviceSize offset = (s.vertex_cursor + 3) & ~VkDeviceSize(3);
    memcpy((char*)s.vertex_buffers[frame].mapped + offset, data, bytes);
    *out_buffer = s.vertex_buffers[frame].buffer;
    *out_offset = offset;
    s.vertex_cursor = offset + bytes;
}

// 三条 Draw* 入口共用的尾巴：把顶点写进本帧缓冲、绑定管线与顶点流、推送 uniform 并发出一次绘制；
// 只有字体管线绑定描述符集，VK_NULL_HANDLE 就跳过
void DrawPushedGeometry(VulkanContextState& s, VkPipeline pipeline, VkPipelineLayout layout,
                               VkDescriptorSet descriptor, const void* vertices,
                               std::size_t vertex_bytes, int vertex_count, const void* push,
                               uint32_t push_size)
{
    if (!s.frame_active)
    {
#ifndef NDEBUG
        if (!s.warned_outside_frame)
        {
            fprintf(stderr,
                    "visual_ui: draw called outside BeginFrame/EndFrame; the draw is dropped\n");
            s.warned_outside_frame = true;
        }
#endif
        return;
    }
    if (vertex_count <= 0 || !vertices)
        return;

    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    AllocVertices(s, vertices, vertex_bytes, &buffer, &offset);

    VkCommandBuffer cmd = s.command_buffers[s.current_frame];

    // 动态裁剪只在变化时设置一次；命令缓冲内的状态会一直生效到下一次设置
    if (s.scissor_dirty)
    {
        vkCmdSetScissor(cmd, 0, 1, &s.scissor);
        s.scissor_dirty = false;
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    if (descriptor != VK_NULL_HANDLE)
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptor, 0,
                                nullptr);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       push_size, push);
    vkCmdDraw(cmd, (uint32_t)vertex_count, 1, 0, 0);
}

// 先同步整个设备再重建交换链：标脏与过期两条路径共用
static void RecreateSwapchain(VulkanContextState& s)
{
    Check(vkDeviceWaitIdle(s.device), "Cannot wait for the device");
    CreateSwapchain(s);
}

} // namespace

// 开始一帧：等待本槽位的 fence、获取一张交换链图像、开启渲染通道
bool VulkanContextImpl::BeginFrame()
{
    VulkanContextState& s = *state_;
    if (s.surface == VK_NULL_HANDLE || s.device == VK_NULL_HANDLE)
        return false;
    if (s.frame_active)
        throw UsageError("BeginFrame called while a frame is active");

    const uint32_t frame = s.current_frame;
    const VkFence frame_fence = s.frame_fences[frame].Get();
    Check(vkWaitForFences(s.device, 1, &frame_fence, VK_TRUE, UINT64_MAX),
          "Cannot wait for the frame fence");

    // 本槽位上次换下的顶点缓冲现在可以释放了：它的 fence 刚被等待过，没有命令还引用它们
    s.retired_vertex_buffers[frame].clear();

    // AbortFrame 丢掉了 image_available 的等待方，先换一套干净的同步对象再 acquire
    if (s.frame_sync_dirty[frame])
    {
        if (!RebuildFrameSync(s, frame))
            throw Error("Cannot rebuild the frame synchronization objects");
        s.frame_sync_dirty[frame] = false;
    }

    if (s.swapchain_dirty || s.swapchain == VK_NULL_HANDLE)
        RecreateSwapchain(s);

    VkResult acquire =
        vkAcquireNextImageKHR(s.device, s.swapchain, UINT64_MAX, s.image_available[frame],
                              VK_NULL_HANDLE, &s.image_index);
    if (acquire == VK_ERROR_OUT_OF_DATE_KHR)
    {
        // 过期：图像没拿到、信号量也没点亮，重建后原样重试一次
        RecreateSwapchain(s);
        acquire = vkAcquireNextImageKHR(s.device, s.swapchain, UINT64_MAX, s.image_available[frame],
                                        VK_NULL_HANDLE, &s.image_index);
    }
    // SUBOPTIMAL 是成功码：本帧照常画，只标脏让下一帧重建；不在本帧重建，避免对已点亮的 image_available 再次 acquire
    else if (acquire == VK_SUBOPTIMAL_KHR) s.swapchain_dirty = true;

    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR)
        return false;

    VkCommandBuffer cmd = s.command_buffers[frame];
    Check(vkResetCommandBuffer(cmd, 0), "Cannot reset the command buffer");

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS)
    {
        // acquire 已点亮本槽位的信号量；不重建的话下一帧会拿它再次 acquire
        throw Error(RebuildFrameSync(s, frame)
                        ? "Cannot begin the command buffer"
                        : "Cannot begin the command buffer nor rebuild its sync objects");
    }

    VkClearValue clear{};
    clear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = s.render_pass;
    pass.framebuffer = s.framebuffers[s.image_index];
    pass.renderArea = {{0, 0}, s.swapchain_extent};
    pass.clearValueCount = 1;
    pass.pClearValues = &clear;
    vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.width = (float)s.swapchain_extent.width;
    viewport.height = (float)s.swapchain_extent.height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);

    // 每帧从整张图像开始；第一笔绘制前由 DrawPushedGeometry 真正下发一次
    s.scissor = VkRect2D{{0, 0}, s.swapchain_extent};
    s.scissor_dirty = true;

    s.vertex_cursor = 0;
    s.frame_active = true;
    return true;
}

// 结束一帧：关闭渲染通道、提交并呈现
void VulkanContextImpl::EndFrame()
{
    SubmitFrame(nullptr);
}

// 结束一帧并把刚画完的图像读回 CPU（BGRA8）；只给离屏测试用
std::vector<unsigned char> VulkanContextImpl::EndFrameAndReadPixels()
{
    if (!state_->readback_enabled)
        throw UsageError("Readback is not enabled for this layer");
    std::vector<unsigned char> pixels;
    SubmitFrame(&pixels);
    return pixels;
}

// EndFrame 与测试读回共用：关渲染通道、可选地拷回图像、提交并呈现
void VulkanContextImpl::SubmitFrame(std::vector<unsigned char>* readback)
{
    VulkanContextState& s = *state_;
    if (!s.frame_active)
        return;

    const uint32_t frame = s.current_frame;
    VkCommandBuffer cmd = s.command_buffers[frame];

    vkCmdEndRenderPass(cmd);

    // 读回路径在同一张命令缓冲里把图像转到 TRANSFER_SRC、拷进宿主机可见的缓冲、再转回 PRESENT_SRC
    VulkanContextState::BufferAllocation readback_buffer;
    if (readback)
    {
        const VkDeviceSize size =
            (VkDeviceSize)s.swapchain_extent.width * s.swapchain_extent.height * 4;
        readback_buffer = CreateBuffer(s.physical, s.device, size,
                                       VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        const VkImage image = s.swapchain_images[s.image_index];
        TransitionImage(cmd, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0,
                        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {s.swapchain_extent.width, s.swapchain_extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               readback_buffer.buffer, 1, &region);

        TransitionImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
    {
        s.frame_active = false;
        throw Error(RebuildFrameSync(s, frame)
                        ? "Cannot end the command buffer"
                        : "Cannot end the command buffer nor rebuild its sync objects");
    }

    VkSemaphore wait_semaphore = s.image_available[frame];
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphore signal_semaphore = s.render_finished[s.image_index];

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &wait_semaphore;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &signal_semaphore;

    // fence 在这里重置、由提交点亮，所以提前 return 绝不会留下一盏永远不亮的 fence
    const VkFence frame_fence = s.frame_fences[frame].Get();
    if (vkResetFences(s.device, 1, &frame_fence) != VK_SUCCESS)
    {
        s.frame_active = false;
        throw Error(RebuildFrameSync(s, frame)
                        ? "Cannot reset the frame fence"
                        : "Cannot reset the frame fence nor rebuild its sync objects");
    }
    if (vkQueueSubmit(s.queue, 1, &submit, s.frame_fences[frame]) != VK_SUCCESS)
    {
        s.frame_active = false;
        throw Error(RebuildFrameSync(s, frame)
                        ? "Cannot submit the frame"
                        : "Cannot submit the frame nor rebuild its sync objects");
    }

    if (readback)
    {
        Check(vkWaitForFences(s.device, 1, &frame_fence, VK_TRUE, UINT64_MAX),
              "Cannot wait for the readback");
        const std::size_t size =
            (std::size_t)s.swapchain_extent.width * s.swapchain_extent.height * 4;
        readback->resize(size);
        memcpy(readback->data(), readback_buffer.mapped, size);
    }

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &signal_semaphore;
    present.swapchainCount = 1;
    const VkSwapchainKHR swapchain = s.swapchain.Get();
    present.pSwapchains = &swapchain;
    present.pImageIndices = &s.image_index;

    const VkResult present_result = vkQueuePresentKHR(s.queue, &present);
    if (present_result == VK_ERROR_OUT_OF_DATE_KHR || present_result == VK_SUBOPTIMAL_KHR)
        s.swapchain_dirty = true;

    // 这一帧已经进队列，采样过图集的提交编号从这里开始算
    ++s.submit_count;

    // 下一帧取下一个槽位
    s.frame_active = false;
    s.current_frame = (s.current_frame + 1) % kFramesInFlight;

    if (present_result != VK_SUCCESS && present_result != VK_SUBOPTIMAL_KHR &&
        present_result != VK_ERROR_OUT_OF_DATE_KHR)
    {
        // 本帧已经提交，状态先推进再抛，调用方重试 EndFrame 时不会重复提交
        s.swapchain_dirty = true;
        throw Error("Cannot present the frame");
    }
}

// 放弃本帧：关掉渲染通道但不提交；该槽位的 image_available 可能已点亮，下一帧先重建同步对象
void VulkanContextImpl::AbortFrame()
{
    VulkanContextState& s = *state_;
    if (!s.frame_active)
        return;

    const uint32_t frame = s.current_frame;
    VkCommandBuffer cmd = s.command_buffers[frame];
    vkCmdEndRenderPass(cmd);
    vkEndCommandBuffer(cmd);

    s.frame_active = false;
    s.frame_sync_dirty[frame] = true;
}

// 圆角矩形与描边
void VulkanContextImpl::DrawShape(const float* verts6x2, const UiRect& u)
{
    VulkanContextState& s = *state_;

    PushRect push{};
    push.resolution = MakeVec2(s.resolution_w, s.resolution_h);
    push.rect_pos = u.rect_pos;
    push.rect_size = u.rect_size;
    push.radius = u.radius;
    push.color = u.color;
    push.border_color = u.border_color;
    push.border_width = u.border_width;

    DrawPushedGeometry(s, s.rect_pipeline, s.shape_layout, VK_NULL_HANDLE, verts6x2,
                       6 * 2 * sizeof(float), 6, &push, sizeof(push));
}

// 阴影
void VulkanContextImpl::DrawShadow(const float* verts6x2, const UiShadow& u)
{
    VulkanContextState& s = *state_;

    PushShadow push{};
    push.resolution = MakeVec2(s.resolution_w, s.resolution_h);
    push.rect_pos = u.rect_pos;
    push.rect_size = u.rect_size;
    push.radius = u.radius;
    push.shadow_color = u.shadow_color;
    push.shadow_spread = u.shadow_spread;

    DrawPushedGeometry(s, s.shadow_pipeline, s.shape_layout, VK_NULL_HANDLE, verts6x2,
                       6 * 2 * sizeof(float), 6, &push, sizeof(push));
}

// 线段：距离在片元着色器里按两个端点算，所以顶点流只是盖住整条线的矩形
void VulkanContextImpl::DrawLine(const float* verts6x2, const UiLine& u)
{
    VulkanContextState& s = *state_;

    PushLine push{};
    push.resolution = MakeVec2(s.resolution_w, s.resolution_h);
    push.p0 = u.p0;
    push.p1 = u.p1;
    push.color = u.color;
    push.thickness = u.thickness;

    DrawPushedGeometry(s, s.line_pipeline, s.shape_layout, VK_NULL_HANDLE, verts6x2,
                       6 * 2 * sizeof(float), 6, &push, sizeof(push));
}

// 文字：整串一次性上传并提交
void VulkanContextImpl::DrawFont(const float* verts, int vertex_count, AtlasTexture* texture,
                                        const UiText& u)
{
    VulkanContextState& s = *state_;
    if (!texture)
        return;

    // 本帧的绘制命令已引用这块图集：记下它，改写像素前的同步与淘汰检查都靠这一条
    texture->touch_submit[s.current_frame] = s.submit_count + 1;

    PushText push{};
    push.resolution = MakeVec2(s.resolution_w, s.resolution_h);
    push.text_color = u.text_color;

    DrawPushedGeometry(s, s.font_pipeline, s.font_layout, texture->set, verts,
                       (std::size_t)vertex_count * 4 * sizeof(float), vertex_count, &push,
                       sizeof(push));
}

// 图像：与文字共用顶点布局、描述符集与 push constant 排布，只换一条片元着色器
void VulkanContextImpl::DrawImage(const float* verts, int vertex_count, AtlasTexture* texture,
                                  const UiImage& u)
{
    VulkanContextState& s = *state_;
    if (!texture)
        return;

    // 与文字一样：改写这张纹理的像素前，先等采样过它的已提交帧
    texture->touch_submit[s.current_frame] = s.submit_count + 1;

    PushImage push{};
    push.resolution = MakeVec2(s.resolution_w, s.resolution_h);
    push.tint = u.tint;

    DrawPushedGeometry(s, s.image_pipeline, s.font_layout, texture->set, verts,
                       (std::size_t)vertex_count * 4 * sizeof(float), vertex_count, &push,
                       sizeof(push));
}

// 记录整张图像的像素尺寸
void VulkanContextImpl::SetResolution(float w, float h)
{
    state_->resolution_w = w;
    state_->resolution_h = h;
}

// 设置动态裁剪：矩形先四边取整，再夹到 drawable 范围内；空矩形裁掉全部绘制
void VulkanContextImpl::SetScissor(const Rect& rect)
{
    VulkanContextState& s = *state_;
    const int32_t max_w = (int32_t)s.swapchain_extent.width;
    const int32_t max_h = (int32_t)s.swapchain_extent.height;

    int32_t left = (int32_t)std::floor(rect.x + 0.5f);
    int32_t top = (int32_t)std::floor(rect.y + 0.5f);
    int32_t right = (int32_t)std::floor(rect.x + rect.w + 0.5f);
    int32_t bottom = (int32_t)std::floor(rect.y + rect.h + 0.5f);

    left = std::max<int32_t>(0, std::min(left, max_w));
    top = std::max<int32_t>(0, std::min(top, max_h));
    right = std::max<int32_t>(0, std::min(right, max_w));
    bottom = std::max<int32_t>(0, std::min(bottom, max_h));
    if (right < left)
        right = left;
    if (bottom < top)
        bottom = top;

    const VkRect2D scissor{{left, top},
                           {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
    if (scissor.offset.x != s.scissor.offset.x || scissor.offset.y != s.scissor.offset.y ||
        scissor.extent.width != s.scissor.extent.width ||
        scissor.extent.height != s.scissor.extent.height)
    {
        s.scissor = scissor;
        s.scissor_dirty = true;
    }
}

} // namespace vu
