#include <utility>

#include <vk_window_lib/graphics_device.hpp>
#include <vk_window_lib/texture.hpp>

#include "image.hpp"

namespace vk_window_lib
{
GraphicsDevice::GraphicsDevice(std::shared_ptr<VulkanSharedResources> shared) noexcept : shared_(std::move(shared)) {}

bool GraphicsDevice::IsValid() const noexcept
{
    return shared_ != nullptr;
}

bool GraphicsDevice::IsUsable() const noexcept
{
    return GetStatus() == GraphicsDeviceStatus::Ready;
}

bool GraphicsDevice::IsSameDevice(const GraphicsDevice& other) const noexcept
{
    return shared_ && shared_ == other.shared_;
}

bool GraphicsDevice::CanUse(const Texture& texture) const noexcept
{
    return texture.IsValid() && IsSameDevice(texture.GetDevice());
}

TextureLoadTask GraphicsDevice::LoadTextureAsync(std::string path, TextureOptions options) const
{
    if (!shared_) throw UsageError("GraphicsDevice is not valid");

    return TextureLoadTask::Start(std::move(path), options);
}

Texture GraphicsDevice::LoadTexture(std::string_view path, TextureOptions options) const
{
    if (!shared_) throw UsageError("GraphicsDevice is not valid");

    const DecodedImage image = LoadImageFile(path);
    return CreateTexture(image.size, image.rgba8, options);
}
}
