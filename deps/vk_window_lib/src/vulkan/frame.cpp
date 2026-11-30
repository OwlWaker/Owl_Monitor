#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>

#include "vulkan/device.hpp"
#include "vulkan/frame.hpp"

namespace vk_window_lib
{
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
    return phase_ == Phase::InRenderPass || phase_ == Phase::AfterRenderPass || phase_ == Phase::RecordingEnded;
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
    phase_ = Phase::BeforeRenderPass;
}

void FrameScheduler::BeginPass(const VkRenderPassBeginInfo& pass, PixelSize size)
{
    const VkCommandBuffer command_buffer = GetRecordingSlot().command_buffer;
    vkCmdBeginRenderPass(command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.width = static_cast<float>(size.width);
    viewport.height = static_cast<float>(size.height);
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);

    resolution_ = {viewport.width, viewport.height};
    geometry_.Reset(pass.renderArea);
    vertex_cursor_ = 0;
    phase_ = Phase::InRenderPass;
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
    phase_ = Phase::AfterRenderPass;
}

VkResult FrameScheduler::EndRecording()
{
    const auto result = vkEndCommandBuffer(GetRecordingSlot().command_buffer);
    phase_ = Phase::RecordingEnded;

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
    if (phase_ == Phase::Idle) return false;

    if (!device.IsUnusable())
    {
        if (phase_ == Phase::InRenderPass) EndPass();

        if (phase_ == Phase::BeforeRenderPass || phase_ == Phase::AfterRenderPass)
        {
            cleanup_.end_result = EndRecording();
            device.ObserveResult(cleanup_.end_result);
        }
    }
    geometry_.Discard();
    phase_ = Phase::Idle;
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
    phase_ = Phase::Idle;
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
}
