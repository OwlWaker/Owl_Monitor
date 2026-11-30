#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_metal.h>

#include "vulkan/device.hpp"
#include "vulkan/swapchain.hpp"

namespace vk_window_lib
{
SwapchainResources::SwapchainResources(bool transparent) : transparent_(transparent) {}

VkSurfaceKHR SwapchainResources::GetSurface() const noexcept
{
    return surface_.Get();
}

VkExtent2D SwapchainResources::GetExtent() const noexcept
{
    return swapchain_extent_;
}

const ImageAttachment& SwapchainResources::GetCanvas() const
{
    return canvas_;
}

bool SwapchainResources::CanRedrawRegion() const noexcept
{
    return canvas_valid_;
}

void SwapchainResources::InvalidateCanvas() noexcept
{
    canvas_valid_ = false;
}

VkImage SwapchainResources::GetCurrentImage() const
{
    return swapchain_.images[image_index_].image;
}

VkSemaphore SwapchainResources::GetRenderFinished() const
{
    return swapchain_.images[image_index_].render_finished.Get();
}

bool SwapchainResources::NeedsRetry() const noexcept
{
    return swapchain_dirty_;
}

void SwapchainResources::RequestRebuild() noexcept
{
    swapchain_dirty_ = true;
}

void SwapchainResources::MarkFrameRecordingStarted(VkResult acquire_result) noexcept
{
    swapchain_dirty_ = false;
    surface_extent_check_pending_ = acquire_result == VK_SUBOPTIMAL_KHR;
}

void SwapchainResources::SetPresentMode(VkPresentModeKHR mode) noexcept
{
    present_mode_ = mode;
}

void SwapchainResources::AttachWindow(VkInstance instance, void* window)
{
    if (!window || instance == VK_NULL_HANDLE) throw UsageError("Cannot attach to a window without an instance");

    layer_ = CreateWindowMetalLayer(window);
    surface_.SetDeleter({instance});
    VkMetalSurfaceCreateInfoEXT info{};
    info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
    info.pLayer = reinterpret_cast<const CAMetalLayer*>(layer_.get());
    Check(vkCreateMetalSurfaceEXT(instance, &info, nullptr, surface_.Put()), "Cannot create the Metal surface");
    ConfigureMetalLayer(layer_.get(), transparent_);
    native_window_ = window;
    RequestRebuild();
}

void SwapchainResources::SetDrawableSize(PixelSize size)
{
    if (size.width == drawable_size_.width && size.height == drawable_size_.height) return;

    drawable_size_ = size;
    InvalidateCanvas();
    RequestRebuild();
    SetMetalLayerSize(layer_.get(), size.width, size.height, native_window_);
}

VkResult SwapchainResources::Acquire(VkDevice device, VkSemaphore available)
{
    const auto result = vkAcquireNextImageKHR(device, swapchain_.handle, UINT64_MAX, available, VK_NULL_HANDLE, &image_index_);

    if (result == VK_ERROR_OUT_OF_DATE_KHR) RequestRebuild();

    return result;
}

void SwapchainResources::Present(VkQueue queue)
{
    const VkSemaphore finished = GetRenderFinished();
    const VkSwapchainKHR chain = swapchain_.handle.Get();
    VkPresentInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &finished;
    info.swapchainCount = 1;
    info.pSwapchains = &chain;
    info.pImageIndices = &image_index_;
    const VkResult result = vkQueuePresentKHR(queue, &info);
    canvas_valid_ = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;

    // A suboptimal swapchain is still usable, so only its extent is checked; only an actually invalid one is rebuilt.
    if (result == VK_SUBOPTIMAL_KHR) surface_extent_check_pending_ = true;

    else if (result != VK_SUCCESS)
    {
        swapchain_dirty_ = true;

        if (result != VK_ERROR_OUT_OF_DATE_KHR) Check(result, "Cannot present the frame");
    }
}

static VkExtent2D ChooseSwapchainExtent(const VkSurfaceCapabilitiesKHR& caps, PixelSize drawable_size)
{
    // Live-resize notifications can arrive before Core Animation updates the layer bounds, so use the latest content area physical size.
    const uint32_t min_width = std::max(1u, caps.minImageExtent.width);
    const uint32_t min_height = std::max(1u, caps.minImageExtent.height);
    const uint32_t max_width = std::max(min_width, caps.maxImageExtent.width);
    const uint32_t max_height = std::max(min_height, caps.maxImageExtent.height);
    return {std::clamp(static_cast<uint32_t>(drawable_size.width), min_width, max_width),
            std::clamp(static_cast<uint32_t>(drawable_size.height), min_height, max_height)};
}

static uint32_t ChooseSwapchainImageCount(const VkSurfaceCapabilitiesKHR& caps)
{
    uint32_t count = 2;

    if (count < caps.minImageCount) count = caps.minImageCount;

    if (caps.maxImageCount > 0 && count > caps.maxImageCount) count = caps.maxImageCount;

    return count;
}

static std::optional<VkCompositeAlphaFlagBitsKHR> ChooseCompositeAlpha(const VkSurfaceCapabilitiesKHR& caps, bool transparent)
{
    constexpr std::array transparent_preference{VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                                                VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR};
    constexpr std::array opaque_preference{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR};
    const auto* preferred = &opaque_preference;

    if (transparent) preferred = &transparent_preference;

    for (const auto mode : *preferred)
    {
        if (caps.supportedCompositeAlpha & mode) return mode;
    }
    return std::nullopt;
}

bool SwapchainResources::PrepareForAcquire(DeviceResources& resources, VkQueue queue, VkRenderPass render_pass)
{
    if (drawable_size_.width <= 0 || drawable_size_.height <= 0) return false;

    const bool rebuild_required = swapchain_dirty_ || !swapchain_.handle;

    if (!rebuild_required && !surface_extent_check_pending_) return true;

    if (surface_ == VK_NULL_HANDLE) throw Error("Cannot create a swapchain without a surface");

    VkSurfaceCapabilitiesKHR caps{};
    Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(resources.GetPhysicalDevice(), surface_, &caps), "Cannot query the surface capabilities");

    if (caps.maxImageExtent.width == 0 || caps.maxImageExtent.height == 0) return false;

    const VkExtent2D extent = ChooseSwapchainExtent(caps, drawable_size_);

    // MoltenVK can report suboptimal when the layer's natural size differs from the drawable; rebuilding at the same size does not help.
    if (rebuild_required || extent.width != swapchain_extent_.width || extent.height != swapchain_extent_.height)
    {
        RebuildSwapchain(resources, queue, render_pass, caps, extent);
    }

    swapchain_dirty_ = false;
    surface_extent_check_pending_ = false;
    return true;
}

static std::vector<VkImage> GetSwapchainImages(VkDevice device, VkSwapchainKHR swapchain)
{
    uint32_t count = 0;
    Check(vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr), "Cannot query the swapchain images");

    if (count == 0) throw Error("The swapchain has no images");

    std::vector<VkImage> images(count);
    Check(vkGetSwapchainImagesKHR(device, swapchain, &count, images.data()), "Cannot get the swapchain images");
    images.resize(count);
    return images;
}

void SwapchainResources::RebuildSwapchain(DeviceResources& resources, VkQueue queue, VkRenderPass render_pass, const VkSurfaceCapabilitiesKHR& caps,
                                          VkExtent2D extent)
{
    const VkDevice device = resources.GetDevice();
    const VkResult wait_result = vkQueueWaitIdle(queue);
    resources.ObserveResult(wait_result);
    Check(wait_result, "Cannot wait for the window queue");

    const auto composite = ChooseCompositeAlpha(caps, transparent_);

    if (!composite) throw Error("The surface supports no composite alpha mode");

    // MoltenVK may implement format conversion with a draw, so declare both color attachment and transfer destination usage.
    constexpr VkImageUsageFlags kImageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if ((caps.supportedUsageFlags & kImageUsage) != kImageUsage) throw Error("The surface does not support the required image usage");

    VkSwapchainCreateInfoKHR create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    create_info.surface = surface_;
    create_info.minImageCount = ChooseSwapchainImageCount(caps);
    create_info.imageFormat = kPresentationFormat;
    create_info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    create_info.imageExtent = extent;
    create_info.imageArrayLayers = 1;
    create_info.imageUsage = kImageUsage;
    create_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    create_info.preTransform = caps.currentTransform;
    create_info.compositeAlpha = *composite;
    create_info.presentMode = present_mode_;
    create_info.clipped = VK_TRUE;
    create_info.oldSwapchain = swapchain_.handle;

    Swapchain next_swapchain;
    next_swapchain.handle.SetDeleter({device});
    try
    {
        Check(vkCreateSwapchainKHR(device, &create_info, nullptr, next_swapchain.handle.Put()), "Cannot create the swapchain");
        PreserveMetalLayerContentsSize(layer_.get());
        const auto images = GetSwapchainImages(device, next_swapchain.handle);

        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        next_swapchain.images.resize(images.size());
        for (std::size_t i = 0; i < images.size(); ++i)
        {
            auto& entry = next_swapchain.images[i];
            entry.image = images[i];
            entry.render_finished.SetDeleter({device});
            Check(vkCreateSemaphore(device, &semaphore_info, nullptr, entry.render_finished.Put()), "Cannot create a render finished semaphore");
        }

        if (canvas_extent_.width != extent.width || canvas_extent_.height != extent.height)
        {
            auto next_canvas = CreateColorAttachment(resources, extent, render_pass);
            std::swap(canvas_, next_canvas);
            canvas_extent_ = extent;
            InvalidateCanvas();
        }

        // Everything is ready; after the swap the local object releases the replaced resources.
        std::swap(swapchain_, next_swapchain);
        swapchain_extent_ = extent;
    }
    catch (...)
    {
        // The old swapchain is retired once passed to the creation call, so release it even if creation or a later allocation fails.
        swapchain_.images.clear();
        swapchain_.handle.Reset();
        RequestRebuild();
        throw;
    }
}
}
