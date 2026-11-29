#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "draw_list.hpp"
#include "vulkan_common.hpp"
#include "vulkan_device.hpp"

namespace vk_window_lib
{
/** @brief RGBA16 canvas format blended in linear space. */
constexpr VkFormat kCanvasFormat = VK_FORMAT_R16G16B16A16_UNORM;
/** @brief sRGB BGRA8 swapchain format used for presentation. */
constexpr VkFormat kPresentationFormat = VK_FORMAT_B8G8R8A8_SRGB;

/** @brief Resource bundle releasing the framebuffer, view, image, and memory in reverse order. */
struct ImageAttachment
{
    MemoryOwner memory;
    ImageOwner image;
    ImageViewOwner view;
    FramebufferOwner framebuffer;
};

/** @brief Creates a linear canvas and framebuffer for the given extent and render pass. */
ImageAttachment CreateColorAttachment(const DeviceResources& device, VkExtent2D extent, VkRenderPass pass);

/** @brief Sampled image shared by frame slots, upload slots, and shared texture handles. */
struct VulkanTexture
{
    /** @brief Stores the pixel size, format, sampling descriptor, and image resources. */
    VulkanTexture(PixelSize size, VkFormat format, int bytes_per_pixel, std::shared_ptr<DeviceResources> owner,
                  std::shared_ptr<DescriptorPoolOwner> pool);
    const PixelSize size;
    /** @brief Image format used for upload and sampling. */
    const VkFormat format;
    /** @brief Bytes per pixel in tightly packed upload data. */
    const int bytes_per_pixel;
    /** @brief Extends the lifetime of the logical device used by the image and descriptor. */
    std::shared_ptr<DeviceResources> device_owner;
    /** @brief Retains the pool that actually allocated the descriptor set so the set is destroyed first. */
    std::shared_ptr<DescriptorPoolOwner> pool_owner;
    ImageAttachment attachment;
    DescriptorSetOwner set;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    /** @brief Number of mip levels in the image view, at least one. */
    std::uint32_t mip_levels = 1;
};

/** @brief Records an image access barrier that can also change the layout. The caller supplies the access masks and pipeline stages. */
void TransitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags src_access,
                     VkPipelineStageFlags src_stage, VkAccessFlags dst_access, VkPipelineStageFlags dst_stage, std::uint32_t base_mip_level = 0,
                     std::uint32_t level_count = 1);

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
/** @brief Retains the Vulkan results of the end and reset operations performed when a command is aborted. */
struct CommandCleanup
{
    /** @brief Refuses further use when an earlier command cleanup error was left behind. */
    void RequireUsable(std::string_view owner) const;
    /** @brief Rethrows the primary exception inside a handler, appending the stored cleanup diagnostics. */
    [[noreturn]] void Rethrow(std::string_view owner) const;

    /** @brief Checks whether ending or resetting the command failed during cleanup. */
    bool HasFailed() const noexcept;

    /** @brief Builds diagnostic text containing each cleanup result. */
    std::string Describe(std::string_view owner) const;
    VkResult end_result = VK_SUCCESS;
    VkResult reset_result = VK_SUCCESS;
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
    /** @brief Stores the physical pixel width and height of the current draw target. */
    void SetResolution(Vec2 value) noexcept;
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
    void BeginPass(const VkRenderPassBeginInfo& pass, VkExtent2D extent);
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
    static constexpr VkDeviceSize kInitialVertexCapacity = 64 * 1024;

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
    bool frame_active_ = false;
    bool render_pass_active_ = false;
    bool command_recording_ = false;
    CommandCleanup cleanup_;
};

}
