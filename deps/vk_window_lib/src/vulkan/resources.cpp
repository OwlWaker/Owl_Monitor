#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <vk_window_lib/texture.hpp>

#include "geometry.hpp"
#include "text.hpp"
#include "vulkan/glyph_atlas.hpp"
#include "vulkan/image.hpp"
#include "vulkan/resources.hpp"

namespace vk_window_lib
{
BufferAllocation::BufferAllocation(VkDevice device, VkDeviceSize capacity) : memory({device}), buffer({device}), device(device), capacity(capacity) {}

BufferAllocation::BufferAllocation(BufferAllocation&& other) noexcept
    : memory(std::move(other.memory)), buffer(std::move(other.buffer)), mapped(std::exchange(other.mapped, nullptr)), device(other.device),
      capacity(std::exchange(other.capacity, 0))
{
}

BufferAllocation& BufferAllocation::operator=(BufferAllocation&& other) noexcept
{
    if (this != &other)
    {
        ReleaseMapping();
        buffer.Reset();
        memory.Reset();
        memory = std::move(other.memory);
        buffer = std::move(other.buffer);
        mapped = std::exchange(other.mapped, nullptr);
        device = other.device;
        capacity = std::exchange(other.capacity, 0);
    }
    return *this;
}

BufferAllocation::~BufferAllocation()
{
    ReleaseMapping();
}

void BufferAllocation::ReleaseMapping() noexcept
{
    if (mapped)
    {
        vkUnmapMemory(device, memory);
        mapped = nullptr;
    }
}

uint32_t FindMemoryType(VkPhysicalDevice physical, uint32_t type_bits, VkMemoryPropertyFlags props)
{
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(physical, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
    {
        if ((type_bits & (1u << i)) != 0 && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
    }
    return kNoMemoryType;
}

BufferAllocation CreateBuffer(VkPhysicalDevice physical, VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props)
{
    BufferAllocation allocation(device, size);
    VkBufferCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ci.size = size;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    Check(vkCreateBuffer(device, &ci, nullptr, allocation.buffer.Put()), "Cannot create the buffer");

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, allocation.buffer, &req);

    const uint32_t memory_type = FindMemoryType(physical, req.memoryTypeBits, props);
    if (memory_type == kNoMemoryType)
    {
        char msg[160];
        snprintf(msg, sizeof(msg), "No memory type for the buffer (type bits 0x%x, flags 0x%x)", req.memoryTypeBits, (unsigned)props);
        throw Error(msg);
    }

    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type;
    Check(vkAllocateMemory(device, &ai, nullptr, allocation.memory.Put()), "Cannot allocate the buffer memory");
    Check(vkBindBufferMemory(device, allocation.buffer, allocation.memory, 0), "Cannot bind the buffer memory");

    if ((props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0)
    {
        Check(vkMapMemory(device, allocation.memory, 0, VK_WHOLE_SIZE, 0, &allocation.mapped), "Cannot map the buffer memory");
    }
    return allocation;
}

VulkanTexture::VulkanTexture(PixelSize size, VkFormat format, int bytes_per_pixel, std::shared_ptr<DeviceResources> owner,
                             std::shared_ptr<DescriptorPoolOwner> pool)
    : size(size), format(format), bytes_per_pixel(bytes_per_pixel), device_owner(std::move(owner)), pool_owner(std::move(pool)),
      set(VulkanDescriptorSetDeleter{device_owner->GetDevice(), pool_owner->Get()})
{
}

void TransitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags src_access,
                     VkPipelineStageFlags src_stage, VkAccessFlags dst_access, VkPipelineStageFlags dst_stage, std::uint32_t base_mip_level,
                     std::uint32_t level_count)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base_mip_level, level_count, 0, 1};
    barrier.srcAccessMask = src_access;
    barrier.dstAccessMask = dst_access;
    vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

static ImageAttachment CreateImage(const DeviceResources& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
                                   VkFormatFeatureFlags features, std::uint32_t mip_levels = 1)
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device.GetPhysicalDevice(), &properties);

    if (extent.width > properties.limits.maxImageDimension2D || extent.height > properties.limits.maxImageDimension2D)
    {
        throw UsageError("Texture size exceeds the device limit");
    }

    VkFormatProperties format_properties{};
    vkGetPhysicalDeviceFormatProperties(device.GetPhysicalDevice(), format, &format_properties);
    if ((format_properties.optimalTilingFeatures & features) != features)
    {
        throw Error("Texture format lacks the required atlas or attachment capabilities");
    }

    const VkDevice logical = device.GetDevice();
    ImageAttachment result;
    result.memory.SetDeleter({logical});
    result.image.SetDeleter({logical});
    result.view.SetDeleter({logical});

    VkImageCreateInfo image_ci{};
    image_ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_ci.imageType = VK_IMAGE_TYPE_2D;
    image_ci.format = format;
    image_ci.extent = {extent.width, extent.height, 1};
    image_ci.mipLevels = mip_levels;
    image_ci.arrayLayers = 1;
    image_ci.samples = VK_SAMPLE_COUNT_1_BIT;
    image_ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_ci.usage = usage;
    image_ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image_ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    Check(vkCreateImage(logical, &image_ci, nullptr, result.image.Put()), "Cannot create the texture image");

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(logical, result.image, &req);
    const uint32_t memory_type = FindMemoryType(device.GetPhysicalDevice(), req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (memory_type == kNoMemoryType) throw Error("No device local memory type for the texture");

    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type;
    Check(vkAllocateMemory(logical, &ai, nullptr, result.memory.Put()), "Cannot allocate the texture memory");
    Check(vkBindImageMemory(logical, result.image, result.memory, 0), "Cannot bind the texture memory");

    VkImageViewCreateInfo view_ci{};
    view_ci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_ci.image = result.image;
    view_ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_ci.format = format;
    view_ci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mip_levels, 0, 1};
    Check(vkCreateImageView(logical, &view_ci, nullptr, result.view.Put()), "Cannot create the texture image view");
    return result;
}

ImageAttachment CreateColorAttachment(const DeviceResources& device, VkExtent2D extent, VkRenderPass pass)
{
    constexpr VkImageUsageFlags kUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    constexpr VkFormatFeatureFlags kFeatures = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                                               VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT;
    auto result = CreateImage(device, extent, kCanvasFormat, kUsage, kFeatures);
    const VkImageView view = result.view.Get();
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = pass;
    info.attachmentCount = 1;
    info.pAttachments = &view;
    info.width = extent.width;
    info.height = extent.height;
    info.layers = 1;
    result.framebuffer.SetDeleter({device.GetDevice()});
    Check(vkCreateFramebuffer(device.GetDevice(), &info, nullptr, result.framebuffer.Put()), "Cannot create the color framebuffer");
    return result;
}

static std::shared_ptr<VulkanTexture> CreateTextureImage(VulkanSharedResources& s, PixelSize size, VkFormat format, int bytes_per_pixel,
                                                         std::uint32_t mip_levels = 1)
{
    if (size.width <= 0 || size.height <= 0) throw UsageError("Texture size must be positive");

    auto texture = std::make_shared<VulkanTexture>(size, format, bytes_per_pixel, s.device_resources, s.device_resources->RetainDescriptorPool());
    texture->mip_levels = mip_levels;
    const VkExtent2D extent{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
    VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VkFormatFeatureFlags features =
        VK_FORMAT_FEATURE_TRANSFER_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;

    if (mip_levels > 1)
    {
        usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        features |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
    }
    texture->attachment = CreateImage(*s.device_resources, extent, format, usage, features, mip_levels);
    return texture;
}

static DescriptorSetOwner AllocateSampledImageDescriptor(VulkanSharedResources& s, VkImageView view, VkSampler linear_sampler,
                                                         VkSampler nearest_sampler, std::shared_ptr<DescriptorPoolOwner>& pool_owner)
{
    const VkDevice device = s.device_resources->GetDevice();
    pool_owner = s.device_resources->RetainDescriptorPool();
    VkDescriptorSetAllocateInfo set_ai{};
    set_ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_ai.descriptorPool = pool_owner->Get();
    set_ai.descriptorSetCount = 1;
    const VkDescriptorSetLayout font_set_layout = s.device_resources->GetHandles().font_set_layout;
    set_ai.pSetLayouts = &font_set_layout;
    DescriptorSetOwner set;
    VkResult set_result = vkAllocateDescriptorSets(device, &set_ai, set.Put());
    if (set_result == VK_ERROR_OUT_OF_POOL_MEMORY || set_result == VK_ERROR_FRAGMENTED_POOL)
    {
        s.device_resources->GrowDescriptorPool();
        pool_owner = s.device_resources->RetainDescriptorPool();
        set_ai.descriptorPool = pool_owner->Get();
        set_result = vkAllocateDescriptorSets(device, &set_ai, set.Put());
    }
    Check(set_result, "Cannot allocate the texture descriptor set");
    // The descriptor set must be returned to the pool that actually allocated it, even when growth has replaced the current pool.
    set.SetDeleter({device, set_ai.descriptorPool});

    VkDescriptorImageInfo image_infos[2]{};
    image_infos[0].sampler = linear_sampler;
    image_infos[0].imageView = view;
    image_infos[0].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    image_infos[1].sampler = nearest_sampler;
    image_infos[1].imageView = view;
    image_infos[1].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet writes[2]{};
    for (uint32_t index = 0; index < 2; ++index)
    {
        writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[index].dstSet = set;
        writes[index].dstBinding = index;
        writes[index].descriptorCount = 1;
        writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[index].pImageInfo = &image_infos[index];
    }
    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    return set;
}

VulkanSharedResources::~VulkanSharedResources()
{
    if (device_resources->GetDevice() != VK_NULL_HANDLE) vkDeviceWaitIdle(device_resources->GetDevice());
}

std::shared_ptr<VulkanTexture> CreateGlyphAtlas(VulkanSharedResources& backend, PixelSize size)
try
{
    backend.uploads.RequireUsable();
    auto texture = CreateTextureImage(backend, size, VK_FORMAT_R8_UNORM, 1);
    const auto handles = backend.device_resources->GetHandles();
    texture->set =
        AllocateSampledImageDescriptor(backend, texture->attachment.view, handles.atlas_sampler, handles.nearest_sampler, texture->pool_owner);
    return texture;
}
catch (const VulkanError& error)
{
    backend.device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
    throw;
}

std::shared_ptr<VulkanTexture> VulkanSharedResources::CreateTexture(PixelSize size, std::span<const unsigned char> rgba8, TextureOptions options)
try
{
    uploads.RequireUsable();
    if (size.width <= 0 || size.height <= 0) throw UsageError("Texture size must be positive");

    const std::size_t expected_size = static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4;
    if (rgba8.size() != expected_size) throw UsageError("Texture pixel data has the wrong size");

    std::uint32_t mip_levels = 1;

    if (options.generate_mipmaps)
    {
        const auto max_dimension = static_cast<std::uint32_t>(std::max(size.width, size.height));
        mip_levels = std::bit_width(max_dimension);
    }

    auto texture = CreateTextureImage(*this, size, VK_FORMAT_R8G8B8A8_SRGB, 4, mip_levels);
    texture->set = AllocateSampledImageDescriptor(*this, texture->attachment.view, device_resources->GetHandles().atlas_sampler,
                                                  device_resources->GetHandles().nearest_sampler, texture->pool_owner);

    try
    {
        uploads.Begin(*device_resources);
        uploads.QueueTextureRegion(*device_resources, texture, PixelRegion{0, 0, size.width, size.height}, rgba8);

        if (mip_levels > 1) uploads.QueueMipmaps(*device_resources, texture);

        uploads.End(*device_resources);
    }
    catch (...)
    {
        device_resources->ObserveException(std::current_exception());
        uploads.Abort(*device_resources);
        uploads.GetCleanup().Rethrow("Upload");
    }
    return texture;
}
catch (const VulkanError& error)
{
    device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
    throw;
}

void VulkanSharedResources::UpdateTexture(const std::shared_ptr<VulkanTexture>& texture, PixelRegion region, std::span<const unsigned char> rgba8)
{
    uploads.RequireUsable();

    if (!texture) throw UsageError("Texture update requires a valid texture");

    if (texture->device_owner != device_resources) throw UsageError("Texture belongs to a different Vulkan device");

    if (!PixelRegionFits(region, texture->size)) throw UsageError("Texture update rectangle exceeds the texture");

    const std::size_t expected_size = static_cast<std::size_t>(region.width) * static_cast<std::size_t>(region.height) * 4;

    if (rgba8.size() != expected_size) throw UsageError("Texture update data has the wrong size");

    const VkDevice device = device_resources->GetDevice();
    const VkResult wait_result = vkDeviceWaitIdle(device);
    device_resources->ObserveResult(wait_result);
    Check(wait_result, "Cannot wait for the device before updating a texture");

    try
    {
        uploads.Begin(*device_resources);
        uploads.QueueTextureRegion(*device_resources, texture, region, rgba8);

        if (texture->mip_levels > 1) uploads.QueueMipmaps(*device_resources, texture);

        uploads.End(*device_resources);
    }
    catch (...)
    {
        device_resources->ObserveException(std::current_exception());
        uploads.Abort(*device_resources);
        uploads.GetCleanup().Rethrow("Upload");
    }
}

void SubmitGlyphUploads(VulkanSharedResources& backend, std::span<const GlyphUpload> glyphs)
{
    auto& uploads = backend.uploads;
    auto& device = *backend.device_resources;
    uploads.RequireUsable();

    try
    {
        uploads.Begin(device);
        for (const auto& glyph : glyphs)
        {
            uploads.QueueTextureRegion(device, glyph.texture, glyph.region, glyph.pixels);
        }
        uploads.End(device);
    }
    catch (...)
    {
        device.ObserveException(std::current_exception());
        uploads.Abort(device);
        uploads.GetCleanup().Rethrow("Upload");
    }
}

static auto MakeFontKey(std::string_view path, const FontConfig& config)
{
    return std::make_tuple(std::string(path), config.atlas_size, config.max_pages, config.max_size_caches);
}

FontRenderer& VulkanSharedResources::AcquireFont(std::string_view path, const FontConfig& config)
{
    auto key = MakeFontKey(path, config);
    auto entry = fonts.find(key);

    if (entry == fonts.end()) entry = fonts.emplace(std::move(key), std::make_shared<FontRenderer>(*this, path, config)).first;

    return *entry->second;
}

FontRenderer* VulkanSharedResources::FindFont(std::string_view path, const FontConfig& config) const
{
    const auto entry = fonts.find(MakeFontKey(path, config));

    if (entry == fonts.end()) return nullptr;

    return entry->second.get();
}

Texture GraphicsDevice::CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options) const
{
    if (!shared_) throw UsageError("GraphicsDevice is not valid");

    return Texture(*this, shared_->CreateTexture(size, rgba8, options));
}

PixelSize Texture::GetSize() const
{
    if (!resource_) return {};

    return resource_->size;
}

void Texture::Update(PixelRegion region, std::span<const std::uint8_t> rgba8)
{
    if (!resource_ || !device_.shared_) throw UsageError("Texture::Update requires a valid texture");

    device_.shared_->UpdateTexture(resource_, region, rgba8);
}
}
