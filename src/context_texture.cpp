// context_texture.cpp - 单通道字形图集：建纹理、在飞判定、批量像素上传与释放
#include "context_internal.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace vu
{
using namespace detail;

// 单通道字形图集：每像素 1 字节
std::unique_ptr<AtlasTexture> VulkanContextImpl::CreateTextureR8(int width, int height)
{
    return CreateTexture(width, height, VK_FORMAT_R8_UNORM, 1);
}

// RGBA8 图像：每像素 4 字节，像素按 sRGB 编码传入
std::unique_ptr<AtlasTexture> VulkanContextImpl::CreateTextureRGBA8(int width, int height)
{
    return CreateTexture(width, height, VK_FORMAT_R8G8B8A8_UNORM, 4);
}

// 建一块纹理：设备本地内存加一个可采样的视图，外加一个从池里取来、已写好采样器的描述符集
std::unique_ptr<AtlasTexture> VulkanContextImpl::CreateTexture(int width, int height, VkFormat format,
                                                               int bytes_per_pixel)
{
    VulkanContextState& s = *state_;
    if (s.device == VK_NULL_HANDLE || width <= 0 || height <= 0)
        throw UsageError("Cannot create a texture without a device");

    // 纹理拥有它建起来的一切；下面任何失败都只是丢掉指针，析构会释放已建的那部分
    std::unique_ptr<AtlasTexture> atlas =
        std::make_unique<AtlasTexture>(s.device, s.descriptor_pool, s.queue);
    atlas->width = width;
    atlas->height = height;
    atlas->format = format;
    atlas->bytes_per_pixel = bytes_per_pixel;

    VkImageCreateInfo image_ci{};
    image_ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_ci.imageType = VK_IMAGE_TYPE_2D;
    image_ci.format = format;
    image_ci.extent = {(uint32_t)width, (uint32_t)height, 1};
    image_ci.mipLevels = 1;
    image_ci.arrayLayers = 1;
    image_ci.samples = VK_SAMPLE_COUNT_1_BIT;
    image_ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image_ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image_ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(s.device, &image_ci, nullptr, atlas->image.Put()) != VK_SUCCESS)
        throw Error("Cannot create the atlas image");

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(s.device, atlas->image, &req);
    const uint32_t memory_type =
        FindMemoryType(s.physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memory_type == kNoMemoryType)
    {
        char msg[128];
        snprintf(msg, sizeof(msg), "No device local memory type for the atlas (type bits 0x%x)",
                 req.memoryTypeBits);
        throw Error(msg);
    }

    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type;
    if (vkAllocateMemory(s.device, &ai, nullptr, atlas->memory.Put()) != VK_SUCCESS)
        throw Error("Cannot allocate the atlas memory");
    if (vkBindImageMemory(s.device, atlas->image, atlas->memory, 0) != VK_SUCCESS)
        throw Error("Cannot bind the atlas memory");

    VkImageViewCreateInfo view_ci{};
    view_ci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_ci.image = atlas->image;
    view_ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_ci.format = format;
    view_ci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(s.device, &view_ci, nullptr, atlas->view.Put()) != VK_SUCCESS)
        throw Error("Cannot create the atlas image view");

    VkDescriptorSetAllocateInfo set_ai{};
    set_ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_ai.descriptorPool = s.descriptor_pool;
    set_ai.descriptorSetCount = 1;
    const VkDescriptorSetLayout font_set_layout = s.font_set_layout.Get();
    set_ai.pSetLayouts = &font_set_layout;
    VkResult set_result = vkAllocateDescriptorSets(s.device, &set_ai, atlas->set.Put());
    if (set_result == VK_ERROR_OUT_OF_POOL_MEMORY || set_result == VK_ERROR_FRAGMENTED_POOL)
    {
        GrowDescriptorPool(s);
        set_ai.descriptorPool = s.descriptor_pool;
        set_result = vkAllocateDescriptorSets(s.device, &set_ai, atlas->set.Put());
    }
    if (set_result != VK_SUCCESS)
        throw Error("Cannot allocate the atlas descriptor set");

    VkDescriptorImageInfo image_info{};
    image_info.sampler = s.atlas_sampler;
    image_info.imageView = atlas->view;
    image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = atlas->set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image_info;
    vkUpdateDescriptorSets(s.device, 1, &write, 0, nullptr);

    return atlas;
}

// 这张图集是否被某个可能仍在执行的提交采样过；正在录制的这一帧也算在内（它已记下采样这张图集的命令），
// 所以刚被画过的图集既不该改写也不该被淘汰
bool VulkanContextImpl::TextureInFlight(const AtlasTexture* texture) const
{
    if (!texture)
        return false;

    const VulkanContextState& s = *state_;
    const uint64_t pending = s.submit_count + 1;
    for (int i = 0; i < kFramesInFlight; ++i)
    {
        if (texture->touch_submit[i] != 0 &&
            texture->touch_submit[i] + (kFramesInFlight - 1) >= pending)
            return true;
    }
    return false;
}

// 等采样过这张图集的已提交帧全部完成；本次调用之前记下的提交才需要等，队列里其它工作不受影响
void VulkanContextImpl::WaitForSamplingFrames(const AtlasTexture* atlas)
{
    VulkanContextState& s = *state_;
    const uint64_t pending = s.submit_count + 1;
    for (int i = 0; i < kFramesInFlight; ++i)
    {
        if (atlas->touch_submit[i] != 0 &&
            atlas->touch_submit[i] + (kFramesInFlight - 1) >= pending)
        {
            const VkFence frame_fence = s.frame_fences[i].Get();
            Check(vkWaitForFences(s.device, 1, &frame_fence, VK_TRUE, UINT64_MAX),
                  "Cannot wait for a frame fence before the texture upload");
        }
    }
}

// 开始一批上传：重置并开始录制备用命令缓冲，一批只提交一次
void VulkanContextImpl::BeginAtlasUploads()
{
    VulkanContextState& s = *state_;
    if (s.upload_batch_active)
        throw UsageError("BeginAtlasUploads called while a batch is already active");

    Check(vkResetCommandBuffer(s.upload_command, 0), "Cannot reset the upload command buffer");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(s.upload_command, &begin), "Cannot begin the upload command buffer");

    s.upload_batch_active = true;
    s.upload_recording = true;
    s.upload_cursor = 0;
    s.upload_touched.clear();
}

// 把一块位图排进当前这一批：首次触及某页时先等采样它的提交、切到 TRANSFER_DST，再拷进暂存缓冲
void VulkanContextImpl::QueueTextureRegion(AtlasTexture* atlas, int x, int y, int w, int h,
                                           const void* data)
{
    VulkanContextState& s = *state_;
    if (!s.upload_batch_active)
        throw UsageError("QueueTextureRegion called without BeginAtlasUploads");
    if (!atlas || w <= 0 || h <= 0 || !data)
        throw UsageError("Invalid texture upload");
    if (x < 0 || y < 0 || w > atlas->width - x || h > atlas->height - y)
        throw UsageError("Texture upload rectangle exceeds the atlas");

    const VkDeviceSize bytes =
        (VkDeviceSize)w * (VkDeviceSize)h * (VkDeviceSize)atlas->bytes_per_pixel;

    // 暂存缓冲装不下就先提交这一批（提交会等它完成，之后才能换新缓冲），再把缓冲扩容
    if (s.staging_buffer.buffer == VK_NULL_HANDLE ||
        s.upload_cursor + bytes > s.staging_buffer.capacity)
    {
        if (s.upload_cursor > 0)
            SubmitUploadBatch(true);

        const VkDeviceSize want = std::max<VkDeviceSize>(s.upload_cursor + bytes, 64 * 1024);
        const VkDeviceSize capacity = std::max<VkDeviceSize>(want, s.staging_buffer.capacity * 2);
        s.staging_buffer =
            CreateBuffer(s.physical, s.device, capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    bool touched = false;
    for (const auto& entry : s.upload_touched)
    {
        if (entry.first == atlas)
        {
            touched = true;
            break;
        }
    }

    if (!touched)
    {
        // 已提交的帧可能仍在采样这张图集：只等那些（最多两帧）还在飞的提交，不排空整个队列
        WaitForSamplingFrames(atlas);
        s.upload_touched.emplace_back(atlas, atlas->layout);
        if (atlas->layout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            TransitionImage(s.upload_command, atlas->image, VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT);
        }
        else
        {
            TransitionImage(s.upload_command, atlas->image, atlas->layout,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT);
        }
        atlas->layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    }

    memcpy((char*)s.staging_buffer.mapped + s.upload_cursor, data, (std::size_t)bytes);

    VkBufferImageCopy region{};
    region.bufferOffset = s.upload_cursor;
    region.bufferRowLength = (uint32_t)w;
    region.bufferImageHeight = (uint32_t)h;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {x, y, 0};
    region.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(s.upload_command, s.staging_buffer.buffer, atlas->image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    s.upload_cursor += bytes;
}

// 结束这一批的命令并提交、等它完成；restart 为真时重置后接着录下一批
void VulkanContextImpl::SubmitUploadBatch(bool restart)
{
    VulkanContextState& s = *state_;

    for (const auto& entry : s.upload_touched)
    {
        TransitionImage(s.upload_command, entry.first->image,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    Check(vkEndCommandBuffer(s.upload_command), "Cannot end the upload command buffer");
    s.upload_recording = false;

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    const VkCommandBuffer command_buffer = s.upload_command;
    submit.pCommandBuffers = &command_buffer;

    // 等这一次拷贝自己的 fence 就够，不必排空整个队列
    const VkFence upload_fence = s.upload_fence.Get();
    if (vkResetFences(s.device, 1, &upload_fence) != VK_SUCCESS)
        throw Error(RebuildUploadFence(s) ? "Cannot reset the upload fence"
                                          : "Cannot reset the upload fence nor rebuild it");
    if (vkQueueSubmit(s.queue, 1, &submit, s.upload_fence) != VK_SUCCESS)
        throw Error(RebuildUploadFence(s) ? "Cannot submit the texture upload"
                                          : "Cannot submit the texture upload nor rebuild its fence");
    Check(vkWaitForFences(s.device, 1, &upload_fence, VK_TRUE, UINT64_MAX),
          "Cannot wait for the texture upload");

    for (const auto& entry : s.upload_touched)
        entry.first->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    s.upload_touched.clear();
    s.upload_cursor = 0;

    if (restart)
    {
        Check(vkResetCommandBuffer(s.upload_command, 0), "Cannot reset the upload command buffer");
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(s.upload_command, &begin),
              "Cannot begin the upload command buffer");
        s.upload_recording = true;
    }
}

// 是否有一批上传正在录制
bool VulkanContextImpl::AtlasUploadsActive() const
{
    return state_->upload_batch_active;
}

// 结束这一批：什么都没排进去就只收尾、不提交
void VulkanContextImpl::EndAtlasUploads()
{
    VulkanContextState& s = *state_;
    if (!s.upload_batch_active)
        return;

    if (s.upload_touched.empty())
    {
        vkEndCommandBuffer(s.upload_command);
        s.upload_recording = false;
        (void)vkResetCommandBuffer(s.upload_command, 0);
        s.upload_batch_active = false;
        s.upload_cursor = 0;
        return;
    }

    try
    {
        SubmitUploadBatch(false);
    }
    catch (...)
    {
        s.upload_batch_active = false;
        s.upload_cursor = 0;
        s.upload_touched.clear();
        throw;
    }
    s.upload_batch_active = false;
}

// 丢弃这一批：命令没有提交，图集的实际布局没变，把记录恢复成原样即可
void VulkanContextImpl::AbortAtlasUploads() noexcept
{
    VulkanContextState& s = *state_;
    if (!s.upload_batch_active)
        return;

    for (const auto& entry : s.upload_touched)
        entry.first->layout = entry.second;
    s.upload_touched.clear();
    s.upload_cursor = 0;
    if (s.upload_recording)
    {
        vkEndCommandBuffer(s.upload_command);
        s.upload_recording = false;
    }
    (void)vkResetCommandBuffer(s.upload_command, 0);
    s.upload_batch_active = false;
}

// 一次上传一块：组合成单批
// 单独上传一块区域：等价于 Begin + Queue + End；失败时丢弃这一批，不留下半截状态
void VulkanContextImpl::UpdateTexture(AtlasTexture* atlas, int x, int y, int w, int h,
                                      const void* data)
{
    BeginAtlasUploads();
    try
    {
        QueueTextureRegion(atlas, x, y, w, h, data);
        EndAtlasUploads();
    }
    catch (...)
    {
        AbortAtlasUploads();
        throw;
    }
}

void VulkanContextImpl::UpdateTextureR8(AtlasTexture* atlas, int x, int y, int w, int h,
                                        const void* data)
{
    UpdateTexture(atlas, x, y, w, h, data);
}

void VulkanContextImpl::UpdateTextureRGBA8(AtlasTexture* atlas, int x, int y, int w, int h,
                                           const void* data)
{
    UpdateTexture(atlas, x, y, w, h, data);
}

// 释放图集纹理：已提交的帧可能仍在采样这张图，所以先排空队列，再逐个销毁对象
AtlasTexture::~AtlasTexture()
{
    if (queue_ != VK_NULL_HANDLE)
        vkQueueWaitIdle(queue_);
}

} // namespace vu
