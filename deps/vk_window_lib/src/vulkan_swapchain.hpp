#pragma once

#include <cstdint>
#include <vector>

#include "platform.hpp"
#include "vulkan_common.hpp"
#include "vulkan_device.hpp"
#include "vulkan_runtime.hpp"

namespace vk_window_lib
{
/** @brief Owns the window's Metal surface, swapchain, and a linear canvas independent of the swapchain images. */
struct SwapchainResources
{

    /** @brief Stores the window's transparency and vertical sync configuration. */
    SwapchainResources(bool transparent, bool vsync);
    SwapchainResources(const SwapchainResources&) = delete;
    SwapchainResources& operator=(const SwapchainResources&) = delete;

    /** @brief Validates the chosen device and queue against the surface formats, modes, and transform capabilities, and selects the present mode. */
    void ValidateSurfaceFormat(const DeviceResources& device);
    /** @brief Installs a Metal layer on GLFW's NSWindow and creates the Vulkan surface. */
    void AttachWindow(const DeviceResources& device, void* window);
    /** @brief Submits the present request for the current image and flags a rebuild or extent check based on the result. */
    void Present(VkQueue queue);
    /** @brief Registers a swapchain rebuild request to handle before the next frame acquisition. */
    void RequestRebuild() noexcept;
    /** @brief Confirms recording started and clears the temporary rebuild flag; a suboptimal acquire defers the surface extent check. */
    void MarkFrameRecordingStarted(VkResult acquire_result) noexcept;
    /** @brief Synchronizes the Metal layer drawable size and requests a rebuild when it changes. */
    void SetDrawableSize(PixelSize size);

    /** @brief Prepares the surface extent or swapchain for acquisition as needed. @return False while the surface has no valid size. */
    bool PrepareForAcquire(DeviceResources& device, VkQueue queue, VkRenderPass render_pass);
    /** @brief Checks whether the swapchain has been flagged for rebuild. */
    bool NeedsRetry() const noexcept;

    /** @brief Returns the physical width and height actually used by the swapchain. */
    VkExtent2D GetExtent() const noexcept;

    /** @brief Borrows the linear canvas this window keeps across frames. */
    const ImageAttachment& GetCanvas() const;
    /** @brief Whether the last presented canvas can serve as the base for a partial redraw. */
    bool CanRedrawRegion() const noexcept;
    /** @brief Borrows the current canvas layout for readback or the next recording. */
    VkImageLayout GetCanvasLayout() const noexcept;
    /** @brief Records the canvas layout after command recording. */
    void SetCanvasLayout(VkImageLayout layout) noexcept;
    /** @brief Requires the entire canvas to be redrawn first. */
    void InvalidateCanvas() noexcept;
    /** @brief Borrows the swapchain image acquired this frame. */
    VkImage GetCurrentImage() const;

    /** @brief Acquires the next swapchain image and records its index. */
    VkResult Acquire(VkDevice device, VkSemaphore available);

    /** @brief Borrows the render-finished semaphore paired with the current image index. */
    VkSemaphore GetRenderFinished() const;

    /** @brief Borrows the Vulkan surface handle of this window. */
    VkSurfaceKHR GetSurface() const noexcept;

  private:
    /** @brief The render-finished semaphore can only be reused after the same image is acquired again. */
    struct PresentationImage
    {
        VkImage image = VK_NULL_HANDLE;
        SemaphoreOwner render_finished;
    };

    struct Swapchain
    {
        SwapchainOwner handle;
        std::vector<PresentationImage> images;
    };

    /** @brief Creates the swapchain and its resources, replacing the current ones once everything is ready. */
    void RebuildSwapchain(DeviceResources& resources, VkQueue queue, VkRenderPass render_pass, const VkSurfaceCapabilitiesKHR& caps,
                          VkExtent2D extent);

    const bool transparent_ = false;
    void* native_window_ = nullptr;
    const bool vsync_ = true;

    MetalLayer layer_;
    SurfaceOwner surface_;
    Swapchain swapchain_;
    VkPresentModeKHR present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    VkExtent2D swapchain_extent_ = {0, 0};
    ImageAttachment canvas_;
    VkExtent2D canvas_extent_ = {0, 0};
    bool canvas_valid_ = false;
    VkImageLayout canvas_layout_ = VK_IMAGE_LAYOUT_UNDEFINED;

    PixelSize drawable_size_{};
    uint32_t image_index_ = 0;
    /** @brief Set when the swapchain is invalid or recording was aborted; a rebuild is required before reuse. */
    bool swapchain_dirty_ = false;
    /** @brief After a suboptimal result the surface extent must be checked; the swapchain can be reused when it is unchanged. */
    bool surface_extent_check_pending_ = false;
};
}
