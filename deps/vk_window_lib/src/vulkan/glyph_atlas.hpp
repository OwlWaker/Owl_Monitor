#pragma once

#include <memory>
#include <span>
#include <vector>

#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
struct VulkanSharedResources;
struct VulkanTexture;

/** @brief Owns the coverage bytes and retains the atlas page until this upload is submitted. */
struct GlyphUpload
{
    std::shared_ptr<VulkanTexture> texture;
    PixelRegion region;
    std::vector<unsigned char> pixels;
};

/** @brief Allocates a sampled, single-channel glyph atlas page on the shared device. */
std::shared_ptr<VulkanTexture> CreateGlyphAtlas(VulkanSharedResources& backend, PixelSize size);
/** @brief Submits the prepared coverage updates as a single upload batch. */
void SubmitGlyphUploads(VulkanSharedResources& backend, std::span<const GlyphUpload> uploads);
}
