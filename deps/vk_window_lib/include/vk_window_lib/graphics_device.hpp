#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
/** @brief Availability status of a shared device handle. */
enum class GraphicsDeviceStatus
{
    /** @brief Empty handle, initialization not finished, or resources no longer usable. */
    Unavailable,
    /** @brief The device, shared pipelines, and upload context can submit work. */
    Ready,
    /** @brief The device reported loss; old textures and windows cannot migrate to a new device. */
    Lost
};

class Texture;
class TextureLoadTask;
struct VulkanSharedResources;

/** @brief Shared-ownership graphics device handle.
 * The device is created by the first window and can later be passed explicitly to other windows or used to create textures. */
class GraphicsDevice
{
  public:
    /** @brief Constructs an empty device handle with IsValid false. */
    GraphicsDevice() noexcept = default;

    /** @brief Queries whether the handle references device resources. */
    bool IsValid() const noexcept;
    /** @brief Queries whether the device and shared pipelines can still submit work. */
    bool IsUsable() const noexcept;
    /** @brief Queries the device status; Lost means old windows must be destroyed and a new device created. */
    GraphicsDeviceStatus GetStatus() const noexcept;
    /** @brief Returns the device identity generation; an empty handle returns 0. */
    std::uint64_t GetGeneration() const noexcept;
    /** @brief Determines whether two handles reference the same device. */
    bool IsSameDevice(const GraphicsDevice& other) const noexcept;
    /** @brief Determines whether the texture was created by the same device and is still valid. */
    bool CanUse(const Texture& texture) const noexcept;

    /** @brief Creates an RGBA8 sRGB texture on the device and submits a pixel upload. */
    Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {}) const;
    /** @brief Decodes an image file and creates a texture on the device. */
    Texture LoadTexture(std::string_view path, TextureOptions options = {}) const;
    /** @brief Starts decoding an image in the background, then uploads it as a texture on the calling thread when decoding completes. */
    TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {}) const;

  private:
    friend class Window;
    friend class Texture;
    friend class VulkanContext;
    friend void DebugMarkDeviceLost(const GraphicsDevice& device);

    /** @brief Constructs a device handle from a window context or from inside a texture. */
    explicit GraphicsDevice(std::shared_ptr<VulkanSharedResources> shared) noexcept;

    std::shared_ptr<VulkanSharedResources> shared_;
};
}
