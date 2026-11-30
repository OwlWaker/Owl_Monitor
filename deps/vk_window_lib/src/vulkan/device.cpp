#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_metal.h>

#include <vk_window_lib/graphics_device.hpp>

#include "vulkan/device.hpp"
#include "vulkan/image.hpp"
#include "vulkan/resources.hpp"
#include "vulkan/test_hooks.hpp"
#include "vulkan/validation.hpp"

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

void VulkanCommandBufferDeleter::operator()(VkCommandBuffer command_buffer) const noexcept
{
    if (command_buffer != VK_NULL_HANDLE) vkFreeCommandBuffers(device, pool, 1, &command_buffer);
}

void VulkanDescriptorSetDeleter::operator()(VkDescriptorSet set) const noexcept
{
    if (set != VK_NULL_HANDLE) (void)vkFreeDescriptorSets(device, pool, 1, &set);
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

bool CommandCleanup::HasFailed() const noexcept
{
    return end_result != VK_SUCCESS || reset_result != VK_SUCCESS;
}

std::string CommandCleanup::Describe(std::string_view owner) const
{
    std::string detail(owner);
    detail += " cancellation failed";
    if (end_result != VK_SUCCESS)
    {
        detail +=
            "; vkEndCommandBuffer: " + std::string(VkResultName(end_result)) + " (VkResult " + std::to_string(static_cast<int32_t>(end_result)) + ")";
    }
    if (reset_result != VK_SUCCESS)
    {
        detail += "; vkResetCommandBuffer: " + std::string(VkResultName(reset_result)) + " (VkResult " +
                  std::to_string(static_cast<int32_t>(reset_result)) + ")";
    }
    return detail;
}

void CommandCleanup::RequireUsable(std::string_view owner) const
{
    if (!HasFailed()) return;

    auto result = reset_result;

    if (end_result != VK_SUCCESS) result = end_result;

    if (end_result == VK_ERROR_DEVICE_LOST || reset_result == VK_ERROR_DEVICE_LOST) result = VK_ERROR_DEVICE_LOST;

    throw VulkanError(Describe(owner), static_cast<int32_t>(result));
}

[[noreturn]] void CommandCleanup::Rethrow(std::string_view owner) const
{
    const auto original = std::current_exception();

    if (!HasFailed()) std::rethrow_exception(original);

    // Store the cleanup results first, then build diagnostics on paths that may throw, so a formatting failure cannot hide the primary error.
    std::string detail;
    try
    {
        detail = Describe(owner);
    }
    catch (...)
    {
        std::rethrow_exception(original);
    }
    try
    {
        try
        {
            std::rethrow_exception(original);
        }
        catch (const VulkanError& error)
        {
            std::throw_with_nested(VulkanError(std::string(error.what()) + "; " + detail, error.GetResult()));
        }
        catch (const FontUsageError& error)
        {
            std::throw_with_nested(FontUsageError(std::string(error.what()) + "; " + detail));
        }
        catch (const UsageError& error)
        {
            std::throw_with_nested(UsageError(std::string(error.what()) + "; " + detail));
        }
        catch (const Error& error)
        {
            std::throw_with_nested(Error(std::string(error.what()) + "; " + detail));
        }
    }
    catch (const std::bad_alloc&)
    {
        std::rethrow_exception(original);
    }
}

static DescriptorPoolOwner MakeDescriptorPool(VkDevice device)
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
        auto destroy_messenger =
            reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));

        if (!create_messenger || !destroy_messenger) throw Error("Cannot load the debug messenger entry points");

        debug_messenger_.SetDeleter({instance_.Get(), destroy_messenger});

        VkDebugUtilsMessengerCreateInfoEXT messenger_ci{};
        messenger_ci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        messenger_ci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger_ci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                   VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messenger_ci.pfnUserCallback = DebugMessageCallback;
        Check(create_messenger(instance_, &messenger_ci, nullptr, debug_messenger_.Put()), "Cannot create the debug messenger");
    }
}

void DeviceResources::CreateDevice(VkPhysicalDevice physical, uint32_t queue_family)
{
    if (physical == VK_NULL_HANDLE) throw UsageError("Device creation requires a physical device");

    if (device_) throw UsageError("Device resource initialization cannot be repeated");

    uint32_t dev_ext_count = 0;
    Check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &dev_ext_count, nullptr), "Cannot enumerate device extensions");
    std::vector<VkExtensionProperties> dev_exts(dev_ext_count);
    if (dev_ext_count > 0)
    {
        Check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &dev_ext_count, dev_exts.data()), "Cannot enumerate device extensions");
    }

    std::vector<const char*> device_extensions;
    constexpr const char* kPresentationExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if (!HasVulkanExtension(dev_exts, kPresentationExtension)) throw Error("The Vulkan device does not support the requested presentation mode");

    device_extensions.push_back(kPresentationExtension);

    if (HasVulkanExtension(dev_exts, "VK_KHR_portability_subset")) device_extensions.push_back("VK_KHR_portability_subset");

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{};
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = queue_family;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;

    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo device_ci{};
    device_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_ci.queueCreateInfoCount = 1;
    device_ci.pQueueCreateInfos = &queue_info;
    device_ci.enabledExtensionCount = (uint32_t)device_extensions.size();
    device_ci.ppEnabledExtensionNames = device_extensions.data();
    device_ci.pEnabledFeatures = &features;

    DeviceOwner candidate;
    Check(vkCreateDevice(physical, &device_ci, nullptr, candidate.Put()), "Cannot create the Vulkan device");

    QueueSlot slot{.family = queue_family};
    vkGetDeviceQueue(candidate, queue_family, 0, &slot.queue);
    queue_slots_.push_back(slot);
    physical_ = physical;
    queue_family_ = queue_family;
    queue_ = slot.queue;
    device_ = std::move(candidate);
    BindDevice(device_);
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

VkPresentModeKHR ChoosePresentMode(VkPhysicalDevice physical, uint32_t queue_family, VkSurfaceKHR surface, bool vsync)
{
    if (physical == VK_NULL_HANDLE || surface == VK_NULL_HANDLE)
    {
        throw Error("Cannot validate a surface without a device and a surface");
    }

    VkBool32 present = VK_FALSE;
    Check(vkGetPhysicalDeviceSurfaceSupportKHR(physical, queue_family, surface, &present), "Cannot query the queue present support");

    if (present != VK_TRUE) throw Error("The chosen queue family cannot present to the surface");

    uint32_t format_count = 0;
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &format_count, nullptr), "Cannot query the surface formats");

    if (format_count == 0) throw Error("The surface reports no supported format");

    std::vector<VkSurfaceFormatKHR> formats(format_count);
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &format_count, formats.data()), "Cannot get the surface formats");
    formats.resize(format_count);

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
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &mode_count, nullptr), "Cannot query the surface present modes");

    if (mode_count == 0) throw Error("The surface reports no present mode");

    std::vector<VkPresentModeKHR> modes(mode_count);
    Check(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &mode_count, modes.data()), "Cannot get the surface present modes");
    modes.resize(mode_count);

    if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_FIFO_KHR) == modes.end()) throw Error("The surface does not support FIFO present mode");

    VkFormatProperties presentation_properties{};
    vkGetPhysicalDeviceFormatProperties(physical, kPresentationFormat, &presentation_properties);

    if (!(presentation_properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT))
    {
        throw Error("The presentation format cannot receive the encoded canvas");
    }

    if (!vsync && std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) return VK_PRESENT_MODE_IMMEDIATE_KHR;

    return VK_PRESENT_MODE_FIFO_KHR;
}

PresentationDevice SelectPresentationDevice(VkInstance instance, VkSurfaceKHR surface, bool vsync)
{
    if (instance == VK_NULL_HANDLE) throw UsageError("Device selection requires an instance");

    if (surface == VK_NULL_HANDLE) throw UsageError("Device selection requires a window surface");

    uint32_t device_count = 0;
    Check(vkEnumeratePhysicalDevices(instance, &device_count, nullptr), "Cannot enumerate physical devices");

    if (device_count == 0) throw Error("No Vulkan physical device available");

    std::vector<VkPhysicalDevice> devices(device_count);
    Check(vkEnumeratePhysicalDevices(instance, &device_count, devices.data()), "Cannot enumerate physical devices");
    devices.resize(device_count);

    for (VkPhysicalDevice physical : devices)
    {
        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &family_count, nullptr);

        if (family_count == 0) continue;

        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &family_count, families.data());

        for (uint32_t family = 0; family < family_count; ++family)
        {
            if ((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;

            try
            {
                return {physical, family, ChoosePresentMode(physical, family, surface, vsync)};
            }
            catch (const Error&)
            {
                continue;
            }
        }
    }

    throw Error("No Vulkan device with a graphics queue that can present to the surface");
}

GraphicsDeviceStatus VulkanSharedResources::GetStatus() const noexcept
{
    if (device_resources->GetDevice() == VK_NULL_HANDLE) return GraphicsDeviceStatus::Unavailable;

    if (device_resources->IsLost()) return GraphicsDeviceStatus::Lost;

    if (device_resources->IsUnusable() || !pipelines.IsReady() || !upload_pool || uploads.IsInvalid())
    {
        return GraphicsDeviceStatus::Unavailable;
    }
    return GraphicsDeviceStatus::Ready;
}

GraphicsDeviceStatus GraphicsDevice::GetStatus() const noexcept
{
    if (!shared_) return GraphicsDeviceStatus::Unavailable;

    return shared_->GetStatus();
}

std::uint64_t GraphicsDevice::GetGeneration() const noexcept
{
    if (!shared_) return 0;

    return shared_->generation;
}

void DebugMarkDeviceLost(const GraphicsDevice& device)
{
    if (device.shared_) device.shared_->device_resources->MarkLost();
}
}
