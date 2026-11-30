#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <tuple>

#include "vulkan/device.hpp"
#include "vulkan/pipelines.hpp"
#include "vulkan/upload.hpp"

namespace vk_window_lib
{
class FontRenderer;
enum class GraphicsDeviceStatus;
struct FontConfig;

/** @brief Vulkan instance, logical device, descriptors, upload slots, and draw pipelines shared by all windows on the main thread. */
struct VulkanSharedResources
{
    /** @brief Owns the instance, logical device, and sampling descriptor resources. */
    const std::shared_ptr<DeviceResources> device_resources = std::make_shared<DeviceResources>();
    /** @brief Render pass and all graphics pipelines that depend on the device and canvas format. */
    PipelineResources pipelines;
    /** @brief Shared command pool, released after its upload command buffers. */
    CommandPoolOwner upload_pool;
    /** @brief Upload slot shared by all windows and textures. */
    UploadContext uploads;
    /** @brief Identity incremented on each device creation, used to diagnose exposed device handles. */
    uint64_t generation = 0;
    /** @brief Text engines shared by font path and atlas budget; must be destroyed before the device and pipelines. */
    std::map<std::tuple<std::string, int, int, int>, std::shared_ptr<FontRenderer>> fonts;

    /** @brief Waits for the device to stop, then destroys shared resources in reverse member order. */
    ~VulkanSharedResources();

    /** @brief Reports whether the device and the shared resources can accept work. */
    GraphicsDeviceStatus GetStatus() const noexcept;
    /** @brief Creates the shared upload command pool and initializes the upload context. */
    void InitializeUploads();
    /** @brief Creates an RGBA8 sRGB texture on the shared device and submits its upload. */
    std::shared_ptr<VulkanTexture> CreateTexture(PixelSize size, std::span<const unsigned char> rgba8, TextureOptions options = {});
    /** @brief Waits for the device to idle, replaces the texture region, and rebuilds the available mip chain. */
    void UpdateTexture(const std::shared_ptr<VulkanTexture>& texture, PixelRegion region, std::span<const unsigned char> rgba8);
    /** @brief Gets or creates the text engine shared for the given font and budget. */
    FontRenderer& AcquireFont(std::string_view path, const FontConfig& config);
    /** @brief Finds an existing shared text engine without triggering font loading. */
    FontRenderer* FindFont(std::string_view path, const FontConfig& config) const;
};
}
