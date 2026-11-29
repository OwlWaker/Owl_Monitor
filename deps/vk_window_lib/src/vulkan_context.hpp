#pragma once

#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "geometry.hpp"

namespace vk_window_lib
{
class FontRenderer;

class DrawList;
class GraphicsDevice;
struct RenderStats;
struct VulkanContextState;
struct VulkanSharedResources;
struct VulkanTexture;

/** @brief Holds the target image, the physical pixel region, and independently owned bytes pending upload. */
struct TextureUpload
{
    std::shared_ptr<VulkanTexture> texture;
    PixelRegion region;
    std::vector<unsigned char> pixels;
};

/** @brief Manages the Vulkan swapchain, command submission, and glyph atlas of a single native window. */
class VulkanContext
{
  public:
    /** @brief Manages the Vulkan swapchain, command submission, and glyph atlas of a single native window. */
    VulkanContext(void* native_window, bool transparent, bool vsync, const GraphicsDevice& device);
    VulkanContext(const VulkanContext&) = delete;
    ~VulkanContext();
    VulkanContext& operator=(const VulkanContext&) = delete;

    /** @brief Begins recording a full frame or the given pixel region; returns empty when it cannot begin. */
    std::optional<PixelRegion> BeginFrame(std::optional<FramebufferRect> region);
    /** @brief Executes the semantic draw list, submits GPU work, and requests presentation. */
    void SubmitFrame(const DrawList& list);
    /** @brief Abandons an unsubmitted recording, marking the swapchain and synchronization objects for recovery when needed. */
    void AbortFrame() noexcept;

    /** @brief Records the physical framebuffer size of the native window. */
    void SetDrawableSize(PixelSize size);
    /** @brief The current canvas needs one full-frame draw before it can be used for partial redraws. */
    void InvalidateCanvas() noexcept;
    /** @brief Returns the pixel extent actually used by the swapchain. */
    PixelSize GetPixelSize() const;
    /** @brief Reports whether the swapchain needs to be rebuilt before presentation can be retried. */
    bool NeedsPresentationRetry() const;
    /** @brief Checks whether the device, frame slots, and upload state are still usable. */
    bool IsUsable() const noexcept;
    /** @brief Collects cumulative statistics for frame drawing, canvas transitions, and the upload subsystem. */
    RenderStats GetRenderStats() const;
    /** @brief Reads back a canvas region outside a frame as top-left-origin, unmodified sRGB RGBA8. */
    std::vector<std::uint8_t> ReadPixels(PixelRegion region) const;

    /** @brief Creates a single-channel glyph atlas on the owning device and allocates a sampling descriptor set. */
    std::shared_ptr<VulkanTexture> CreateAtlas(PixelSize size);
    /** @brief Creates an RGBA8 sRGB texture on the owning device and submits the full pixel upload. */
    std::shared_ptr<VulkanTexture> CreateTexture(PixelSize size, std::span<const unsigned char> rgba8, TextureOptions options = {});
    /** @brief Checks whether the texture belongs to the shared device used by this context. */
    bool OwnsTexture(const VulkanTexture& texture) const noexcept;
    /** @brief Returns the explicit device handle used by this context. */
    GraphicsDevice GetGraphicsDevice() const;

    /** @brief Records and submits the upload after all pixels are ready. */
    void SubmitUploads(std::span<const TextureUpload> uploads);
    /** @brief Gets or creates the text engine sharing atlases on this device. */
    FontRenderer& AcquireFont(std::string_view path, const FontConfig& config);
    /** @brief Finds an existing shared text engine without triggering font loading. */
    FontRenderer* FindFont(std::string_view path, const FontConfig& config) const;

  private:
    /** @brief Resolves the requested device; a null handle automatically takes the shared device. */
    static std::shared_ptr<VulkanSharedResources> ResolveSharedResources(const GraphicsDevice& requested);
    /** @brief Executes one frame of commands in order, selecting the Vulkan pipeline each draw operation needs. */
    void ExecuteDrawList(const DrawList& list);
    /** @brief Records the canvas transition, submits this frame, and hands the acquired image to the present queue. */
    void SubmitActiveFrame(const DrawList& list);

    std::unique_ptr<VulkanContextState> state_;
};
}
