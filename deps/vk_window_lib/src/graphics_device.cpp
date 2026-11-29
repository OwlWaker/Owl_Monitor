#include <utility>

#include <vk_window_lib/graphics_device.hpp>
#include <vk_window_lib/texture.hpp>

#include "image.hpp"
#include "vulkan_state.hpp"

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

GraphicsDeviceStatus GraphicsDevice::GetStatus() const noexcept
{
    if (!shared_ || shared_->device_resources->GetDevice() == VK_NULL_HANDLE) return GraphicsDeviceStatus::Unavailable;

    if (shared_->device_resources->IsLost()) return GraphicsDeviceStatus::Lost;

    if (shared_->device_resources->IsUnusable() || !shared_->pipelines->IsReady() || !shared_->upload_pool || shared_->uploads.IsInvalid())
    {
        return GraphicsDeviceStatus::Unavailable;
    }
    return GraphicsDeviceStatus::Ready;
}

std::uint64_t GraphicsDevice::GetGeneration() const noexcept
{
    if (!shared_) return 0;

    return shared_->generation;
}

bool GraphicsDevice::IsSameDevice(const GraphicsDevice& other) const noexcept
{
    return shared_ && shared_ == other.shared_;
}

bool GraphicsDevice::CanUse(const Texture& texture) const noexcept
{
    return texture.IsValid() && IsSameDevice(texture.GetDevice());
}

Texture GraphicsDevice::CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options) const
{
    if (!shared_) throw UsageError("GraphicsDevice is not valid");

    return Texture(*this, shared_->CreateTexture(size, rgba8, options));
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

void DebugMarkDeviceLost(const GraphicsDevice& device)
{
    if (device.shared_) device.shared_->device_resources->MarkLost();
}
}
