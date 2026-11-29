#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <tuple>

#include "font.hpp"
#include "vulkan_context.hpp"
#include "vulkan_device.hpp"
#include "vulkan_pipelines.hpp"
#include "vulkan_runtime.hpp"
#include "vulkan_swapchain.hpp"

namespace vk_window_lib
{
/** @brief Vulkan instance, logical device, descriptors, upload slots, and draw pipelines shared by all windows on the main thread. */
struct VulkanSharedResources
{
    /** @brief Owns the instance, logical device, and sampling descriptor resources. */
    std::shared_ptr<DeviceResources> device_resources = std::make_shared<DeviceResources>();
    /** @brief Render pass and all graphics pipelines that depend on the device and canvas format. */
    std::shared_ptr<PipelineResources> pipelines = std::make_shared<PipelineResources>();
    /** @brief Shared upload command pool, initialized after uploads and released last. */
    CommandPoolOwner upload_pool;
    /** @brief Upload slot shared by all windows and textures. */
    UploadContext uploads;
    /** @brief Identity incremented on each device creation, used to diagnose exposed device handles. */
    uint64_t generation = 0;
    /** @brief Text engines shared by font path and atlas budget; must be destroyed before the device and pipelines. */
    std::map<std::tuple<std::string, int, int, int>, std::shared_ptr<FontRenderer>> fonts;

    /** @brief Waits for the device to stop, then destroys shared resources in reverse member order. */
    ~VulkanSharedResources();

    /** @brief Creates the shared upload command pool and initializes the upload context. */
    void InitializeUploads();
    /** @brief Creates a glyph atlas on the shared device. */
    std::shared_ptr<VulkanTexture> CreateAtlas(PixelSize size);
    /** @brief Creates an RGBA8 sRGB texture on the shared device and submits its upload. */
    std::shared_ptr<VulkanTexture> CreateTexture(PixelSize size, std::span<const unsigned char> rgba8, TextureOptions options = {});
    /** @brief Records and submits the upload after all pixels are ready. */
    void SubmitUploads(std::span<const TextureUpload> uploads);
    /** @brief Waits for the device to idle, replaces the texture region, and rebuilds the available mip chain. */
    void UpdateTexture(const std::shared_ptr<VulkanTexture>& texture, PixelRegion region, std::span<const unsigned char> rgba8);
    /** @brief Gets or creates the text engine shared for the given font and budget. */
    FontRenderer& AcquireFont(std::string_view path, const FontConfig& config);
    /** @brief Finds an existing shared text engine without triggering font loading. */
    FontRenderer* FindFont(std::string_view path, const FontConfig& config) const;
};

/** @brief Owns shared backend resources plus the window-specific swapchain and frame slots in dependency order. */
struct VulkanContextState
{

    /** @brief Stores the shared resource references and builds the swapchain resources from the window configuration. */
    explicit VulkanContextState(std::shared_ptr<VulkanSharedResources> resources, bool transparent, bool vsync);
    /** @brief Waits for the device to stop, then destroys resources in reverse member order. */
    ~VulkanContextState();

    /** @brief Refuses further recording on a failed device, frame, or upload state. */
    void RequireUsable() const;

    /** @brief Checks whether the device and both command recording states can still be reused. */
    bool IsUsable() const noexcept;
    /** @brief Records the queue this window borrows exclusively or falls back to. */
    void SetQueue(QueueLease lease) noexcept;
    /** @brief Borrows the queue used for submission and presentation. */
    VkQueue GetQueue() const noexcept
    {
        return queue_.queue;
    }
    /** @brief Borrows the family index of the submission queue. */
    uint32_t GetQueueFamily() const noexcept
    {
        return queue_.family;
    }
    /** @brief Owns the shared backend resources; destroyed last. */
    std::shared_ptr<VulkanSharedResources> shared;
    /** @brief Alias pointing to the same device as shared->device_resources. */
    std::shared_ptr<DeviceResources> device_resources;
    /** @brief Alias pointing to the same pipelines as shared->pipelines. */
    std::shared_ptr<PipelineResources> pipelines;
    /** @brief Surface, presentable images, and linear canvas. Frame slots are destroyed before them. */
    SwapchainResources swapchain_resources;
    /** @brief Window frame slots using the shared upload context. */
    FrameScheduler frames;

  private:
    QueueLease queue_{};
};
}
