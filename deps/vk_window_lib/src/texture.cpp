#include <future>
#include <optional>
#include <string>
#include <utility>

#include <vk_window_lib/texture.hpp>

#include "image.hpp"
#include "vulkan_runtime.hpp"
#include "vulkan_state.hpp"

namespace vk_window_lib
{
Texture::Texture(GraphicsDevice device, std::shared_ptr<VulkanTexture> resource) noexcept : device_(std::move(device)), resource_(std::move(resource))
{
}

bool Texture::IsValid() const noexcept
{
    return resource_ != nullptr;
}

PixelSize Texture::GetSize() const
{
    if (!resource_) return {};

    return resource_->size;
}

const GraphicsDevice& Texture::GetDevice() const noexcept
{
    return device_;
}

struct TextureLoadTask::Impl
{
    explicit Impl(std::string path, TextureOptions options)
        : future(std::async(std::launch::async, [path = std::move(path)] { return LoadImageFile(path); })), options(options)
    {
    }

    std::future<DecodedImage> future;
    TextureOptions options;
};

TextureLoadTask::TextureLoadTask() noexcept = default;
TextureLoadTask::~TextureLoadTask() = default;
TextureLoadTask::TextureLoadTask(TextureLoadTask&& other) noexcept = default;
TextureLoadTask& TextureLoadTask::operator=(TextureLoadTask&& other) noexcept = default;

TextureLoadTask::TextureLoadTask(std::shared_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

TextureLoadTask TextureLoadTask::Start(std::string path, TextureOptions options)
{
    return TextureLoadTask(std::make_shared<Impl>(std::move(path), options));
}

bool TextureLoadTask::IsValid() const noexcept
{
    return impl_ && impl_->future.valid();
}

bool TextureLoadTask::IsReady() const
{
    if (!IsValid()) return false;

    return impl_->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

Texture TextureLoadTask::Wait(const GraphicsDevice& device)
{
    if (!IsValid()) throw UsageError("TextureLoadTask is not valid");

    if (!device.IsValid()) throw UsageError("TextureLoadTask requires a valid graphics device");

    DecodedImage image = impl_->future.get();
    return device.CreateTexture(image.size, image.rgba8, impl_->options);
}

std::optional<Texture> TextureLoadTask::TryTake(const GraphicsDevice& device)
{
    if (!IsReady()) return std::nullopt;

    return Wait(device);
}

void Texture::Update(PixelRegion region, std::span<const std::uint8_t> rgba8)
{
    if (!resource_ || !device_.shared_) throw UsageError("Texture::Update requires a valid texture");

    device_.shared_->UpdateTexture(resource_, region, rgba8);
}

void Texture::Reset() noexcept
{
    resource_.reset();
    device_ = GraphicsDevice{};
}
}
