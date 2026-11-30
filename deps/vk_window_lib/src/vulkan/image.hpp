#pragma once

#include <cstdint>
#include <memory>

#include "vulkan/common.hpp"

namespace vk_window_lib
{
struct DeviceResources;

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
}
