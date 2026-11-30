#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "geometry.hpp"
#include "vulkan/device.hpp"
#include "vulkan/image.hpp"
#include "vulkan/resources.hpp"
#include "vulkan/upload.hpp"

namespace vk_window_lib
{
void VulkanSharedResources::InitializeUploads()
{
    if (upload_pool) throw UsageError("Upload resources are already initialized");

    const VkDevice device = device_resources->GetDevice();

    if (device == VK_NULL_HANDLE) throw UsageError("Upload initialization requires a device");

    upload_pool.SetDeleter({device});
    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_ci.queueFamilyIndex = device_resources->GetHandles().queue_family;
    Check(vkCreateCommandPool(device, &pool_ci, nullptr, upload_pool.Put()), "Cannot create the upload command pool");
    uploads.Initialize(device, upload_pool);
}

bool UploadContext::IsInvalid() const noexcept
{
    return upload_state_invalid_;
}

UploadStats UploadContext::GetStats() const noexcept
{
    return {uploaded_bytes_, submissions_, wait_ms_};
}

const CommandCleanup& UploadContext::GetCleanup() const noexcept
{
    return cleanup_;
}

void UploadContext::RequireUsable() const
{
    cleanup_.RequireUsable("Upload");

    if (upload_state_invalid_) throw Error("Texture upload state is invalid after a failed upload");
}

void UploadContext::Initialize(VkDevice device, VkCommandPool pool)
{
    if (current_.upload_command) throw UsageError("Upload context is already initialized");

    VkCommandBufferAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool = pool;
    info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    info.commandBufferCount = 1;
    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    UploadSlot candidates[3];
    for (auto& slot : candidates)
    {
        slot.upload_command.SetDeleter({device, pool});
        slot.upload_fence.SetDeleter({device});
        Check(vkAllocateCommandBuffers(device, &info, slot.upload_command.Put()), "Cannot allocate an upload command buffer");
        Check(vkCreateFence(device, &fence, nullptr, slot.upload_fence.Put()), "Cannot create an upload fence");
    }
    current_ = std::move(candidates[0]);
    spare_[0] = std::move(candidates[1]);
    spare_[1] = std::move(candidates[2]);
}

void UploadContext::Begin(DeviceResources& device)
{
    if (!current_.upload_command) throw UsageError("Upload context is not initialized");

    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (upload_batch_active_) throw UsageError("BeginTextureUploads called while a batch is already active");

    Advance(device);
    Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the upload command buffer");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(current_.upload_command, &begin), "Cannot begin the upload command buffer");

    upload_batch_active_ = true;
    upload_recording_ = true;
    upload_cursor_ = 0;
    upload_touched_.clear();
    touched_index_.clear();
    current_.upload_resources.clear();
}

void UploadContext::QueueTextureRegion(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture, PixelRegion region,
                                       std::span<const unsigned char> pixels)
{
    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (!upload_batch_active_) throw UsageError("QueueTextureRegion called without BeginTextureUploads");

    if (!texture || region.width <= 0 || region.height <= 0) throw UsageError("Invalid texture upload");

    if (texture->device_owner.get() != &device) throw UsageError("Texture belongs to a different Vulkan device");

    if (!PixelRegionFits(region, texture->size)) throw UsageError("Texture upload rectangle exceeds the texture");

    const VkDeviceSize bytes = VkDeviceSize(region.width) * VkDeviceSize(region.height) * VkDeviceSize(texture->bytes_per_pixel);

    if (pixels.size() != bytes) throw UsageError("Texture upload data has the wrong size");

    // Buffer offsets for Vulkan image copies must be aligned to four bytes.
    VkDeviceSize buffer_offset = (upload_cursor_ + 3) & ~VkDeviceSize(3);

    // When the remaining space is insufficient, emit the current copies first and then rotate slots, waiting only for the next reusable slot.
    if (current_.staging_buffer.buffer == VK_NULL_HANDLE || buffer_offset + bytes > current_.staging_buffer.capacity)
    {
        if (upload_cursor_ > 0)
        {
            Submit(device, true);
            buffer_offset = 0;
        }

        const VkDeviceSize want = std::max<VkDeviceSize>(buffer_offset + bytes, VkDeviceSize{64} * 1024);
        const VkDeviceSize capacity = std::max<VkDeviceSize>(want, current_.staging_buffer.capacity * 2);
        if (current_.staging_buffer.capacity < want)
        {
            current_.staging_buffer = CreateBuffer(device.GetPhysicalDevice(), device.GetDevice(), capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
    }

    // Transition each atlas page layout once per submission and store it for restoration on abort.
    auto [touch_it, first_touch] = touched_index_.insert(texture.get());
    if (first_touch)
    {
        const auto resource_count = current_.upload_resources.size();
        try
        {
            current_.upload_resources.push_back(texture);
            upload_touched_.push_back({texture, texture->layout});
        }
        catch (...)
        {
            current_.upload_resources.resize(resource_count);
            touched_index_.erase(touch_it);
            throw;
        }
        if (texture->layout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            TransitionImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        else
        {
            TransitionImage(current_.upload_command, texture->attachment.image, texture->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        if (texture->layout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            // Initialize a new page with zero coverage so linear sampling yields transparent gaps between glyphs.
            const VkClearColorValue transparent{};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, texture->mip_levels, 0, 1};
            vkCmdClearColorImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &transparent, 1, &range);
            TransitionImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        texture->layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    }

    memcpy((char*)current_.staging_buffer.mapped + buffer_offset, pixels.data(), (std::size_t)bytes);

    VkBufferImageCopy copy_region{};
    copy_region.bufferOffset = buffer_offset;
    copy_region.bufferRowLength = (uint32_t)region.width;
    copy_region.bufferImageHeight = (uint32_t)region.height;
    copy_region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy_region.imageOffset = {region.x, region.y, 0};
    copy_region.imageExtent = {(uint32_t)region.width, (uint32_t)region.height, 1};
    vkCmdCopyBufferToImage(current_.upload_command, current_.staging_buffer.buffer, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &copy_region);
    upload_cursor_ = buffer_offset + bytes;
}

void UploadContext::QueueMipmaps(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture)
{
    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (!upload_batch_active_) throw UsageError("QueueMipmaps called without BeginTextureUploads");

    if (!texture) throw UsageError("Mipmap generation requires a texture");

    if (texture->device_owner.get() != &device) throw UsageError("Texture belongs to a different Vulkan device");

    if (texture->mip_levels <= 1) return;

    if (!touched_index_.contains(texture.get())) throw UsageError("Mipmap generation requires a base-level upload in the same batch");

    const VkImage image = texture->attachment.image;
    std::uint32_t width = static_cast<std::uint32_t>(texture->size.width);
    std::uint32_t height = static_cast<std::uint32_t>(texture->size.height);

    for (std::uint32_t level = 1; level < texture->mip_levels; ++level)
    {
        TransitionImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        level - 1, 1);

        const std::uint32_t next_width = std::max(width / 2, 1u);
        const std::uint32_t next_height = std::max(height / 2, 1u);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        blit.dstOffsets[1] = {static_cast<int32_t>(next_width), static_cast<int32_t>(next_height), 1};
        vkCmdBlitImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_LINEAR);
        TransitionImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        level - 1, 1);
        width = next_width;
        height = next_height;
    }
}

void UploadContext::End(DeviceResources& device)
{
    if (!upload_batch_active_) return;

    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    try
    {
        if (upload_touched_.empty())
        {
            const auto result = vkEndCommandBuffer(current_.upload_command);
            upload_recording_ = false;
            Check(result, "Cannot end the empty upload command buffer");
            Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the empty upload command buffer");
            current_.upload_resources.clear();
        }
        else
        {
            Submit(device, false);
            WaitAllPending(device);
        }
    }
    catch (...)
    {
        if (!upload_state_invalid_)
        {
            for (const auto& entry : upload_touched_)
            {
                entry.resources->layout = entry.original_layout;
            }
            current_.upload_resources.clear();
        }
        upload_recording_ = false;
        upload_batch_active_ = false;
        upload_cursor_ = 0;
        upload_touched_.clear();
        touched_index_.clear();
        throw;
    }
    upload_cursor_ = 0;
    upload_batch_active_ = false;
}

void UploadContext::Abort(DeviceResources& device) noexcept
{
    if (!upload_batch_active_) return;

    // After a failed wait the commands may still use resources, so do not reset the command buffer or claim the layouts were restored.
    if (device.IsUnusable() || upload_state_invalid_)
    {
        upload_touched_.clear();
        touched_index_.clear();
        upload_cursor_ = 0;
        upload_recording_ = false;
        upload_batch_active_ = false;
        return;
    }

    if (upload_recording_)
    {
        cleanup_.end_result = vkEndCommandBuffer(current_.upload_command);
        device.ObserveResult(cleanup_.end_result);
        upload_recording_ = false;
    }
    if (!device.IsUnusable())
    {
        cleanup_.reset_result = vkResetCommandBuffer(current_.upload_command, 0);
        device.ObserveResult(cleanup_.reset_result);
    }
    upload_state_invalid_ = cleanup_.HasFailed();
    if (!upload_state_invalid_)
    {
        for (const auto& entry : upload_touched_)
        {
            entry.resources->layout = entry.original_layout;
        }
        current_.upload_resources.clear();
    }
    upload_touched_.clear();
    touched_index_.clear();
    upload_cursor_ = 0;
    upload_batch_active_ = false;
}

void UploadContext::Advance(DeviceResources& device)
{
    if (current_.upload_pending)
    {
        using std::swap;
        auto& slot = spare_[next_slot_];
        swap(current_, slot);
        next_slot_ = (next_slot_ + 1) % 2;
    }
    WaitPending(device);
    // Only NOT_READY means the query is still executing; other errors must stop the upload and keep the resources.
    for (auto& slot : spare_)
    {
        if (!slot.upload_pending) continue;

        const auto result = vkGetFenceStatus(device.GetDevice(), slot.upload_fence);

        if (result == VK_NOT_READY) continue;

        if (result != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            Check(result, "Cannot query the upload fence status");
        }
        slot.upload_pending = false;
        slot.upload_resources.clear();
    }
}

void UploadContext::Submit(DeviceResources& device, bool restart)
{
    for (const auto& entry : upload_touched_)
    {
        TransitionImage(current_.upload_command, entry.resources->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, entry.resources->mip_levels);
    }
    const auto end = vkEndCommandBuffer(current_.upload_command);
    upload_recording_ = false;
    device.ObserveResult(end);

    if (device.IsUnusable()) upload_state_invalid_ = true;

    Check(end, "Cannot end the upload command buffer");

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    const VkCommandBuffer command_buffer = current_.upload_command;
    submit.pCommandBuffers = &command_buffer;

    // Reset this slot's fence only just before submitting, so a failed submission never reuses a fence that cannot signal.
    const VkFence fence = current_.upload_fence.Get();
    VkResult result = vkResetFences(device.GetDevice(), 1, &fence);
    const char* operation = "Cannot reset the upload fence";
    if (result == VK_SUCCESS)
    {
        result = vkQueueSubmit(device.GetHandles().queue, 1, &submit, current_.upload_fence);
        operation = "Cannot submit the texture upload";
    }
    if (result != VK_SUCCESS)
    {
        // Record the Vulkan failure and attempt recovery before building the error message, which may allocate.
        device.ObserveResult(result);
        upload_state_invalid_ = device.IsUnusable();

        auto recovery = VK_SUCCESS;

        if (!device.IsUnusable()) recovery = RebuildFence(device.GetDevice());

        if (recovery != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            device.ObserveResult(recovery);
        }
        std::string detail = operation;
        if (recovery != VK_SUCCESS)
        {
            detail += "; fence recovery failed (" + std::string(VkResultName(recovery)) + ", VkResult " +
                      std::to_string(static_cast<int32_t>(recovery)) + ")";
        }
        Check(result, detail);
    }
    current_.upload_pending = true;
    ++submissions_;
    uploaded_bytes_ += upload_cursor_;

    for (const auto& entry : upload_touched_)
    {
        entry.resources->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    upload_touched_.clear();
    touched_index_.clear();
    upload_cursor_ = 0;

    if (restart)
    {
        Advance(device);
        Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the upload command buffer");
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(current_.upload_command, &begin), "Cannot begin the upload command buffer");
        upload_recording_ = true;
    }
}

void UploadContext::WaitAllPending(DeviceResources& device)
{
    auto wait_slot = [&](UploadSlot& slot) {
        if (!slot.upload_pending) return;

        const VkFence fence = slot.upload_fence.Get();
        const auto wait_start = std::chrono::steady_clock::now();
        const VkResult result = vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
        wait_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wait_start).count();
        if (result != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            Check(result, "Cannot wait for the texture upload");
        }
        slot.upload_pending = false;
        slot.upload_resources.clear();
    };

    wait_slot(current_);
    for (auto& slot : spare_)
        wait_slot(slot);
}

void UploadContext::WaitPending(DeviceResources& device)
{
    if (!current_.upload_pending) return;

    const VkFence fence = current_.upload_fence.Get();
    const auto wait_start = std::chrono::steady_clock::now();
    const VkResult result = vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    wait_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wait_start).count();
    if (result != VK_SUCCESS)
    {
        upload_state_invalid_ = true;
        Check(result, "Cannot wait for the texture upload");
    }
    current_.upload_pending = false;
    current_.upload_resources.clear();
}

VkResult UploadContext::RebuildFence(VkDevice device)
{
    FenceOwner next({device});
    VkFenceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    const auto result = vkCreateFence(device, &info, nullptr, next.Put());

    if (result == VK_SUCCESS) current_.upload_fence = std::move(next);

    return result;
}
}
