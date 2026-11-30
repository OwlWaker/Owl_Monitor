#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "vulkan/common.hpp"

namespace vk_window_lib
{
struct DeviceResources;
struct VulkanTexture;

/** @brief Merges consecutive draw commands with identical state while preserving recording order. */
class GeometryBatch
{
  public:
    /** @brief Validates that the push constant payload fits in the batch storage. */
    static void ValidatePushSize(uint32_t size);
    void Reset(VkRect2D scissor) noexcept;
    /** @brief Discards the geometry batch that has not been emitted to the command buffer. */
    void Discard() noexcept;

    /** @brief Writes the pending geometry draw to the command buffer and returns the number of draws emitted. */
    uint64_t Flush(VkCommandBuffer cmd);
    /** @brief Merges vertices that can share one draw, or emits the previous batch. Returns the number of draws written to the command buffer. */
    uint64_t QueueGeometry(VkCommandBuffer cmd, VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, VkBuffer buffer,
                           VkDeviceSize offset, VkDeviceSize vertex_bytes, uint32_t vertex_count, const void* push, uint32_t push_size);
    /** @brief Emits the previous batch before changing the scissor and returns the number of draws written to the command buffer. */
    uint64_t SetScissor(VkCommandBuffer cmd, VkRect2D next);

  private:
    struct PendingGeometry
    {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
        VkDeviceSize bytes = 0;
        uint32_t count = 0;
        uint32_t push_size = 0;
        alignas(16) std::array<unsigned char, 256> push{};
    } pending_geometry_;

    VkRect2D scissor_ = {{0, 0}, {0, 0}};
    bool scissor_dirty_ = true;
    VkPipeline bound_pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout bound_layout_ = VK_NULL_HANDLE;
    VkDescriptorSet bound_descriptor_ = VK_NULL_HANDLE;
};

/** @brief Accumulates the draw and presentation copy work actually recorded into command buffers. */
struct FrameStats
{
    uint64_t recorded_draws = 0;
    uint64_t presentation_copy_pixels = 0;
};

/** @brief Rotates in-flight frame slots and manages recording state, draw batching, and synchronization recovery. */
struct FrameScheduler
{
    struct VertexSlice
    {
        VkBuffer buffer;
        VkDeviceSize offset;
    };

    /** @brief Rotates in-flight frame slots and manages recording state, draw batching, and synchronization recovery. */
    FrameScheduler() = default;
    FrameScheduler(const FrameScheduler&) = delete;
    FrameScheduler& operator=(const FrameScheduler&) = delete;

    /** @brief Creates the command pool shared by the frame slots plus each slot's buffers and synchronization objects. */
    void Initialize(const DeviceResources& device, uint32_t queue_family);
    /** @brief Adds the pixel count of the recorded canvas-to-swapchain copy. */
    void RecordPresentationCopy(uint64_t pixels) noexcept;
    /** @brief Changes the target pixel clip of the current frame and counts the draws emitted by the clip change. */
    void SetScissor(VkRect2D scissor);
    /** @brief Appends a vertex span to the current pipeline batch and records the necessary draw commands. */
    void QueueGeometry(VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, VkBuffer buffer, VkDeviceSize offset,
                       VkDeviceSize bytes, uint32_t count, const void* push, uint32_t push_size);
    /** @brief Emits the accumulating geometry batch to the current frame command buffer. */
    void FlushGeometry();
    /** @brief Retains an atlas read by this frame until its slot can be recycled safely. */
    void RetainTexture(const std::shared_ptr<VulkanTexture>& resource);
    /** @brief Starts command recording for the current frame slot. */
    void BeginRecording();
    /** @brief Begins the linear canvas render pass and sets the initial dynamic state. */
    void BeginPass(const VkRenderPassBeginInfo& pass, PixelSize size);
    /** @brief Ends the current linear canvas render pass. */
    void EndPass();
    /** @brief Waits for and recycles the frame slot about to be used, restoring synchronization objects when needed. */
    void PrepareSlot(VkDevice device);
    /** @brief Registers the synchronization recovery requirement right after acquiring a swapchain image. */
    void MarkSlotForSyncRecovery() noexcept;
    /** @brief Submits one frame with the current slot's fence and rotates to the next slot on success. */
    void Submit(VkDevice device, VkQueue queue, const VkSubmitInfo& info);

    /** @brief Checks whether there is an active frame that can accept draw commands. */
    bool IsActive() const noexcept;
    /** @brief Abandons the unsubmitted recording and registers the recovery needed before reuse. Returns whether work was discarded. */
    bool AbortRecording(DeviceResources& device) noexcept;
    /** @brief Checks whether commands or synchronization resources can no longer be reused safely. */
    bool IsInvalid() const noexcept;

    /** @brief Returns the index of the frame slot currently used for recording. */
    uint32_t GetCurrentSlot() const noexcept;
    /** @brief Ends command buffer recording and returns the raw Vulkan result. */
    VkResult EndRecording();

    FrameStats GetStats() const noexcept;
    /** @brief Reads the physical pixel width and height of this canvas. */
    Vec2 GetResolution() const noexcept;
    /** @brief Copies vertices into the current frame's staging buffer and returns the resulting buffer slice. */
    VertexSlice AllocateVertices(const DeviceResources& device, const void* data, std::size_t bytes);

    /** @brief Borrows the command buffer owned by the given frame slot. */
    VkCommandBuffer GetCommandBuffer(uint32_t slot) const noexcept;
    /** @brief Borrows the command pool shared by frame slots and upload slots. */
    VkCommandPool GetCommandPool() const noexcept;
    /** @brief Borrows the image-available semaphore of the given frame slot. */
    VkSemaphore GetImageAvailable(uint32_t slot) const noexcept;

    /** @brief Reads the stored command cleanup results. */
    const CommandCleanup& GetCleanup() const noexcept;

  private:
    static constexpr int kFramesInFlight = 2;
    static constexpr VkDeviceSize kInitialVertexCapacity = 64 * 1024;

    /** @brief Tracks command recording for the current slot, independently of its synchronization recovery. */
    enum class Phase
    {
        Idle,
        BeforeRenderPass,
        InRenderPass,
        AfterRenderPass,
        RecordingEnded
    };

    struct FrameSlot
    {
        CommandBufferOwner command_buffer;
        FenceOwner fence;
        SemaphoreOwner image_available;
        BufferAllocation vertex_buffer;
        /** @brief Retired vertex buffers referenced by this frame; must be kept until the fence signals. */
        std::vector<BufferAllocation> retired_vertex_buffers;
        /** @brief Atlases read by the current frame, released once the frame slot is recycled safely. */
        std::vector<std::shared_ptr<VulkanTexture>> retained_textures;
        SmallPointerSet<VulkanTexture> texture_refs;
        /** @brief Recreates the slot's synchronization objects when an abort or failed submit follows image acquisition. */
        bool needs_sync_rebuild = false;
    };

    FrameScheduler& operator=(FrameScheduler&&) = default;

    /** @brief Grows the current frame's vertex capacity. Old buffers referenced by recorded commands are kept until the frame ends. */
    void ReplaceVertexBuffer(const DeviceResources& device, FrameSlot& slot, VkDeviceSize size);
    /** @brief Replaces the acquire semaphore and submit fence when they can no longer be reused safely. */
    void RebuildSync(VkDevice device, FrameSlot& slot);
    /** @brief Waits for the current frame slot submission to finish, then releases the resources it retained. */
    void WaitAndRecycle(VkDevice device);
    /** @brief Releases the previous frame's data and references in a slot that can be reused safely. */
    void Recycle(FrameSlot& slot);
    /** @brief Ends the recording state and advances the current index to the next frame slot. */
    void CompleteSubmission() noexcept;

    /** @brief Borrows the frame slot for the current index. */
    FrameSlot& GetRecordingSlot() noexcept;

    uint64_t recorded_draws_ = 0;
    uint64_t presentation_copy_pixels_ = 0;
    GeometryBatch geometry_;
    Vec2 resolution_{};
    /** @brief Allocates command buffers for frame and upload slots; must be released after those buffers. */
    CommandPoolOwner command_pool_;
    std::array<FrameSlot, kFramesInFlight> slots_;
    /** @brief Frame slot index rotated after a successful submit, independent of the swapchain image index. */
    uint32_t recording_slot_ = 0;
    VkDeviceSize vertex_cursor_ = 0;
    Phase phase_ = Phase::Idle;
    CommandCleanup cleanup_;
};
}
