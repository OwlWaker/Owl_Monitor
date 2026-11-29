#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "vulkan_state.hpp"

namespace vk_window_lib
{
bool CommandCleanup::HasFailed() const noexcept
{
    return end_result != VK_SUCCESS || reset_result != VK_SUCCESS;
}

std::string CommandCleanup::Describe(std::string_view owner) const
{
    std::string detail(owner);
    detail += " cancellation failed";
    if (end_result != VK_SUCCESS)
    {
        detail +=
            "; vkEndCommandBuffer: " + std::string(VkResultName(end_result)) + " (VkResult " + std::to_string(static_cast<int32_t>(end_result)) + ")";
    }
    if (reset_result != VK_SUCCESS)
    {
        detail += "; vkResetCommandBuffer: " + std::string(VkResultName(reset_result)) + " (VkResult " +
                  std::to_string(static_cast<int32_t>(reset_result)) + ")";
    }
    return detail;
}

void CommandCleanup::RequireUsable(std::string_view owner) const
{
    if (!HasFailed()) return;

    auto result = reset_result;

    if (end_result != VK_SUCCESS) result = end_result;

    if (end_result == VK_ERROR_DEVICE_LOST || reset_result == VK_ERROR_DEVICE_LOST) result = VK_ERROR_DEVICE_LOST;

    throw VulkanError(Describe(owner), static_cast<int32_t>(result));
}

[[noreturn]] void CommandCleanup::Rethrow(std::string_view owner) const
{
    const auto original = std::current_exception();

    if (!HasFailed()) std::rethrow_exception(original);

    // Store the cleanup results first, then build diagnostics on paths that may throw, so a formatting failure cannot hide the primary error.
    std::string detail;
    try
    {
        detail = Describe(owner);
    }
    catch (...)
    {
        std::rethrow_exception(original);
    }
    try
    {
        try
        {
            std::rethrow_exception(original);
        }
        catch (const VulkanError& error)
        {
            std::throw_with_nested(VulkanError(std::string(error.what()) + "; " + detail, error.GetResult()));
        }
        catch (const FontUsageError& error)
        {
            std::throw_with_nested(FontUsageError(std::string(error.what()) + "; " + detail));
        }
        catch (const UsageError& error)
        {
            std::throw_with_nested(UsageError(std::string(error.what()) + "; " + detail));
        }
        catch (const Error& error)
        {
            std::throw_with_nested(Error(std::string(error.what()) + "; " + detail));
        }
    }
    catch (const std::bad_alloc&)
    {
        std::rethrow_exception(original);
    }
}

VkCommandPool FrameScheduler::GetCommandPool() const noexcept
{
    return command_pool_.Get();
}

VkCommandBuffer FrameScheduler::GetCommandBuffer(uint32_t slot) const noexcept
{
    return slots_[slot].command_buffer.Get();
}

VkSemaphore FrameScheduler::GetImageAvailable(uint32_t slot) const noexcept
{
    return slots_[slot].image_available.Get();
}

FrameStats FrameScheduler::GetStats() const noexcept
{
    return {recorded_draws_, presentation_copy_pixels_};
}

void FrameScheduler::RecordPresentationCopy(uint64_t pixels) noexcept
{
    presentation_copy_pixels_ += pixels;
}

void FrameScheduler::SetResolution(Vec2 value) noexcept
{
    resolution_ = value;
}

Vec2 FrameScheduler::GetResolution() const noexcept
{
    return resolution_;
}

void FrameScheduler::SetScissor(VkRect2D scissor)
{
    recorded_draws_ += geometry_.SetScissor(GetRecordingSlot().command_buffer, scissor);
}

void FrameScheduler::QueueGeometry(VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, VkBuffer buffer, VkDeviceSize offset,
                                   VkDeviceSize bytes, uint32_t count, const void* push, uint32_t push_size)
{
    recorded_draws_ +=
        geometry_.QueueGeometry(GetRecordingSlot().command_buffer, pipeline, layout, descriptor, buffer, offset, bytes, count, push, push_size);
}

void FrameScheduler::FlushGeometry()
{
    recorded_draws_ += geometry_.Flush(GetRecordingSlot().command_buffer);
}

void FrameScheduler::RetainTexture(const std::shared_ptr<VulkanTexture>& resource)
{
    auto& slot = GetRecordingSlot();
    auto& seen = slot.texture_refs;
    auto [it, inserted] = seen.insert(resource.get());

    if (!inserted) return;

    try
    {
        slot.retained_textures.push_back(resource);
    }
    catch (...)
    {
        seen.erase(it);
        throw;
    }
}

bool FrameScheduler::IsActive() const noexcept
{
    return frame_active_;
}

uint32_t FrameScheduler::GetCurrentSlot() const noexcept
{
    return recording_slot_;
}

void FrameScheduler::MarkSlotForSyncRecovery() noexcept
{
    GetRecordingSlot().needs_sync_rebuild = true;
}

FrameScheduler::FrameSlot& FrameScheduler::GetRecordingSlot() noexcept
{
    return slots_[recording_slot_];
}

void FrameScheduler::Recycle(FrameSlot& slot)
{
    slot.retired_vertex_buffers.clear();
    slot.texture_refs.clear();
    slot.retained_textures.clear();
}

void FrameScheduler::Initialize(const DeviceResources& device, uint32_t queue_family)
{
    if (command_pool_) throw UsageError("Frame resources are already initialized");

    FrameScheduler next;
    next.command_pool_.SetDeleter({device.GetDevice()});
    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_ci.queueFamilyIndex = queue_family;
    Check(vkCreateCommandPool(device.GetDevice(), &pool_ci, nullptr, next.command_pool_.Put()), "Cannot create the command pool");
    VkCommandBufferAllocateInfo cb_ci{};
    cb_ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_ci.commandPool = next.command_pool_;
    cb_ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_ci.commandBufferCount = 1;
    for (auto& slot : next.slots_)
    {
        slot.command_buffer.SetDeleter({device.GetDevice(), next.command_pool_});
        Check(vkAllocateCommandBuffers(device.GetDevice(), &cb_ci, slot.command_buffer.Put()), "Cannot allocate the command buffers");
    }

    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkSemaphoreCreateInfo sem_ci{};
    sem_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (auto& slot : next.slots_)
    {
        slot.fence.SetDeleter({device.GetDevice()});
        slot.image_available.SetDeleter({device.GetDevice()});
        Check(vkCreateFence(device.GetDevice(), &fence_ci, nullptr, slot.fence.Put()), "Cannot create the frame fence");
        Check(vkCreateSemaphore(device.GetDevice(), &sem_ci, nullptr, slot.image_available.Put()), "Cannot create the image available semaphore");

        next.ReplaceVertexBuffer(device, slot, kInitialVertexCapacity);
    }

    *this = std::move(next);
}

void FrameScheduler::PrepareSlot(VkDevice device)
{
    cleanup_.RequireUsable("Frame");
    auto& slot = GetRecordingSlot();
    if (slot.needs_sync_rebuild)
    {
        RebuildSync(device, slot);
        slot.needs_sync_rebuild = false;
    }
    WaitAndRecycle(device);
}

void FrameScheduler::BeginRecording()
{
    cleanup_.RequireUsable("Frame");
    const auto cmd = GetRecordingSlot().command_buffer.Get();
    Check(vkResetCommandBuffer(cmd, 0), "Cannot reset the command buffer");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(cmd, &begin), "Cannot begin the command buffer");
    command_recording_ = true;
}

void FrameScheduler::BeginPass(const VkRenderPassBeginInfo& pass, VkExtent2D extent)
{
    const VkCommandBuffer command_buffer = GetRecordingSlot().command_buffer;
    vkCmdBeginRenderPass(command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.width = static_cast<float>(extent.width);
    viewport.height = static_cast<float>(extent.height);
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);

    geometry_.Reset(pass.renderArea);
    vertex_cursor_ = 0;
    frame_active_ = render_pass_active_ = true;
    GetRecordingSlot().needs_sync_rebuild = false;
}

FrameScheduler::VertexSlice FrameScheduler::AllocateVertices(const DeviceResources& device, const void* data, std::size_t bytes)
{
    auto& slot = GetRecordingSlot();
    const VkDeviceSize aligned = (vertex_cursor_ + 3) & ~VkDeviceSize(3);
    if (aligned + bytes > slot.vertex_buffer.capacity)
    {
        VkDeviceSize size = std::max<VkDeviceSize>(aligned + bytes, slot.vertex_buffer.capacity * 2);
        ReplaceVertexBuffer(device, slot, std::max(size, kInitialVertexCapacity));
        // Writing restarts at zero after replacing the vertex buffer; vertices recorded earlier remain in the old buffer.
        vertex_cursor_ = 0;
    }

    const VkDeviceSize offset = (vertex_cursor_ + 3) & ~VkDeviceSize(3);
    memcpy((char*)slot.vertex_buffer.mapped + offset, data, bytes);
    vertex_cursor_ = offset + bytes;
    return {slot.vertex_buffer.buffer.Get(), offset};
}

void FrameScheduler::EndPass()
{
    vkCmdEndRenderPass(GetRecordingSlot().command_buffer);
    render_pass_active_ = false;
}

VkResult FrameScheduler::EndRecording()
{
    const auto result = vkEndCommandBuffer(GetRecordingSlot().command_buffer);
    command_recording_ = false;

    if (result != VK_SUCCESS) GetRecordingSlot().needs_sync_rebuild = true;

    return result;
}

void FrameScheduler::Submit(VkDevice device, VkQueue queue, const VkSubmitInfo& info)
{
    // Reset the fence only just before submitting, so an aborted recording never waits on a signal that will not arrive.
    auto& slot = GetRecordingSlot();
    const VkFence fence = slot.fence.Get();
    const auto reset = vkResetFences(device, 1, &fence);
    if (reset != VK_SUCCESS)
    {
        slot.needs_sync_rebuild = true;
        Check(reset, "Cannot reset the frame fence");
    }
    const auto result = vkQueueSubmit(queue, 1, &info, fence);
    if (result != VK_SUCCESS)
    {
        slot.needs_sync_rebuild = true;
        Check(result, "Cannot submit the frame");
    }
    CompleteSubmission();
}

bool FrameScheduler::IsInvalid() const noexcept
{
    return cleanup_.HasFailed();
}

const CommandCleanup& FrameScheduler::GetCleanup() const noexcept
{
    return cleanup_;
}

bool FrameScheduler::AbortRecording(DeviceResources& device) noexcept
{
    if (!frame_active_ && !command_recording_) return false;

    if (render_pass_active_ && !device.IsUnusable()) EndPass();

    if (command_recording_ && !device.IsUnusable())
    {
        cleanup_.end_result = EndRecording();
        device.ObserveResult(cleanup_.end_result);
    }
    render_pass_active_ = false;
    command_recording_ = false;
    geometry_.Discard();
    frame_active_ = false;
    GetRecordingSlot().needs_sync_rebuild = true;
    return true;
}

void FrameScheduler::ReplaceVertexBuffer(const DeviceResources& device, FrameSlot& slot, VkDeviceSize size)
{
    BufferAllocation allocation = CreateBuffer(device.GetPhysicalDevice(), device.GetDevice(), size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (slot.vertex_buffer.buffer != VK_NULL_HANDLE) slot.retired_vertex_buffers.push_back(std::move(slot.vertex_buffer));

    slot.vertex_buffer = std::move(allocation);
}

void FrameScheduler::RebuildSync(VkDevice device, FrameSlot& slot)
{
    // Create both synchronization objects first, then overwrite the original frame slot so a failure leaves the old state diagnosable.
    FenceOwner next_fence({device});
    SemaphoreOwner next_semaphore({device});
    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    Check(vkCreateFence(device, &fence_ci, nullptr, next_fence.Put()), "Cannot rebuild the frame fence");
    VkSemaphoreCreateInfo sem_ci{};
    sem_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    Check(vkCreateSemaphore(device, &sem_ci, nullptr, next_semaphore.Put()), "Cannot rebuild the image available semaphore");
    slot.fence = std::move(next_fence);
    slot.image_available = std::move(next_semaphore);
}

void FrameScheduler::WaitAndRecycle(VkDevice device)
{
    auto& slot = GetRecordingSlot();
    const VkFence frame_fence = slot.fence.Get();
    Check(vkWaitForFences(device, 1, &frame_fence, VK_TRUE, UINT64_MAX), "Cannot wait for the frame fence");

    Recycle(slot);
}

void FrameScheduler::CompleteSubmission() noexcept
{
    frame_active_ = false;
    recording_slot_ = (recording_slot_ + 1) % kFramesInFlight;
}

void GeometryBatch::ValidatePushSize(uint32_t size)
{
    if (size > 256) throw UsageError("Push constants exceed batch storage");
}

void GeometryBatch::Reset(VkRect2D scissor) noexcept
{
    Discard();
    scissor_ = scissor;
    scissor_dirty_ = true;
    bound_pipeline_ = VK_NULL_HANDLE;
    bound_layout_ = VK_NULL_HANDLE;
    bound_descriptor_ = VK_NULL_HANDLE;
}

void GeometryBatch::Discard() noexcept
{
    pending_geometry_.count = 0;
}

uint64_t GeometryBatch::SetScissor(VkCommandBuffer cmd, VkRect2D next)
{
    if (next.offset.x == scissor_.offset.x && next.offset.y == scissor_.offset.y && next.extent.width == scissor_.extent.width &&
        next.extent.height == scissor_.extent.height)
    {
        return 0;
    }
    // Emit the pending batch for the old scissor first, then write the new scissor into the dynamic state.
    const auto draws = Flush(cmd);
    scissor_ = next;
    scissor_dirty_ = true;
    return draws;
}

uint64_t GeometryBatch::Flush(VkCommandBuffer cmd)
{
    auto& pending = pending_geometry_;

    if (pending.count == 0) return 0;

    const auto pipeline = pending.pipeline;
    const auto layout = pending.layout;
    const auto descriptor = pending.descriptor;
    const auto buffer = pending.buffer;
    const auto offset = pending.offset;

    if (scissor_dirty_)
    {
        vkCmdSetScissor(cmd, 0, 1, &scissor_);
        scissor_dirty_ = false;
    }

    const bool pipeline_changed = bound_pipeline_ != pipeline;
    if (pipeline_changed)
    {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        bound_pipeline_ = pipeline;
    }
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    // Switching to a pipeline with a different layout can require rebinding the previously bound descriptor set.
    if (descriptor != VK_NULL_HANDLE && (pipeline_changed || bound_descriptor_ != descriptor || bound_layout_ != layout))
    {
        bound_descriptor_ = descriptor;
        bound_layout_ = layout;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptor, 0, nullptr);
    }
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, pending.push_size, pending.push.data());
    vkCmdDraw(cmd, pending.count, 1, 0, 0);
    pending.count = 0;
    return 1;
}

uint64_t GeometryBatch::QueueGeometry(VkCommandBuffer cmd, VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, VkBuffer buffer,
                                      VkDeviceSize offset, VkDeviceSize vertex_bytes, uint32_t vertex_count, const void* push, uint32_t push_size)
{
    ValidatePushSize(push_size);
    auto& pending = pending_geometry_;
    // Only merge consecutive vertex ranges with identical state, preserving the order of translucent primitives.
    if (pending.count > 0 && pending.pipeline == pipeline && pending.layout == layout && pending.descriptor == descriptor &&
        pending.buffer == buffer && pending.offset + pending.bytes == offset && pending.push_size == push_size &&
        std::memcmp(pending.push.data(), push, push_size) == 0 && uint64_t(pending.count) + uint64_t(vertex_count) <= UINT32_MAX)
    {
        pending.count += static_cast<uint32_t>(vertex_count);
        pending.bytes += vertex_bytes;
        return 0;
    }
    const auto draws = Flush(cmd);
    pending.pipeline = pipeline;
    pending.layout = layout;
    pending.descriptor = descriptor;
    pending.buffer = buffer;
    pending.offset = offset;
    pending.bytes = vertex_bytes;
    pending.count = static_cast<uint32_t>(vertex_count);
    pending.push_size = push_size;
    std::memcpy(pending.push.data(), push, push_size);
    return draws;
}

static Vec4 ToVulkanColor(LinearColor color)
{
    return {color.r, color.g, color.b, color.a};
}

static Vec4 ToVulkanRadii(CornerRadii radii)
{
    // Converts the public clockwise order into the quadrant order expected by the shader.
    return {radii.bottom_right, radii.top_right, radii.bottom_left, radii.top_left};
}

static void DrawGeometry(VulkanContextState& s, VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, const void* vertices,
                         std::size_t vertex_bytes, int vertex_count, const void* push, uint32_t push_size)
{
    s.RequireUsable();

    if (!s.frames.IsActive()) throw UsageError("Drawing requires an active frame");

    if (vertex_count <= 0 || !vertices) return;

    const auto allocation = s.frames.AllocateVertices(*s.device_resources, vertices, vertex_bytes);

    s.frames.QueueGeometry(pipeline, layout, descriptor, allocation.buffer, allocation.offset, vertex_bytes, static_cast<uint32_t>(vertex_count),
                           push, push_size);
}

static void DrawShapeGeometry(VulkanContextState& s, const ShapeVertex* vertices, std::size_t vertex_bytes, int vertex_count,
                              const ShapeUniform& uniform)
{
    const PipelineSet pipelines = s.pipelines->GetPipelines();
    DrawGeometry(s, pipelines.shape_pipeline, pipelines.shape_layout, VK_NULL_HANDLE, vertices, vertex_bytes, vertex_count, &uniform,
                 sizeof(uniform));
}

static VkRect2D ToVulkanRect(PixelRegion region)
{
    return {{region.x, region.y}, {static_cast<uint32_t>(region.width), static_cast<uint32_t>(region.height)}};
}

static ShapeVertex MakeShapeVertex(const Transform2D& transform, Point local)
{
    const auto screen = transform.ToTransformed(local);
    return {local.x, local.y, screen.x, screen.y};
}

static void FillShapeVertices(ShapeVertex (&vertices)[6], const Transform2D& transform, Rect coverage)
{
    const auto corners = GetRectCorners(coverage);
    vertices[0] = MakeShapeVertex(transform, corners[0]);
    vertices[1] = MakeShapeVertex(transform, corners[1]);
    vertices[2] = MakeShapeVertex(transform, corners[2]);
    vertices[3] = vertices[0];
    vertices[4] = vertices[2];
    vertices[5] = MakeShapeVertex(transform, corners[3]);
}

static void DrawRectCommand(VulkanContextState& s, const DrawCommand& command)
{
    const Rect rect = command.rect;

    if (rect.w <= 0.0f || rect.h <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.rect_pos = {rect.x, rect.y};
    uniform.rect_size = {rect.w, rect.h};
    uniform.radius = ToVulkanRadii(command.radii);
    uniform.color = ToVulkanColor(command.color);
    uniform.border_color = ToVulkanColor(command.border);
    uniform.border_width = command.border_width;
    uniform.mode = ShapeMode::Rect;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawShadowCommand(VulkanContextState& s, const DrawCommand& command)
{
    const Rect rect = command.rect;

    if (command.spread <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.rect_pos = {rect.x, rect.y};
    uniform.rect_size = {rect.w, rect.h};
    uniform.radius = ToVulkanRadii(command.radii);
    uniform.color = ToVulkanColor(command.color);
    uniform.shadow_spread = command.spread;
    uniform.mode = ShapeMode::Shadow;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawLineCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (command.thickness <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.color = ToVulkanColor(command.color);
    uniform.line_p0 = {command.from.x, command.from.y};
    uniform.line_p1 = {command.to.x, command.to.y};
    uniform.thickness = command.thickness;
    uniform.mode = ShapeMode::Line;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawTextCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (!command.texture || command.text_vertices.empty()) return;

    if (command.texture->device_owner != s.device_resources) throw UsageError("Texture belongs to a different Vulkan device");

    if (command.text_vertices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw UsageError("Too many vertices in a single draw");
    }

    TextUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.text_color = ToVulkanColor(command.color);
    const PipelineSet pipelines = s.pipelines->GetPipelines();
    s.frames.RetainTexture(command.texture);
    DrawGeometry(s, pipelines.font_pipeline, pipelines.font_layout, command.texture->set.Get(), command.text_vertices.data(),
                 command.text_vertices.size() * sizeof(TextureVertex), static_cast<int>(command.text_vertices.size()), &uniform, sizeof(uniform));
}

static void DrawTextureCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (!command.texture) return;

    if (command.texture->device_owner != s.device_resources) throw UsageError("Texture belongs to a different Vulkan device");

    if (command.texture->set.Get() == VK_NULL_HANDLE) throw UsageError("Texture has no sampler descriptor");

    TextUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.text_color = ToVulkanColor(command.tint);

    if (command.nearest) uniform.use_nearest = 1.0f;

    const PipelineSet pipelines = s.pipelines->GetPipelines();
    s.frames.RetainTexture(command.texture);
    DrawGeometry(s, pipelines.texture_pipeline, pipelines.font_layout, command.texture->set.Get(), command.texture_quad.data(),
                 sizeof(command.texture_quad), 6, &uniform, sizeof(uniform));
}

static void DrawMeshCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (command.mesh.empty()) return;

    if (command.mesh.size() % 3 != 0 || command.mesh.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw UsageError("Invalid triangle mesh size");
    }
    CoverageUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.color = ToVulkanColor(command.color);
    const PipelineSet pipelines = s.pipelines->GetPipelines();
    DrawGeometry(s, pipelines.coverage_pipeline, pipelines.shape_layout, VK_NULL_HANDLE, command.mesh.data(),
                 command.mesh.size() * sizeof(CoverageVertex), static_cast<int>(command.mesh.size()), &uniform, sizeof(uniform));
}

static void ClearCommand(VulkanContextState& s, PixelRegion region)
{
    VkClearRect clear_rect{};
    clear_rect.rect = ToVulkanRect(region);
    clear_rect.baseArrayLayer = 0;
    clear_rect.layerCount = 1;
    VkClearAttachment attachment{};
    attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    attachment.colorAttachment = 0;
    attachment.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    // Emit the pending batched draws first, then clear the pixels to preserve call order.
    s.frames.FlushGeometry();
    vkCmdClearAttachments(s.frames.GetCommandBuffer(s.frames.GetCurrentSlot()), 1, &attachment, 1, &clear_rect);
}

void VulkanContext::ExecuteDrawList(const DrawList& list)
{
    VulkanContextState& s = *state_;
    s.RequireUsable();
    for (const auto& command : list.GetCommands())
    {
        if (command.op == DrawOp::Clear)
        {
            ClearCommand(s, command.clear_region);
            continue;
        }
        if (command.scissor.width <= 0 || command.scissor.height <= 0) continue;

        s.frames.SetScissor(ToVulkanRect(command.scissor));
        switch (command.op)
        {
        case DrawOp::Clear: break;
        case DrawOp::Rect: DrawRectCommand(s, command); break;
        case DrawOp::Shadow: DrawShadowCommand(s, command); break;
        case DrawOp::Line: DrawLineCommand(s, command); break;
        case DrawOp::Text: DrawTextCommand(s, command); break;
        case DrawOp::Mesh: DrawMeshCommand(s, command); break;
        case DrawOp::Texture: DrawTextureCommand(s, command); break;
        }
    }
}

std::optional<PixelRegion> VulkanContext::BeginFrame(std::optional<FramebufferRect> requested)
try
{
    VulkanContextState& s = *state_;
    s.RequireUsable();

    if (s.frames.IsActive()) throw UsageError("BeginFrame called while a frame is active");

    const PipelineSet pipelines = s.pipelines->GetPipelines();
    auto& swapchain = s.swapchain_resources;

    if (requested && !swapchain.CanRedrawRegion()) return std::nullopt;

    if (!swapchain.PrepareForAcquire(*s.device_resources, s.GetQueue(), pipelines.render_pass)) return std::nullopt;

    const auto extent = swapchain.GetExtent();
    const auto size = GetPixelSize();
    PixelRegion region{0, 0, size.width, size.height};
    VkImageLayout previous_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (requested)
    {
        if (!swapchain.CanRedrawRegion()) return std::nullopt;

        region = ToClippedPixelRegion(*requested, size);

        if (region.width == 0 || region.height == 0) return std::nullopt;

        previous_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    const uint32_t frame_slot = s.frames.GetCurrentSlot();
    s.frames.PrepareSlot(s.device_resources->GetDevice());

    const VkResult acquire_result = swapchain.Acquire(s.device_resources->GetDevice(), s.frames.GetImageAvailable(frame_slot));

    if (!HasAcquiredSwapchainImage(acquire_result)) return std::nullopt;

    // Register the recovery requirement immediately after acquisition; the swapchain and semaphore still need handling if recording cannot begin.
    s.frames.MarkSlotForSyncRecovery();
    swapchain.RequestRebuild();
    s.frames.BeginRecording();
    s.frames.SetResolution({static_cast<float>(extent.width), static_cast<float>(extent.height)});

    const auto& canvas = swapchain.GetCanvas();
    // Wait for the previous frame to finish its color writes and presentation-copy reads before this frame writes the shared canvas.
    TransitionImage(s.frames.GetCommandBuffer(frame_slot), canvas.image, previous_layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    const VkClearValue clear{};
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = pipelines.render_pass;
    pass.framebuffer = canvas.framebuffer;
    pass.renderArea = ToVulkanRect(region);
    pass.clearValueCount = 1;
    pass.pClearValues = &clear;
    s.frames.BeginPass(pass, extent);

    swapchain.MarkFrameRecordingStarted(acquire_result);
    return region;
}
catch (const VulkanError& error)
{
    state_->device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
    throw;
}

void VulkanContext::SubmitFrame(const DrawList& list)
{
    if (!state_->frames.IsActive()) throw UsageError("Drawing requires an active frame");

    try
    {
        SubmitActiveFrame(list);
    }
    catch (...)
    {
        state_->device_resources->ObserveException(std::current_exception());
        AbortFrame();
        state_->frames.GetCleanup().Rethrow("Frame");
    }
}

static void RecordPresentationBlit(VkCommandBuffer cmd, const SwapchainResources& swapchain, FrameScheduler& frames)
{
    // Wait for the color writes and transition the linear canvas to transfer source for the full-frame presentation copy.
    const VkImage source = swapchain.GetCanvas().image;
    TransitionImage(cmd, source, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const VkImage target = swapchain.GetCurrentImage();
    TransitionImage(cmd, target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const auto extent = swapchain.GetExtent();
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstSubresource = blit.srcSubresource;
    blit.srcOffsets[1] = {static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1};
    blit.dstOffsets[1] = blit.srcOffsets[1];
    frames.RecordPresentationCopy(uint64_t(extent.width) * extent.height);
    // The same-size copy is encoded directly into the swapchain's sRGB format without interpolated scaling.
    vkCmdBlitImage(cmd, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);

    TransitionImage(cmd, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
}

void VulkanContext::SubmitActiveFrame(const DrawList& list)
{
    VulkanContextState& state = *state_;
    state.RequireUsable();

    auto& frames = state.frames;
    auto& swapchain = state.swapchain_resources;
    const uint32_t frame_slot = frames.GetCurrentSlot();
    const VkCommandBuffer cmd = frames.GetCommandBuffer(frame_slot);
    ExecuteDrawList(list);
    frames.FlushGeometry();
    frames.EndPass();
    RecordPresentationBlit(cmd, swapchain, frames);

    const VkResult end_result = frames.EndRecording();
    if (end_result != VK_SUCCESS)
    {
        swapchain.RequestRebuild();
        Check(end_result, "Cannot end the command buffer");
    }

    const VkSemaphore image_available = frames.GetImageAvailable(frame_slot);
    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkSemaphore render_finished = swapchain.GetRenderFinished();

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &image_available;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &render_finished;

    const auto& device = *state.device_resources;
    const VkQueue queue = state.GetQueue();
    try
    {
        frames.Submit(device.GetDevice(), queue, submit);
    }
    catch (...)
    {
        swapchain.RequestRebuild();
        throw;
    }

    swapchain.Present(queue);
}

void VulkanContext::AbortFrame() noexcept
{
    VulkanContextState& s = *state_;
    const bool aborted = s.frames.AbortRecording(*s.device_resources);

    if (aborted && s.IsUsable()) s.swapchain_resources.RequestRebuild();
}

}
