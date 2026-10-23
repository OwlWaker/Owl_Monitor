// context_swapchain.cpp - 交换链及其图像视图、帧缓冲与 present 信号量的建立、校验与拆解
#include "context_internal.hpp"

#include <algorithm>
#include <vector>

namespace vu
{
using namespace detail;

namespace detail
{

// 释放交换链以及建在它之上的一切，并清掉句柄
void DestroySwapchain(VulkanContextState& s)
{
    s.framebuffers.clear();
    s.swapchain_views.clear();
    s.render_finished.clear();
    s.swapchain_images.clear();
    s.swapchain.Reset();
}

// 校验 surface 真的支持渲染通道要求的 sRGB 格式与 FIFO；不满足就明确失败，而不是交给 vkCreateSwapchainKHR
void ValidateSurfaceFormat(VulkanContextState& s)
{
    if (s.physical == VK_NULL_HANDLE || s.surface == VK_NULL_HANDLE)
        throw Error("Cannot validate a surface without a device and a surface");

    uint32_t format_count = 0;
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(s.physical, s.surface, &format_count, nullptr),
          "Cannot query the surface formats");
    if (format_count == 0)
        throw Error("The surface reports no supported format");
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(s.physical, s.surface, &format_count, formats.data()),
          "Cannot get the surface formats");

    bool has_format = false;
    for (const VkSurfaceFormatKHR& format : formats)
    {
        // 单个 UNDEFINED 表示 surface 没有偏好，任何格式都可以
        if (format.format == VK_FORMAT_UNDEFINED ||
            (format.format == VK_FORMAT_B8G8R8A8_SRGB &&
             format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR))
        {
            has_format = true;
            break;
        }
    }
    if (!has_format)
        throw Error("The surface does not support B8G8R8A8_SRGB with sRGB nonlinear color space");

    uint32_t mode_count = 0;
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(s.physical, s.surface, &mode_count, nullptr),
          "Cannot query the surface present modes");
    if (mode_count == 0)
        throw Error("The surface reports no present mode");
    std::vector<VkPresentModeKHR> modes(mode_count);
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(s.physical, s.surface, &mode_count, modes.data()),
          "Cannot get the surface present modes");

    bool has_fifo = false;
    for (VkPresentModeKHR mode : modes)
        if (mode == VK_PRESENT_MODE_FIFO_KHR)
            has_fifo = true;
    if (!has_fifo)
        throw Error("The surface does not support FIFO present mode");

    VkBool32 present = VK_FALSE;
    Check(vkGetPhysicalDeviceSurfaceSupportKHR(s.physical, s.queue_family, s.surface, &present),
          "Cannot query the queue present support");
    if (present != VK_TRUE)
        throw Error("The chosen queue family cannot present to the surface");

    s.swapchain_format = VK_FORMAT_B8G8R8A8_SRGB;
    s.present_mode = VK_PRESENT_MODE_FIFO_KHR;
}

// 创建（或重建）交换链及其图像视图、帧缓冲与 present 信号量；失败抛 vu::Error
void CreateSwapchain(VulkanContextState& s)
{
    if (s.surface == VK_NULL_HANDLE)
        throw Error("Cannot create a swapchain without a surface");

    VkSurfaceCapabilitiesKHR caps{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(s.physical, s.surface, &caps) != VK_SUCCESS)
        throw Error("Cannot query the surface capabilities");

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX || extent.height == UINT32_MAX || extent.width == 0 ||
        extent.height == 0)
    {
        // surface 把尺寸交回给调用方（MoltenVK 正是如此），或者还没拿到 drawable 时给 0；都用记录的像素尺寸
        extent.width = (uint32_t)(s.drawable_w > 0 ? s.drawable_w : 1);
        extent.height = (uint32_t)(s.drawable_h > 0 ? s.drawable_h : 1);
    }
    extent.width = std::max(1u, std::min(extent.width, caps.maxImageExtent.width));
    extent.height = std::max(1u, std::min(extent.height, caps.maxImageExtent.height));

    // 固定两张交换链图像（双缓冲，垂直同步由 FIFO 提供）；surface 的下限更大时以它为准，上限更小时夹到上限
    uint32_t image_count = 2;
    if (image_count < caps.minImageCount)
        image_count = caps.minImageCount;
    if (caps.maxImageCount > 0 && image_count > caps.maxImageCount)
        image_count = caps.maxImageCount;

    // 透明窗口必须选非 OPAQUE 合成，否则 MoltenVK 会把 CAMetalLayer 改回 opaque，桌面透不出来；它未必提供
    // PRE_MULTIPLIED（实测 macOS 上只给 POST_MULTIPLIED / INHERIT），所以按可用性依次退让，三者都没有就只能留在
    // OPAQUE，此时透明无法生效。不透明窗口优先 OPAQUE，拿不到时同样退回预乘
    VkCompositeAlphaFlagBitsKHR composite = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (s.transparent)
    {
        if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)
            composite = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
        else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR)
            composite = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)
            composite = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    }
    else if ((caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) == 0)
    {
        composite = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    }

    VkSwapchainCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    ci.surface = s.surface;
    ci.minImageCount = image_count;
    ci.imageFormat = s.swapchain_format;
    ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    // 只有测试读回才额外请求 TRANSFER_SRC；surface 必须支持这组用途
    VkImageUsageFlags image_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (s.readback_enabled)
        image_usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if ((caps.supportedUsageFlags & image_usage) != image_usage)
        throw Error("The surface does not support the required image usage");
    ci.imageUsage = image_usage;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = composite;
    // 对应调用方过去在 CAMetalLayer 上设的 displaySyncEnabled，FIFO 即垂直同步
    ci.presentMode = s.present_mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = s.swapchain;

    VulkanContextState::SwapchainOwner swapchain(
        VulkanHandleDeleter<VkSwapchainKHR, VkDevice, vkDestroySwapchainKHR>{s.device});
    if (vkCreateSwapchainKHR(s.device, &ci, nullptr, swapchain.Put()) != VK_SUCCESS)
        throw Error("Cannot create the swapchain");

    // 新的已经建好，旧的这一套现在可以拆了
    DestroySwapchain(s);
    s.swapchain = std::move(swapchain);
    s.swapchain_extent = extent;

    uint32_t count = 0;
    Check(vkGetSwapchainImagesKHR(s.device, s.swapchain, &count, nullptr),
          "Cannot query the swapchain images");
    if (count == 0)
        throw Error("The swapchain has no images");
    s.swapchain_images.resize(count);
    Check(vkGetSwapchainImagesKHR(s.device, s.swapchain, &count, s.swapchain_images.data()),
          "Cannot get the swapchain images");
    s.swapchain_images.resize(count);

    VkSemaphoreCreateInfo sem_ci{};
    sem_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    s.swapchain_views.resize(count);
    s.render_finished.resize(count);
    s.framebuffers.resize(count);

    for (uint32_t i = 0; i < count; ++i)
    {
        s.swapchain_views[i].SetDeleter(
            VulkanHandleDeleter<VkImageView, VkDevice, vkDestroyImageView>{s.device});
        s.render_finished[i].SetDeleter(
            VulkanHandleDeleter<VkSemaphore, VkDevice, vkDestroySemaphore>{s.device});
        s.framebuffers[i].SetDeleter(
            VulkanHandleDeleter<VkFramebuffer, VkDevice, vkDestroyFramebuffer>{s.device});
        VkImageViewCreateInfo view_ci{};
        view_ci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_ci.image = s.swapchain_images[i];
        view_ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_ci.format = kColorFormat;
        view_ci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(s.device, &view_ci, nullptr, s.swapchain_views[i].Put()) != VK_SUCCESS)
            throw Error("Cannot create a swapchain image view");

        const VkImageView attachment = s.swapchain_views[i].Get();
        VkFramebufferCreateInfo fb_ci{};
        fb_ci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb_ci.renderPass = s.render_pass;
        fb_ci.attachmentCount = 1;
        fb_ci.pAttachments = &attachment;
        fb_ci.width = extent.width;
        fb_ci.height = extent.height;
        fb_ci.layers = 1;
        if (vkCreateFramebuffer(s.device, &fb_ci, nullptr, s.framebuffers[i].Put()) != VK_SUCCESS)
            throw Error("Cannot create a swapchain framebuffer");

        if (vkCreateSemaphore(s.device, &sem_ci, nullptr, s.render_finished[i].Put()) != VK_SUCCESS)
            throw Error("Cannot create a render finished semaphore");
    }

    s.pixel_w = (int)extent.width;
    s.pixel_h = (int)extent.height;
    s.swapchain_dirty = false;
}

} // namespace detail

} // namespace vu
