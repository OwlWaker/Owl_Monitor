#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <utility>

#include <vk_window_lib/drawing.hpp>
#include <vk_window_lib/graphics_device.hpp>

#include "vulkan_state.hpp"
#include "vulkan_validation.hpp"

namespace vk_window_lib
{
static std::atomic<std::uint64_t> validation_error_count{0};

std::uint64_t GetValidationErrorCount() noexcept
{
    return validation_error_count.load(std::memory_order_relaxed);
}

static bool ValidationRequested()
{
    const char* value = std::getenv("VK_WINDOW_LIB_VALIDATION");
    return value && (std::strcmp(value, "1") == 0 || std::strcmp(value, "true") == 0);
}

static VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessageCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                                           const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
{
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) validation_error_count.fetch_add(1, std::memory_order_relaxed);

    const char* label = "warning";

    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) label = "error";

    const char* message = "(no message)";

    if (data && data->pMessage) message = data->pMessage;

    std::fprintf(stderr, "vk_window_lib validation [%s]: %s\n", label, message);
    return VK_FALSE;
}

static bool HasInstanceLayer(const char* name)
{
    uint32_t count = 0;

    if (vkEnumerateInstanceLayerProperties(&count, nullptr) != VK_SUCCESS) return false;

    std::vector<VkLayerProperties> layers(count);
    if (count > 0 && vkEnumerateInstanceLayerProperties(&count, layers.data()) != VK_SUCCESS) return false;

    for (const auto& layer : layers)
    {
        if (std::strcmp(layer.layerName, name) == 0) return true;
    }
    return false;
}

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

void VulkanCommandBufferDeleter::operator()(VkCommandBuffer command_buffer) const noexcept
{
    if (command_buffer != VK_NULL_HANDLE) vkFreeCommandBuffers(device, pool, 1, &command_buffer);
}

void VulkanDescriptorSetDeleter::operator()(VkDescriptorSet set) const noexcept
{
    if (set != VK_NULL_HANDLE) (void)vkFreeDescriptorSets(device, pool, 1, &set);
}

static std::uint8_t LinearToSrgb(float value)
{
    value = std::clamp(value, 0.0f, 1.0f);
    if (value <= 0.0031308f) return static_cast<std::uint8_t>(value * 12.92f * 255.0f + 0.5f);

    return static_cast<std::uint8_t>((1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
}

const char* VkResultName(VkResult result) noexcept
{
    switch (result)
    {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_NOT_READY: return "VK_NOT_READY";
    case VK_TIMEOUT: return "VK_TIMEOUT";
    case VK_EVENT_SET: return "VK_EVENT_SET";
    case VK_EVENT_RESET: return "VK_EVENT_RESET";
    case VK_INCOMPLETE: return "VK_INCOMPLETE";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
    case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTED_POOL";
    case VK_ERROR_OUT_OF_POOL_MEMORY: return "VK_ERROR_OUT_OF_POOL_MEMORY";
    case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
    case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
    case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
    default: return "VK_RESULT_UNKNOWN";
    }
}

void Check(VkResult result, std::string_view operation)
{
    if (result == VK_SUCCESS) return;

    throw VulkanError(std::string(operation) + " (" + VkResultName(result) + ", VkResult " + std::to_string(static_cast<int32_t>(result)) + ")",
                      static_cast<int32_t>(result));
}

bool HasAcquiredSwapchainImage(VkResult result)
{
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) return true;

    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_TIMEOUT || result == VK_NOT_READY) return false;

    Check(result, "Cannot acquire the swapchain image");
    return false;
}

DescriptorPoolOwner MakeDescriptorPool(VkDevice device)
{
    DescriptorPoolOwner pool(VulkanHandleDeleter<VkDescriptorPool, VkDevice, vkDestroyDescriptorPool>{device});
    constexpr uint32_t kAtlasPoolSets = 256;
    // Each texture set binds a linear and a nearest-neighbor sampler, so the descriptor count is twice the number of sets.
    VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kAtlasPoolSets * 2};
    VkDescriptorPoolCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    ci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    ci.maxSets = kAtlasPoolSets;
    ci.poolSizeCount = 1;
    ci.pPoolSizes = &pool_size;
    Check(vkCreateDescriptorPool(device, &ci, nullptr, pool.Put()), "Cannot create the descriptor pool");
    return pool;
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

static bool HasVulkanExtension(std::span<const VkExtensionProperties> extensions, const char* name)
{
    for (const auto& extension : extensions)
    {
        if (std::strcmp(extension.extensionName, name) == 0) return true;
    }
    return false;
}

QueueLease DeviceResources::AcquireQueue(VkSurfaceKHR surface)
{
    for (std::size_t index = 0; index < queue_slots_.size(); ++index)
    {
        auto& slot = queue_slots_[index];
        if (slot.leased || slot.queue == VK_NULL_HANDLE) continue;

        VkBool32 present = VK_FALSE;
        const VkResult support = vkGetPhysicalDeviceSurfaceSupportKHR(physical_, slot.family, surface, &present);
        if (support != VK_SUCCESS || present != VK_TRUE) continue;

        slot.leased = true;
        return {slot.queue, slot.family, static_cast<int>(index)};
    }

    if (queue_slots_.empty()) return {};
    return {queue_slots_.front().queue, queue_slots_.front().family, -1};
}

void DeviceResources::ReleaseQueue(const QueueLease& lease) noexcept
{
    if (lease.slot < 0 || static_cast<std::size_t>(lease.slot) >= queue_slots_.size()) return;

    queue_slots_[static_cast<std::size_t>(lease.slot)].leased = false;
}

DeviceHandles DeviceResources::GetHandles() const noexcept
{
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;

    if (descriptor_pool_) descriptor_pool = descriptor_pool_->Get();

    return {instance_.Get(), queue_, queue_family_, font_set_layout_.Get(), atlas_sampler_.Get(), nearest_sampler_.Get(), descriptor_pool};
}

VkDevice DeviceResources::GetDevice() const noexcept
{
    return device_.Get();
}

VkPhysicalDevice DeviceResources::GetPhysicalDevice() const noexcept
{
    return physical_;
}

std::span<const uint32_t> DeviceResources::GetQueueFamilies() const noexcept
{
    if (queue_families_.empty()) return std::span<const uint32_t>(&queue_family_, 1);

    return queue_families_;
}

bool DeviceResources::IsUnusable() const noexcept
{
    return unusable_;
}

bool DeviceResources::IsLost() const noexcept
{
    return lost_;
}

void DeviceResources::MarkUnusable() noexcept
{
    unusable_ = true;
}

void DeviceResources::MarkLost() noexcept
{
    unusable_ = true;
    lost_ = true;
}

std::shared_ptr<DescriptorPoolOwner> DeviceResources::RetainDescriptorPool() const noexcept
{
    return descriptor_pool_;
}

void DeviceResources::GrowDescriptorPool()
{
    if (!descriptor_pool_) throw UsageError("Descriptor pool growth requires initialization");

    descriptor_pool_ = std::make_shared<DescriptorPoolOwner>(MakeDescriptorPool(device_));
}

void DeviceResources::BindDevice(VkDevice parent)
{
    font_set_layout_.SetDeleter({parent});
    atlas_sampler_.SetDeleter({parent});
    nearest_sampler_.SetDeleter({parent});
}

void DeviceResources::ObserveResult(VkResult result) noexcept
{
    if (result == VK_ERROR_DEVICE_LOST) MarkLost();
}

void DeviceResources::ObserveException(const std::exception_ptr& error) noexcept
{
    if (!error) return;

    try
    {
        std::rethrow_exception(error);
    }
    catch (const VulkanError& failure)
    {
        ObserveResult(static_cast<VkResult>(failure.GetResult()));
    }
    catch (...)
    {
        return;
    }
}

DeviceResources::~DeviceResources()
{
    if (debug_messenger_ && destroy_debug_messenger_ && instance_) destroy_debug_messenger_(instance_, debug_messenger_, nullptr);
}

void DeviceResources::CreateInstance()
{
    if (instance_) throw UsageError("Device resource initialization cannot be repeated");

    uint32_t ext_count = 0;
    Check(vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, nullptr), "Cannot enumerate instance extensions");
    std::vector<VkExtensionProperties> exts(ext_count);

    if (ext_count > 0) Check(vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, exts.data()), "Cannot enumerate instance extensions");

    if (!HasVulkanExtension(exts, VK_KHR_SURFACE_EXTENSION_NAME) || !HasVulkanExtension(exts, VK_EXT_METAL_SURFACE_EXTENSION_NAME))
    {
        throw Error("The Vulkan implementation has no native surface support");
    }

    std::vector<const char*> enabled_extensions;
    enabled_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    enabled_extensions.push_back(VK_EXT_METAL_SURFACE_EXTENSION_NAME);
    // Request portability implementations such as MoltenVK when the portability enumeration extension is present.
    const bool portability = HasVulkanExtension(exts, "VK_KHR_portability_enumeration");

    if (portability) enabled_extensions.push_back("VK_KHR_portability_enumeration");

    const bool validation = ValidationRequested();
    constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";
    if (validation)
    {
        if (!HasInstanceLayer(kValidationLayer)) throw Error("VK_WINDOW_LIB_VALIDATION is set but the Khronos validation layer is not available");
        if (!HasVulkanExtension(exts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) throw Error("VK_WINDOW_LIB_VALIDATION requires VK_EXT_debug_utils");

        enabled_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "vk_window_lib";
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instance_ci{};
    instance_ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_ci.pApplicationInfo = &app;
    instance_ci.enabledExtensionCount = (uint32_t)enabled_extensions.size();
    instance_ci.ppEnabledExtensionNames = enabled_extensions.data();
    const char* validation_layer = kValidationLayer;
    if (validation)
    {
        instance_ci.enabledLayerCount = 1;
        instance_ci.ppEnabledLayerNames = &validation_layer;
    }

    if (portability) instance_ci.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;

    Check(vkCreateInstance(&instance_ci, nullptr, instance_.Put()), "Cannot create the Vulkan instance");

    if (validation)
    {
        auto create_messenger =
            reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        destroy_debug_messenger_ =
            reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (!create_messenger || !destroy_debug_messenger_) throw Error("Cannot load the debug messenger entry points");

        VkDebugUtilsMessengerCreateInfoEXT messenger_ci{};
        messenger_ci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        messenger_ci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger_ci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                   VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messenger_ci.pfnUserCallback = DebugMessageCallback;
        Check(create_messenger(instance_, &messenger_ci, nullptr, &debug_messenger_), "Cannot create the debug messenger");
    }
}

void DeviceResources::PickPhysicalDevice(SwapchainResources& swapchain)
{
    if (physical_ != VK_NULL_HANDLE || device_) throw UsageError("Device resource initialization cannot be repeated");

    if (!instance_) throw UsageError("Physical device selection requires an instance");

    const VkSurfaceKHR surface = swapchain.GetSurface();

    if (!surface) throw UsageError("Device selection requires a window surface");

    uint32_t device_count = 0;
    Check(vkEnumeratePhysicalDevices(instance_, &device_count, nullptr), "Cannot enumerate physical devices");

    if (device_count == 0) throw Error("No Vulkan physical device available");

    std::vector<VkPhysicalDevice> devices(device_count);
    Check(vkEnumeratePhysicalDevices(instance_, &device_count, devices.data()), "Cannot enumerate physical devices");
    devices.resize(device_count);

    for (VkPhysicalDevice candidate_physical : devices)
    {
        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate_physical, &family_count, nullptr);

        if (family_count == 0) continue;

        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate_physical, &family_count, families.data());

        for (uint32_t i = 0; i < family_count; ++i)
        {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;

            VkBool32 present = VK_FALSE;
            const VkResult support = vkGetPhysicalDeviceSurfaceSupportKHR(candidate_physical, i, surface, &present);

            if (support != VK_SUCCESS || present != VK_TRUE) continue;

            // Stage the device and queue for the surface check; any validation failure rolls the candidate state back.
            physical_ = candidate_physical;
            queue_family_ = i;
            try
            {
                swapchain.ValidateSurfaceFormat(*this);
            }
            catch (const Error&)
            {
                physical_ = VK_NULL_HANDLE;
                queue_family_ = 0;
                continue;
            }
            catch (...)
            {
                physical_ = VK_NULL_HANDLE;
                queue_family_ = 0;
                throw;
            }
            return;
        }
    }

    throw Error("No Vulkan device with a graphics queue that can present to the surface");
}

void DeviceResources::CreateDevice()
{
    if (!physical_) throw UsageError("Device creation requires a physical device");

    if (device_) throw UsageError("Device resource initialization cannot be repeated");

    uint32_t dev_ext_count = 0;
    Check(vkEnumerateDeviceExtensionProperties(physical_, nullptr, &dev_ext_count, nullptr), "Cannot enumerate device extensions");
    std::vector<VkExtensionProperties> dev_exts(dev_ext_count);
    if (dev_ext_count > 0)
    {
        Check(vkEnumerateDeviceExtensionProperties(physical_, nullptr, &dev_ext_count, dev_exts.data()), "Cannot enumerate device extensions");
    }

    std::vector<const char*> device_extensions;
    constexpr const char* kPresentationExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if (!HasVulkanExtension(dev_exts, kPresentationExtension)) throw Error("The Vulkan device does not support the requested presentation mode");

    device_extensions.push_back(kPresentationExtension);

    if (HasVulkanExtension(dev_exts, "VK_KHR_portability_subset")) device_extensions.push_back("VK_KHR_portability_subset");

    if (queue_families_.empty()) queue_families_.push_back(queue_family_);

    const float priority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queue_infos(queue_families_.size());
    for (std::size_t index = 0; index < queue_families_.size(); ++index)
    {
        auto& info = queue_infos[index];
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = queue_families_[index];
        info.queueCount = 1;
        info.pQueuePriorities = &priority;
    }

    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo device_ci{};
    device_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_ci.queueCreateInfoCount = static_cast<uint32_t>(queue_infos.size());
    device_ci.pQueueCreateInfos = queue_infos.data();
    device_ci.enabledExtensionCount = (uint32_t)device_extensions.size();
    device_ci.ppEnabledExtensionNames = device_extensions.data();
    device_ci.pEnabledFeatures = &features;

    DeviceOwner candidate;
    Check(vkCreateDevice(physical_, &device_ci, nullptr, candidate.Put()), "Cannot create the Vulkan device");

    device_ = std::move(candidate);
    BindDevice(device_);
    queue_slots_.clear();
    for (const uint32_t family : queue_families_)
    {
        QueueSlot slot;
        slot.family = family;
        vkGetDeviceQueue(device_, family, 0, &slot.queue);
        queue_slots_.push_back(slot);
    }
    if (!queue_slots_.empty())
    {
        queue_ = queue_slots_.front().queue;
        queue_family_ = queue_slots_.front().family;
    }
    else queue_ = VK_NULL_HANDLE;
}

static SamplerOwner MakeTextureSampler(VkDevice device, VkFilter filter)
{
    SamplerOwner sampler({device});
    VkSamplerCreateInfo sampler_ci{};
    sampler_ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_ci.magFilter = filter;
    sampler_ci.minFilter = filter;
    sampler_ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler_ci.minLod = 0.0f;
    sampler_ci.maxLod = VK_LOD_CLAMP_NONE;
    sampler_ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.maxAnisotropy = 1.0f;
    sampler_ci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    Check(vkCreateSampler(device, &sampler_ci, nullptr, sampler.Put()), "Cannot create the texture sampler");
    return sampler;
}

void DeviceResources::CreateFontDescriptors()
{
    if (!device_) throw UsageError("Font descriptors require a device");

    if (font_set_layout_ || descriptor_pool_ || atlas_sampler_ || nearest_sampler_)
        throw UsageError("Device resource initialization cannot be repeated");

    DescriptorSetLayoutOwner next_layout({device_});
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo set_ci{};
    set_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_ci.bindingCount = 2;
    set_ci.pBindings = bindings;
    Check(vkCreateDescriptorSetLayout(device_, &set_ci, nullptr, next_layout.Put()), "Cannot create the descriptor set layout");

    auto next_pool = std::make_shared<DescriptorPoolOwner>(MakeDescriptorPool(device_));
    SamplerOwner next_sampler = MakeTextureSampler(device_, VK_FILTER_LINEAR);
    SamplerOwner next_nearest_sampler = MakeTextureSampler(device_, VK_FILTER_NEAREST);
    font_set_layout_ = std::move(next_layout);
    descriptor_pool_ = std::move(next_pool);
    atlas_sampler_ = std::move(next_sampler);
    nearest_sampler_ = std::move(next_nearest_sampler);
}

SwapchainResources::SwapchainResources(bool transparent, bool vsync) : transparent_(transparent), vsync_(vsync) {}

VkSurfaceKHR SwapchainResources::GetSurface() const noexcept
{
    return surface_.Get();
}

VkExtent2D SwapchainResources::GetExtent() const noexcept
{
    return swapchain_extent_;
}

const ImageAttachment& SwapchainResources::GetCanvas() const
{
    return canvas_;
}

bool SwapchainResources::CanRedrawRegion() const noexcept
{
    return canvas_valid_;
}

VkImageLayout SwapchainResources::GetCanvasLayout() const noexcept
{
    return canvas_layout_;
}

void SwapchainResources::SetCanvasLayout(VkImageLayout layout) noexcept
{
    canvas_layout_ = layout;
}

void SwapchainResources::InvalidateCanvas() noexcept
{
    canvas_valid_ = false;
}

VkImage SwapchainResources::GetCurrentImage() const
{
    return swapchain_.images[image_index_].image;
}

VkSemaphore SwapchainResources::GetRenderFinished() const
{
    return swapchain_.images[image_index_].render_finished.Get();
}

bool SwapchainResources::NeedsRetry() const noexcept
{
    return swapchain_dirty_;
}

void SwapchainResources::RequestRebuild() noexcept
{
    swapchain_dirty_ = true;
}

void SwapchainResources::MarkFrameRecordingStarted(VkResult acquire_result) noexcept
{
    swapchain_dirty_ = false;
    surface_extent_check_pending_ = acquire_result == VK_SUBOPTIMAL_KHR;
}

void SwapchainResources::AttachWindow(const DeviceResources& device, void* window)
{
    if (!window || device.GetHandles().instance == VK_NULL_HANDLE) throw UsageError("Cannot attach to a window without an instance");

    layer_ = CreateWindowMetalLayer(window);
    surface_.SetDeleter({device.GetHandles().instance});
    VkMetalSurfaceCreateInfoEXT info{};
    info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
    info.pLayer = reinterpret_cast<const CAMetalLayer*>(layer_.get());
    Check(vkCreateMetalSurfaceEXT(device.GetHandles().instance, &info, nullptr, surface_.Put()), "Cannot create the Metal surface");
    ConfigureMetalLayer(layer_.get(), transparent_);
    native_window_ = window;
    RequestRebuild();
}

void SwapchainResources::SetDrawableSize(PixelSize size)
{
    if (size.width == drawable_size_.width && size.height == drawable_size_.height) return;

    drawable_size_ = size;
    InvalidateCanvas();
    RequestRebuild();
    SetMetalLayerSize(layer_.get(), size.width, size.height, native_window_);
}

VkResult SwapchainResources::Acquire(VkDevice device, VkSemaphore available)
{
    const auto result = vkAcquireNextImageKHR(device, swapchain_.handle, UINT64_MAX, available, VK_NULL_HANDLE, &image_index_);

    if (result == VK_ERROR_OUT_OF_DATE_KHR) RequestRebuild();

    return result;
}

void SwapchainResources::Present(VkQueue queue)
{
    const VkSemaphore finished = GetRenderFinished();
    const VkSwapchainKHR chain = swapchain_.handle.Get();
    VkPresentInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &finished;
    info.swapchainCount = 1;
    info.pSwapchains = &chain;
    info.pImageIndices = &image_index_;
    const VkResult result = vkQueuePresentKHR(queue, &info);
    canvas_valid_ = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;

    // A suboptimal swapchain is still usable, so only its extent is checked; only an actually invalid one is rebuilt.
    if (result == VK_SUBOPTIMAL_KHR) surface_extent_check_pending_ = true;

    else if (result != VK_SUCCESS)
    {
        swapchain_dirty_ = true;

        if (result != VK_ERROR_OUT_OF_DATE_KHR) Check(result, "Cannot present the frame");
    }
}

void SwapchainResources::ValidateSurfaceFormat(const DeviceResources& resources)
{
    if (resources.GetPhysicalDevice() == VK_NULL_HANDLE || surface_ == VK_NULL_HANDLE)
    {
        throw Error("Cannot validate a surface without a device and a surface");
    }

    uint32_t format_count = 0;
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(resources.GetPhysicalDevice(), surface_, &format_count, nullptr), "Cannot query the surface formats");

    if (format_count == 0) throw Error("The surface reports no supported format");

    std::vector<VkSurfaceFormatKHR> formats(format_count);
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(resources.GetPhysicalDevice(), surface_, &format_count, formats.data()),
          "Cannot get the surface formats");

    bool has_format = false;
    for (const VkSurfaceFormatKHR& format : formats)
    {
        // Vulkan reports UNDEFINED when the surface accepts whatever pixel format the application chooses.
        if (format.format == VK_FORMAT_UNDEFINED || (format.format == kPresentationFormat && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR))
        {
            has_format = true;
            break;
        }
    }
    if (!has_format) throw Error("The surface does not support B8G8R8A8_SRGB with sRGB nonlinear color space");

    uint32_t mode_count = 0;
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(resources.GetPhysicalDevice(), surface_, &mode_count, nullptr),
          "Cannot query the surface present modes");

    if (mode_count == 0) throw Error("The surface reports no present mode");

    std::vector<VkPresentModeKHR> modes(mode_count);
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(resources.GetPhysicalDevice(), surface_, &mode_count, modes.data()),
          "Cannot get the surface present modes");

    bool has_fifo = false;
    for (VkPresentModeKHR mode : modes)
    {
        if (mode == VK_PRESENT_MODE_FIFO_KHR) has_fifo = true;
    }
    if (!has_fifo) throw Error("The surface does not support FIFO present mode");

    VkBool32 present = VK_FALSE;
    Check(vkGetPhysicalDeviceSurfaceSupportKHR(resources.GetPhysicalDevice(), resources.GetHandles().queue_family, surface_, &present),
          "Cannot query the queue present support");

    if (present != VK_TRUE) throw Error("The chosen queue family cannot present to the surface");

    VkFormatProperties presentation_properties{};
    vkGetPhysicalDeviceFormatProperties(resources.GetPhysicalDevice(), kPresentationFormat, &presentation_properties);

    if (!(presentation_properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT))
    {
        throw Error("The presentation format cannot receive the encoded canvas");
    }

    present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync_)
    {
        for (VkPresentModeKHR mode : modes)
        {
            if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR)
            {
                present_mode_ = VK_PRESENT_MODE_IMMEDIATE_KHR;
                break;
            }
        }
    }
}

static VkExtent2D ChooseSwapchainExtent(const VkSurfaceCapabilitiesKHR& caps, PixelSize drawable_size)
{
    // Live-resize notifications can arrive before Core Animation updates the layer bounds, so use the latest content area physical size.
    const uint32_t min_width = std::max(1u, caps.minImageExtent.width);
    const uint32_t min_height = std::max(1u, caps.minImageExtent.height);
    const uint32_t max_width = std::max(min_width, caps.maxImageExtent.width);
    const uint32_t max_height = std::max(min_height, caps.maxImageExtent.height);
    return {std::clamp(static_cast<uint32_t>(drawable_size.width), min_width, max_width),
            std::clamp(static_cast<uint32_t>(drawable_size.height), min_height, max_height)};
}

static uint32_t ChooseSwapchainImageCount(const VkSurfaceCapabilitiesKHR& caps)
{
    uint32_t count = 2;

    if (count < caps.minImageCount) count = caps.minImageCount;

    if (caps.maxImageCount > 0 && count > caps.maxImageCount) count = caps.maxImageCount;

    return count;
}

static std::optional<VkCompositeAlphaFlagBitsKHR> ChooseCompositeAlpha(const VkSurfaceCapabilitiesKHR& caps, bool transparent)
{
    constexpr std::array transparent_preference{VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                                                VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR};
    constexpr std::array opaque_preference{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR};
    const auto* preferred = &opaque_preference;

    if (transparent) preferred = &transparent_preference;

    for (const auto mode : *preferred)
    {
        if (caps.supportedCompositeAlpha & mode) return mode;
    }
    return std::nullopt;
}

bool SwapchainResources::PrepareForAcquire(DeviceResources& resources, VkQueue queue, VkRenderPass render_pass)
{
    if (drawable_size_.width <= 0 || drawable_size_.height <= 0) return false;

    const bool rebuild_required = swapchain_dirty_ || !swapchain_.handle;

    if (!rebuild_required && !surface_extent_check_pending_) return true;

    if (surface_ == VK_NULL_HANDLE) throw Error("Cannot create a swapchain without a surface");

    VkSurfaceCapabilitiesKHR caps{};
    Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(resources.GetPhysicalDevice(), surface_, &caps), "Cannot query the surface capabilities");

    if (caps.maxImageExtent.width == 0 || caps.maxImageExtent.height == 0) return false;

    const VkExtent2D extent = ChooseSwapchainExtent(caps, drawable_size_);

    // MoltenVK can report suboptimal when the layer's natural size differs from the drawable; rebuilding at the same size does not help.
    if (rebuild_required || extent.width != swapchain_extent_.width || extent.height != swapchain_extent_.height)
    {
        RebuildSwapchain(resources, queue, render_pass, caps, extent);
    }

    swapchain_dirty_ = false;
    surface_extent_check_pending_ = false;
    return true;
}

static std::vector<VkImage> GetSwapchainImages(VkDevice device, VkSwapchainKHR swapchain)
{
    uint32_t count = 0;
    Check(vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr), "Cannot query the swapchain images");

    if (count == 0) throw Error("The swapchain has no images");

    std::vector<VkImage> images(count);
    Check(vkGetSwapchainImagesKHR(device, swapchain, &count, images.data()), "Cannot get the swapchain images");
    images.resize(count);
    return images;
}

void SwapchainResources::RebuildSwapchain(DeviceResources& resources, VkQueue queue, VkRenderPass render_pass, const VkSurfaceCapabilitiesKHR& caps,
                                          VkExtent2D extent)
{
    const VkDevice device = resources.GetDevice();
    const VkResult wait_result = vkQueueWaitIdle(queue);
    resources.ObserveResult(wait_result);
    Check(wait_result, "Cannot wait for the window queue");

    const auto composite = ChooseCompositeAlpha(caps, transparent_);

    if (!composite) throw Error("The surface supports no composite alpha mode");

    // MoltenVK may implement format conversion with a draw, so declare both color attachment and transfer destination usage.
    constexpr VkImageUsageFlags kImageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if ((caps.supportedUsageFlags & kImageUsage) != kImageUsage) throw Error("The surface does not support the required image usage");

    VkSwapchainCreateInfoKHR create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    create_info.surface = surface_;
    create_info.minImageCount = ChooseSwapchainImageCount(caps);
    create_info.imageFormat = kPresentationFormat;
    create_info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    create_info.imageExtent = extent;
    create_info.imageArrayLayers = 1;
    create_info.imageUsage = kImageUsage;
    create_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    create_info.preTransform = caps.currentTransform;
    create_info.compositeAlpha = *composite;
    create_info.presentMode = present_mode_;
    create_info.clipped = VK_TRUE;
    create_info.oldSwapchain = swapchain_.handle;

    Swapchain next_swapchain;
    next_swapchain.handle.SetDeleter({device});
    try
    {
        Check(vkCreateSwapchainKHR(device, &create_info, nullptr, next_swapchain.handle.Put()), "Cannot create the swapchain");
        PreserveMetalLayerContentsSize(layer_.get());
        const auto images = GetSwapchainImages(device, next_swapchain.handle);

        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        next_swapchain.images.resize(images.size());
        for (std::size_t i = 0; i < images.size(); ++i)
        {
            auto& entry = next_swapchain.images[i];
            entry.image = images[i];
            entry.render_finished.SetDeleter({device});
            Check(vkCreateSemaphore(device, &semaphore_info, nullptr, entry.render_finished.Put()), "Cannot create a render finished semaphore");
        }

        if (canvas_extent_.width != extent.width || canvas_extent_.height != extent.height)
        {
            auto next_canvas = CreateColorAttachment(resources, extent, render_pass);
            std::swap(canvas_, next_canvas);
            canvas_extent_ = extent;
            InvalidateCanvas();
        }

        // Everything is ready; after the swap the local object releases the replaced resources.
        std::swap(swapchain_, next_swapchain);
        swapchain_extent_ = extent;
    }
    catch (...)
    {
        // The old swapchain is retired once passed to the creation call, so release it even if creation or a later allocation fails.
        swapchain_.images.clear();
        swapchain_.handle.Reset();
        RequestRebuild();
        throw;
    }
}

namespace
{
/** @brief Vulkan resources shared on the main thread; recreated by the next window after the last one releases them. */
std::weak_ptr<VulkanSharedResources> shared_vulkan_resources;
uint64_t next_device_generation = 1;

/** @brief Acquires the shared resources that are still usable, discarding the old ones after device loss. */
std::shared_ptr<VulkanSharedResources> AcquireSharedResources()
{
    auto resources = shared_vulkan_resources.lock();

    if (resources && (resources->device_resources->GetDevice() == VK_NULL_HANDLE || resources->device_resources->IsUnusable() ||
                      !resources->pipelines->IsReady() || !resources->upload_pool))
    {
        resources.reset();
    }

    if (resources) return resources;

    auto created = std::make_shared<VulkanSharedResources>();
    created->generation = next_device_generation++;
    return created;
}
}

std::shared_ptr<VulkanSharedResources> VulkanContext::ResolveSharedResources(const GraphicsDevice& requested)
{
    if (!requested.IsValid()) return AcquireSharedResources();

    if (!requested.IsUsable()) throw Error("The requested graphics device is not usable");

    return requested.shared_;
}

// The first window creates the instance, device, pipelines, and descriptors; later windows reuse the same backend resources.
VulkanContext::VulkanContext(void* native_window, bool transparent, bool vsync, const GraphicsDevice& requested)
    : state_(std::make_unique<VulkanContextState>(ResolveSharedResources(requested), transparent, vsync))
{
    auto& s = *state_;
    auto& device = *s.device_resources;
    const bool create_device = device.GetDevice() == VK_NULL_HANDLE;

    if (create_device) device.CreateInstance();

    // Each window still needs its own Metal surface.
    s.swapchain_resources.AttachWindow(device, native_window);

    if (create_device)
    {
        device.PickPhysicalDevice(s.swapchain_resources);
        device.CreateDevice();
        device.CreateFontDescriptors();
        s.shared->InitializeUploads();
        s.pipelines->Initialize(device.GetDevice(), kCanvasFormat, device.GetHandles().font_set_layout);
    }

    // The shared device must also be validated for presenting to the new window's surface.
    else s.swapchain_resources.ValidateSurfaceFormat(device);

    if (!s.shared->upload_pool) s.shared->InitializeUploads();

    s.SetQueue(device.AcquireQueue(s.swapchain_resources.GetSurface()));
    s.frames.Initialize(device, s.GetQueueFamily());
    shared_vulkan_resources = s.shared;
}

VulkanContextState::VulkanContextState(std::shared_ptr<VulkanSharedResources> resources, bool transparent, bool vsync)
    : shared(std::move(resources)), device_resources(shared->device_resources), pipelines(shared->pipelines), swapchain_resources(transparent, vsync)
{
}

VulkanContextState::~VulkanContextState()
{
    if (queue_)
    {
        device_resources->ObserveResult(vkQueueWaitIdle(queue_.queue));
        device_resources->ReleaseQueue(queue_);
    }
}

void VulkanContextState::SetQueue(QueueLease lease) noexcept
{
    if (queue_)
    {
        device_resources->ObserveResult(vkQueueWaitIdle(queue_.queue));
        device_resources->ReleaseQueue(queue_);
    }
    queue_ = lease;
}

bool VulkanContextState::IsUsable() const noexcept
{
    return queue_ && !device_resources->IsUnusable() && !shared->uploads.IsInvalid() && !frames.IsInvalid();
}

void VulkanContextState::RequireUsable() const
{
    frames.GetCleanup().RequireUsable("Frame");
    shared->uploads.RequireUsable();

    if (!queue_) throw Error("The window has no usable Vulkan queue");

    if (device_resources->IsUnusable()) throw Error("Vulkan device is unusable; recreate the context");
}

VulkanContext::~VulkanContext() = default;

GraphicsDevice VulkanContext::GetGraphicsDevice() const
{
    return GraphicsDevice(state_->shared);
}

void VulkanContext::SetDrawableSize(PixelSize size)
{
    state_->swapchain_resources.SetDrawableSize(size);
}

void VulkanContext::InvalidateCanvas() noexcept
{
    state_->swapchain_resources.InvalidateCanvas();
}

bool VulkanContext::IsUsable() const noexcept
{
    return state_->IsUsable();
}

PixelSize VulkanContext::GetPixelSize() const
{
    const auto extent = state_->swapchain_resources.GetExtent();
    return {static_cast<int>(extent.width), static_cast<int>(extent.height)};
}

bool VulkanContext::NeedsPresentationRetry() const
{
    return state_->swapchain_resources.NeedsRetry();
}

std::vector<std::uint8_t> VulkanContext::ReadPixels(PixelRegion region) const
{
    VulkanContextState& s = *state_;
    s.RequireUsable();

    if (s.frames.IsActive()) throw UsageError("ReadPixels requires an idle window");

    auto& swapchain = s.swapchain_resources;

    if (!swapchain.CanRedrawRegion()) throw UsageError("ReadPixels requires a presented frame");

    const auto extent = swapchain.GetExtent();
    if (region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 || static_cast<uint32_t>(region.x + region.width) > extent.width ||
        static_cast<uint32_t>(region.y + region.height) > extent.height)
    {
        throw UsageError("ReadPixels region exceeds the canvas");
    }

    const VkDevice device = s.device_resources->GetDevice();
    const VkQueue queue = s.GetQueue();
    const VkResult wait_result = vkQueueWaitIdle(queue);
    s.device_resources->ObserveResult(wait_result);
    Check(wait_result, "Cannot wait for the window queue before reading pixels");

    const VkDeviceSize bytes = VkDeviceSize(region.width) * VkDeviceSize(region.height) * 8;
    BufferAllocation buffer = CreateBuffer(s.device_resources->GetPhysicalDevice(), device, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    CommandPoolOwner pool({device});
    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_ci.queueFamilyIndex = s.GetQueueFamily();
    Check(vkCreateCommandPool(device, &pool_ci, nullptr, pool.Put()), "Cannot create the readback command pool");

    CommandBufferOwner command({device, pool.Get()});
    VkCommandBufferAllocateInfo command_ci{};
    command_ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    command_ci.commandPool = pool.Get();
    command_ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command_ci.commandBufferCount = 1;
    Check(vkAllocateCommandBuffers(device, &command_ci, command.Put()), "Cannot allocate the readback command buffer");

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(command, &begin), "Cannot begin the readback command buffer");

    const auto& canvas = swapchain.GetCanvas();
    const VkImageLayout canvas_layout = swapchain.GetCanvasLayout();
    VkAccessFlags source_access = VK_ACCESS_TRANSFER_READ_BIT;
    VkPipelineStageFlags source_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;

    if (canvas_layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
    {
        source_access = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        source_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }
    TransitionImage(command, canvas.image, canvas_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, source_access, source_stage,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    swapchain.SetCanvasLayout(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageOffset = {region.x, region.y, 0};
    copy.imageExtent = {static_cast<uint32_t>(region.width), static_cast<uint32_t>(region.height), 1};
    vkCmdCopyImageToBuffer(command, canvas.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer.buffer, 1, &copy);
    Check(vkEndCommandBuffer(command), "Cannot end the readback command buffer");

    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    FenceOwner fence({device});
    Check(vkCreateFence(device, &fence_ci, nullptr, fence.Put()), "Cannot create the readback fence");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    const VkCommandBuffer command_buffer = command;
    submit.pCommandBuffers = &command_buffer;
    const VkFence readback_fence = fence;
    Check(vkQueueSubmit(queue, 1, &submit, readback_fence), "Cannot submit the readback command");
    Check(vkWaitForFences(device, 1, &readback_fence, VK_TRUE, UINT64_MAX), "Cannot wait for the readback fence");

    const auto* source = static_cast<const std::uint16_t*>(buffer.mapped);
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(region.width) * static_cast<std::size_t>(region.height) * 4);

    for (std::size_t index = 0; index < pixels.size(); index += 4)
    {
        const float alpha = float(source[index + 3]) / 65535.0f;
        float red = float(source[index + 0]) / 65535.0f;
        float green = float(source[index + 1]) / 65535.0f;
        float blue = float(source[index + 2]) / 65535.0f;

        if (alpha > 0.0f)
        {
            red /= alpha;
            green /= alpha;
            blue /= alpha;
        }
        pixels[index + 0] = LinearToSrgb(red);
        pixels[index + 1] = LinearToSrgb(green);
        pixels[index + 2] = LinearToSrgb(blue);
        pixels[index + 3] = static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    return pixels;
}

RenderStats VulkanContext::GetRenderStats() const
{
    const auto frame_stats = state_->frames.GetStats();
    const auto upload_stats = state_->shared->uploads.GetStats();
    RenderStats stats;
    stats.recorded_draws = frame_stats.recorded_draws;
    stats.texture_upload_bytes = upload_stats.uploaded_bytes;
    stats.upload_submissions = upload_stats.submissions;
    stats.upload_wait_ms = upload_stats.wait_ms;
    stats.presentation_copy_pixels = frame_stats.presentation_copy_pixels;
    return stats;
}

}
