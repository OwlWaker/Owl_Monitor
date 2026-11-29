#include <algorithm>
#include <bit>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <limits>

#include "vulkan_state.hpp"

namespace vk_window_lib
{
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

void VulkanSharedResources::InitializeUploads()
{
    if (upload_pool) throw UsageError("Upload resources are already initialized");

    const VkDevice device = device_resources->GetDevice();

    if (device == VK_NULL_HANDLE) throw UsageError("Upload initialization requires a device");

    upload_pool.SetDeleter({device});
    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_ci.queueFamilyIndex = device_resources->GetHandles().queue_family;
    Check(vkCreateCommandPool(device, &pool_ci, nullptr, upload_pool.Put()), "Cannot create the upload command pool");
    uploads.Initialize(device, upload_pool);
}

FontRenderer& VulkanSharedResources::AcquireFont(std::string_view path, const FontConfig& config)
{
    auto key = std::make_tuple(std::string(path), config.atlas_size, config.max_pages, config.max_size_caches);
    auto entry = fonts.find(key);

    if (entry == fonts.end()) entry = fonts.emplace(std::move(key), std::make_shared<FontRenderer>(*this, path, config)).first;

    return *entry->second;
}

FontRenderer* VulkanSharedResources::FindFont(std::string_view path, const FontConfig& config) const
{
    auto key = std::make_tuple(std::string(path), config.atlas_size, config.max_pages, config.max_size_caches);
    const auto entry = fonts.find(key);

    if (entry == fonts.end()) return nullptr;

    return entry->second.get();
}

std::shared_ptr<VulkanTexture> VulkanSharedResources::CreateAtlas(PixelSize size)
try
{
    uploads.RequireUsable();
    auto texture = CreateTextureImage(*this, size, VK_FORMAT_R8_UNORM, 1);
    texture->set = AllocateSampledImageDescriptor(*this, texture->attachment.view, device_resources->GetHandles().atlas_sampler,
                                                  device_resources->GetHandles().nearest_sampler, texture->pool_owner);
    return texture;
}
catch (const VulkanError& error)
{
    device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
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

    const auto [texture_width, texture_height] = texture->size;
    if (region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 || region.width > texture_width - region.x ||
        region.height > texture_height - region.y)
    {
        throw UsageError("Texture update rectangle exceeds the texture");
    }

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

void VulkanSharedResources::SubmitUploads(std::span<const TextureUpload> uploads_to_submit)
{
    uploads.RequireUsable();

    try
    {
        uploads.Begin(*device_resources);
        for (const auto& upload : uploads_to_submit)
        {
            uploads.QueueTextureRegion(*device_resources, upload.texture, upload.region, upload.pixels);
        }
        uploads.End(*device_resources);
    }
    catch (...)
    {
        device_resources->ObserveException(std::current_exception());
        uploads.Abort(*device_resources);
        uploads.GetCleanup().Rethrow("Upload");
    }
}

std::shared_ptr<VulkanTexture> VulkanContext::CreateAtlas(PixelSize size)
{
    state_->RequireUsable();
    return state_->shared->CreateAtlas(size);
}

std::shared_ptr<VulkanTexture> VulkanContext::CreateTexture(PixelSize size, std::span<const unsigned char> rgba8, TextureOptions options)
{
    state_->RequireUsable();
    return state_->shared->CreateTexture(size, rgba8, options);
}

bool VulkanContext::OwnsTexture(const VulkanTexture& texture) const noexcept
{
    return texture.device_owner == state_->shared->device_resources;
}

void VulkanContext::SubmitUploads(std::span<const TextureUpload> uploads)
{
    state_->RequireUsable();
    state_->shared->SubmitUploads(uploads);
}

FontRenderer& VulkanContext::AcquireFont(std::string_view path, const FontConfig& config)
{
    state_->RequireUsable();
    return state_->shared->AcquireFont(path, config);
}

FontRenderer* VulkanContext::FindFont(std::string_view path, const FontConfig& config) const
{
    return state_->shared->FindFont(path, config);
}

bool UploadContext::IsInvalid() const noexcept
{
    return upload_state_invalid_;
}

UploadStats UploadContext::GetStats() const noexcept
{
    return {uploaded_bytes_, submissions_, wait_ms_};
}

const CommandCleanup& UploadContext::GetCleanup() const noexcept
{
    return cleanup_;
}

void UploadContext::RequireUsable() const
{
    cleanup_.RequireUsable("Upload");

    if (upload_state_invalid_) throw Error("Texture upload state is invalid after a failed upload");
}

void UploadContext::Initialize(VkDevice device, VkCommandPool pool)
{
    if (current_.upload_command) throw UsageError("Upload context is already initialized");

    VkCommandBufferAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool = pool;
    info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    info.commandBufferCount = 1;
    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    UploadSlot candidates[3];
    for (auto& slot : candidates)
    {
        slot.upload_command.SetDeleter({device, pool});
        slot.upload_fence.SetDeleter({device});
        Check(vkAllocateCommandBuffers(device, &info, slot.upload_command.Put()), "Cannot allocate an upload command buffer");
        Check(vkCreateFence(device, &fence, nullptr, slot.upload_fence.Put()), "Cannot create an upload fence");
    }
    current_ = std::move(candidates[0]);
    spare_[0] = std::move(candidates[1]);
    spare_[1] = std::move(candidates[2]);
}

void UploadContext::Begin(DeviceResources& device)
{
    if (!current_.upload_command) throw UsageError("Upload context is not initialized");

    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (upload_batch_active_) throw UsageError("BeginTextureUploads called while a batch is already active");

    Advance(device);
    Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the upload command buffer");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(current_.upload_command, &begin), "Cannot begin the upload command buffer");

    upload_batch_active_ = true;
    upload_recording_ = true;
    upload_cursor_ = 0;
    upload_touched_.clear();
    touched_index_.clear();
    current_.upload_resources.clear();
}

void UploadContext::QueueTextureRegion(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture, PixelRegion region,
                                       std::span<const unsigned char> pixels)
{
    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (!upload_batch_active_) throw UsageError("QueueTextureRegion called without BeginTextureUploads");

    if (!texture || region.width <= 0 || region.height <= 0) throw UsageError("Invalid texture upload");

    if (texture->device_owner.get() != &device) throw UsageError("Texture belongs to a different Vulkan device");

    const auto [texture_width, texture_height] = texture->size;
    if (region.x < 0 || region.y < 0 || region.width > texture_width - region.x || region.height > texture_height - region.y)
    {
        throw UsageError("Texture upload rectangle exceeds the texture");
    }

    const VkDeviceSize bytes = VkDeviceSize(region.width) * VkDeviceSize(region.height) * VkDeviceSize(texture->bytes_per_pixel);

    if (pixels.size() != bytes) throw UsageError("Texture upload data has the wrong size");

    // Buffer offsets for Vulkan image copies must be aligned to four bytes.
    VkDeviceSize buffer_offset = (upload_cursor_ + 3) & ~VkDeviceSize(3);

    // When the remaining space is insufficient, emit the current copies first and then rotate slots, waiting only for the next reusable slot.
    if (current_.staging_buffer.buffer == VK_NULL_HANDLE || buffer_offset + bytes > current_.staging_buffer.capacity)
    {
        if (upload_cursor_ > 0)
        {
            Submit(device, true);
            buffer_offset = 0;
        }

        const VkDeviceSize want = std::max<VkDeviceSize>(buffer_offset + bytes, VkDeviceSize{64} * 1024);
        const VkDeviceSize capacity = std::max<VkDeviceSize>(want, current_.staging_buffer.capacity * 2);
        if (current_.staging_buffer.capacity < want)
        {
            current_.staging_buffer = CreateBuffer(device.GetPhysicalDevice(), device.GetDevice(), capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
    }

    // Transition each atlas page layout once per submission and store it for restoration on abort.
    auto [touch_it, first_touch] = touched_index_.insert(texture.get());
    if (first_touch)
    {
        const auto resource_count = current_.upload_resources.size();
        try
        {
            current_.upload_resources.push_back(texture);
            upload_touched_.push_back({texture, texture->layout});
        }
        catch (...)
        {
            current_.upload_resources.resize(resource_count);
            touched_index_.erase(touch_it);
            throw;
        }
        if (texture->layout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            TransitionImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        else
        {
            TransitionImage(current_.upload_command, texture->attachment.image, texture->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        if (texture->layout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            // Initialize a new page with zero coverage so linear sampling yields transparent gaps between glyphs.
            const VkClearColorValue transparent{};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, texture->mip_levels, 0, 1};
            vkCmdClearColorImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &transparent, 1, &range);
            TransitionImage(current_.upload_command, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, texture->mip_levels);
        }
        texture->layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    }

    memcpy((char*)current_.staging_buffer.mapped + buffer_offset, pixels.data(), (std::size_t)bytes);

    VkBufferImageCopy copy_region{};
    copy_region.bufferOffset = buffer_offset;
    copy_region.bufferRowLength = (uint32_t)region.width;
    copy_region.bufferImageHeight = (uint32_t)region.height;
    copy_region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy_region.imageOffset = {region.x, region.y, 0};
    copy_region.imageExtent = {(uint32_t)region.width, (uint32_t)region.height, 1};
    vkCmdCopyBufferToImage(current_.upload_command, current_.staging_buffer.buffer, texture->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &copy_region);
    upload_cursor_ = buffer_offset + bytes;
}

void UploadContext::QueueMipmaps(DeviceResources& device, const std::shared_ptr<VulkanTexture>& texture)
{
    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    if (!upload_batch_active_) throw UsageError("QueueMipmaps called without BeginTextureUploads");

    if (!texture) throw UsageError("Mipmap generation requires a texture");

    if (texture->device_owner.get() != &device) throw UsageError("Texture belongs to a different Vulkan device");

    if (texture->mip_levels <= 1) return;

    if (!touched_index_.contains(texture.get())) throw UsageError("Mipmap generation requires a base-level upload in the same batch");

    const VkImage image = texture->attachment.image;
    std::uint32_t width = static_cast<std::uint32_t>(texture->size.width);
    std::uint32_t height = static_cast<std::uint32_t>(texture->size.height);

    for (std::uint32_t level = 1; level < texture->mip_levels; ++level)
    {
        TransitionImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        level - 1, 1);

        const std::uint32_t next_width = std::max(width / 2, 1u);
        const std::uint32_t next_height = std::max(height / 2, 1u);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        blit.dstOffsets[1] = {static_cast<int32_t>(next_width), static_cast<int32_t>(next_height), 1};
        vkCmdBlitImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_LINEAR);
        TransitionImage(current_.upload_command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        level - 1, 1);
        width = next_width;
        height = next_height;
    }
}

void UploadContext::End(DeviceResources& device)
{
    if (!upload_batch_active_) return;

    RequireUsable();

    if (device.IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");

    try
    {
        if (upload_touched_.empty())
        {
            const auto result = vkEndCommandBuffer(current_.upload_command);
            upload_recording_ = false;
            Check(result, "Cannot end the empty upload command buffer");
            Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the empty upload command buffer");
            current_.upload_resources.clear();
        }
        else
        {
            Submit(device, false);
            WaitAllPending(device);
        }
    }
    catch (...)
    {
        if (!upload_state_invalid_)
        {
            for (const auto& entry : upload_touched_)
            {
                entry.resources->layout = entry.original_layout;
            }
            current_.upload_resources.clear();
        }
        upload_recording_ = false;
        upload_batch_active_ = false;
        upload_cursor_ = 0;
        upload_touched_.clear();
        touched_index_.clear();
        throw;
    }
    upload_cursor_ = 0;
    upload_batch_active_ = false;
}

void UploadContext::Abort(DeviceResources& device) noexcept
{
    if (!upload_batch_active_) return;

    // After a failed wait the commands may still use resources, so do not reset the command buffer or claim the layouts were restored.
    if (device.IsUnusable() || upload_state_invalid_)
    {
        upload_touched_.clear();
        touched_index_.clear();
        upload_cursor_ = 0;
        upload_recording_ = false;
        upload_batch_active_ = false;
        return;
    }

    if (upload_recording_)
    {
        cleanup_.end_result = vkEndCommandBuffer(current_.upload_command);
        device.ObserveResult(cleanup_.end_result);
        upload_recording_ = false;
    }
    if (!device.IsUnusable())
    {
        cleanup_.reset_result = vkResetCommandBuffer(current_.upload_command, 0);
        device.ObserveResult(cleanup_.reset_result);
    }
    upload_state_invalid_ = cleanup_.HasFailed();
    if (!upload_state_invalid_)
    {
        for (const auto& entry : upload_touched_)
        {
            entry.resources->layout = entry.original_layout;
        }
        current_.upload_resources.clear();
    }
    upload_touched_.clear();
    touched_index_.clear();
    upload_cursor_ = 0;
    upload_batch_active_ = false;
}

void UploadContext::Advance(DeviceResources& device)
{
    if (current_.upload_pending)
    {
        using std::swap;
        auto& slot = spare_[next_slot_];
        swap(current_, slot);
        next_slot_ = (next_slot_ + 1) % 2;
    }
    WaitPending(device);
    // Only NOT_READY means the query is still executing; other errors must stop the upload and keep the resources.
    for (auto& slot : spare_)
    {
        if (!slot.upload_pending) continue;

        const auto result = vkGetFenceStatus(device.GetDevice(), slot.upload_fence);

        if (result == VK_NOT_READY) continue;

        if (result != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            Check(result, "Cannot query the upload fence status");
        }
        slot.upload_pending = false;
        slot.upload_resources.clear();
    }
}

void UploadContext::Submit(DeviceResources& device, bool restart)
{
    for (const auto& entry : upload_touched_)
    {
        TransitionImage(current_.upload_command, entry.resources->attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, entry.resources->mip_levels);
    }
    const auto end = vkEndCommandBuffer(current_.upload_command);
    upload_recording_ = false;
    device.ObserveResult(end);

    if (device.IsUnusable()) upload_state_invalid_ = true;

    Check(end, "Cannot end the upload command buffer");

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    const VkCommandBuffer command_buffer = current_.upload_command;
    submit.pCommandBuffers = &command_buffer;

    // Reset this slot's fence only just before submitting, so a failed submission never reuses a fence that cannot signal.
    const VkFence fence = current_.upload_fence.Get();
    VkResult result = vkResetFences(device.GetDevice(), 1, &fence);
    const char* operation = "Cannot reset the upload fence";
    if (result == VK_SUCCESS)
    {
        result = vkQueueSubmit(device.GetHandles().queue, 1, &submit, current_.upload_fence);
        operation = "Cannot submit the texture upload";
    }
    if (result != VK_SUCCESS)
    {
        // Record the Vulkan failure and attempt recovery before building the error message, which may allocate.
        device.ObserveResult(result);
        upload_state_invalid_ = device.IsUnusable();

        auto recovery = VK_SUCCESS;

        if (!device.IsUnusable()) recovery = RebuildFence(device.GetDevice());

        if (recovery != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            device.ObserveResult(recovery);
        }
        std::string detail = operation;
        if (recovery != VK_SUCCESS)
        {
            detail += "; fence recovery failed (" + std::string(VkResultName(recovery)) + ", VkResult " +
                      std::to_string(static_cast<int32_t>(recovery)) + ")";
        }
        Check(result, detail);
    }
    current_.upload_pending = true;
    ++submissions_;
    uploaded_bytes_ += upload_cursor_;

    for (const auto& entry : upload_touched_)
    {
        entry.resources->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    upload_touched_.clear();
    touched_index_.clear();
    upload_cursor_ = 0;

    if (restart)
    {
        Advance(device);
        Check(vkResetCommandBuffer(current_.upload_command, 0), "Cannot reset the upload command buffer");
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(current_.upload_command, &begin), "Cannot begin the upload command buffer");
        upload_recording_ = true;
    }
}

void UploadContext::WaitAllPending(DeviceResources& device)
{
    auto wait_slot = [&](UploadSlot& slot) {
        if (!slot.upload_pending) return;

        const VkFence fence = slot.upload_fence.Get();
        const auto wait_start = std::chrono::steady_clock::now();
        const VkResult result = vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
        wait_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wait_start).count();
        if (result != VK_SUCCESS)
        {
            upload_state_invalid_ = true;
            Check(result, "Cannot wait for the texture upload");
        }
        slot.upload_pending = false;
        slot.upload_resources.clear();
    };

    wait_slot(current_);
    for (auto& slot : spare_)
        wait_slot(slot);
}

void UploadContext::WaitPending(DeviceResources& device)
{
    if (!current_.upload_pending) return;

    const VkFence fence = current_.upload_fence.Get();
    const auto wait_start = std::chrono::steady_clock::now();
    const VkResult result = vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    wait_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wait_start).count();
    if (result != VK_SUCCESS)
    {
        upload_state_invalid_ = true;
        Check(result, "Cannot wait for the texture upload");
    }
    current_.upload_pending = false;
    current_.upload_resources.clear();
}

VkResult UploadContext::RebuildFence(VkDevice device)
{
    FenceOwner next({device});
    VkFenceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    const auto result = vkCreateFence(device, &info, nullptr, next.Put());

    if (result == VK_SUCCESS) current_.upload_fence = std::move(next);

    return result;
}
}
