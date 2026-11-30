#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <vk_window_lib/graphics_device.hpp>
#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
struct VulkanTexture;
class GraphicsDevice;
class Renderer;
class TextureLoadTask;
class Window;

/** @brief Shared-ownership GPU texture handle. Copies do not copy pixels; GPU resources are reclaimed when the last handle is destroyed or Reset. */
class Texture
{
  public:
    /** @brief Constructs an empty handle with IsValid false. */
    Texture() noexcept = default;

    /** @brief Queries whether the handle holds drawable texture resources. */
    bool IsValid() const noexcept;
    /** @brief Reads the texture's pixel size. An empty handle returns a zero size. */
    PixelSize GetSize() const;
    /** @brief Reads the device that created the texture. An empty handle returns an empty device. */
    const GraphicsDevice& GetDevice() const noexcept;
    /** @brief Replaces one region of the texture with RGBA8 pixels and rebuilds the mip chain when needed. */
    /// @param region Target pixel region, which must lie entirely inside the texture.
    /// @param rgba8 Tightly packed RGBA8 pixels with the origin at the region's top-left.
    /// @exception UsageError The texture is invalid, the region is out of bounds, or the pixel count does not match.
    /// @exception Error The upload failed.
    void Update(PixelRegion region, std::span<const std::uint8_t> rgba8);
    /** @brief Releases the reference held by this handle; the GPU texture is reclaimed when the last handle is reset or destroyed. */
    void Reset() noexcept;

    /** @brief Equivalent to IsValid. */
    explicit operator bool() const noexcept
    {
        return IsValid();
    }

  private:
    friend class GraphicsDevice;
    friend class Renderer;

    /** @brief Constructs a texture handle from a GraphicsDevice. */
    Texture(GraphicsDevice device, std::shared_ptr<VulkanTexture> resource) noexcept;

    GraphicsDevice device_;
    std::shared_ptr<VulkanTexture> resource_;
};

/** @brief One-shot task that decodes an image in the background and uploads it as a texture on the calling thread. */
class TextureLoadTask
{
  public:
    /** @brief Constructs an empty task. */
    TextureLoadTask() noexcept;
    ~TextureLoadTask();
    TextureLoadTask(const TextureLoadTask&) = delete;
    TextureLoadTask& operator=(const TextureLoadTask&) = delete;
    /** @brief Transfers task ownership. */
    TextureLoadTask(TextureLoadTask&& other) noexcept;
    TextureLoadTask& operator=(TextureLoadTask&& other) noexcept;

    /** @brief Queries whether the task holds a background decode. */
    bool IsValid() const noexcept;
    /** @brief Queries whether decoding has completed, without waiting or rethrowing decode exceptions. */
    bool IsReady() const;
    /** @brief Waits for decoding to complete and creates the texture on the calling thread. @exception Error Decoding or texture creation failed. */
    Texture Wait(const GraphicsDevice& device);
    /** @brief Creates the texture if decoding has completed, otherwise returns an empty value.
     * @exception Error Decoding or texture creation failed. */
    std::optional<Texture> TryTake(const GraphicsDevice& device);

  private:
    friend class GraphicsDevice;
    friend class Window;
    struct Impl;

    explicit TextureLoadTask(std::unique_ptr<Impl> impl) noexcept;
    /** @brief Starts decoding in the background without binding a device. */
    static TextureLoadTask Start(std::string path, TextureOptions options);

    std::unique_ptr<Impl> impl_;
};
}
