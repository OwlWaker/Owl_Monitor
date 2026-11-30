#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "vulkan/common.hpp"

namespace vk_window_lib
{
struct DeviceResources;
struct VulkanTexture;

/** @brief Atlas touched by one upload and its layout before recording, used for restoration on abort. */
struct UploadTextureTransition
{
    std::shared_ptr<VulkanTexture> resources;
    /** @brief Image layout before this batch started recording. */
    VkImageLayout original_layout = VK_IMAGE_LAYOUT_UNDEFINED;
};
/** @brief Reusable upload command buffer, staging capacity, and in-flight resources. */
struct UploadSlot
{
    /** @brief The signaled state means the previous GPU upload batch for this slot has finished. */
    FenceOwner upload_fence;
    BufferAllocation staging_buffer;
    CommandBufferOwner upload_command;
    /** @brief Whether the slot has an upload submission that has not been reclaimed yet. */
    bool upload_pending = false;
    /** @brief Atlases retained until the slot fence signals. */
    std::vector<std::shared_ptr<VulkanTexture>> upload_resources;
};

/** @brief Cumulative statistics for glyph staging, queue submission, and fence waits. */
struct UploadStats
{
    uint64_t uploaded_bytes = 0;
    uint64_t submissions = 0;
    double wait_ms = 0;
};

/** @brief Manages glyph atlas uploads using rotating staging slots. */
class UploadContext
{
  public:
    /** @brief Manages glyph atlas uploads using rotating staging slots. */
    UploadContext() = default;
    UploadContext(const UploadContext&) = delete;
    UploadContext& operator=(const UploadContext&) = delete;

    /** @brief Allocates rotating command buffers from the borrowed pool and creates a fence for each upload slot. */
    void Initialize(VkDevice device, VkCommandPool pool);
    /** @brief Switches to a reusable slot and starts recording upload commands. */
    void Begin(DeviceResources& device);
    /** @brief Copies the region pixels into the staging buffer and records the matching atlas region upload. */
    void QueueTextureRegion(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture, PixelRegion region,
                            std::span<const unsigned char> pixels);
    /** @brief Records mip chain generation for textures whose full base level was uploaded in the current batch. */
    void QueueMipmaps(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture);
    /** @brief Ends the batch, submits it, and waits for the recorded upload work to complete. */
    void End(DeviceResources& device);
    /** @brief Waits for all uploads in the current and rotating slots to complete. */
    void WaitAllPending(DeviceResources& device);
    /** @brief Cancels unsubmitted commands and restores the original image layouts when safe. */
    void Abort(DeviceResources& device) noexcept;
    /** @brief Refuses further use when an earlier command cleanup error was left behind. */
    void RequireUsable() const;

    /** @brief Checks whether commands or synchronization resources can no longer be reused safely. */
    bool IsInvalid() const noexcept;

    UploadStats GetStats() const noexcept;

    /** @brief Reads the stored command cleanup results. */
    const CommandCleanup& GetCleanup() const noexcept;

  private:
    /** @brief Advances the current upload slot, waiting only for the in-flight slot about to be reused. */
    void Advance(DeviceResources& device);
    /** @brief Submits staging copies to the queue and starts the next recording slot immediately when needed. */
    void Submit(DeviceResources& device, bool restart);
    /** @brief Waits for the current slot's in-flight upload before allowing reuse. */
    void WaitPending(DeviceResources& device);

    /** @brief Replaces a fence left by a failed submission with an initially signaled fence. */
    VkResult RebuildFence(VkDevice device);

    UploadSlot current_;
    UploadSlot spare_[2];
    unsigned next_slot_ = 0;
    bool upload_batch_active_ = false;
    bool upload_recording_ = false;
    /** @brief Image state cannot be confirmed after a wait or synchronization failure, so reuse is forbidden. */
    bool upload_state_invalid_ = false;
    CommandCleanup cleanup_;
    VkDeviceSize upload_cursor_ = 0;
    /** @brief Records the atlases touched by this submission and their original layouts for restoration on abort. */
    std::vector<UploadTextureTransition> upload_touched_;
    SmallPointerSet<VulkanTexture> touched_index_;
    uint64_t uploaded_bytes_ = 0;
    uint64_t submissions_ = 0;
    double wait_ms_ = 0;
};
}
