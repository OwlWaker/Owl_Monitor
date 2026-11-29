#pragma once

#include <cstdint>
#include <exception>
#include <memory>
#include <span>
#include <vector>

#include "vulkan_common.hpp"

namespace vk_window_lib
{
struct SwapchainResources;

/** @brief Queue borrowed from the shared device with its queue family; a negative slot means the shared queue fallback. */
struct QueueLease
{
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
    int slot = -1;

    explicit operator bool() const noexcept
    {
        return queue != VK_NULL_HANDLE;
    }
};

/** @brief A borrowed snapshot of Vulkan handles. Use RetainDescriptorPool when the pool lifetime must be retained. */
struct DeviceHandles
{
    /** @brief Vulkan instance used for surface presentation and physical device enumeration. */
    VkInstance instance = VK_NULL_HANDLE;
    /** @brief Queue shared by graphics, upload, and window presentation. */
    VkQueue queue = VK_NULL_HANDLE;
    /** @brief Index of the queue family that supports both graphics and presentation. */
    uint32_t queue_family = 0;
    /** @brief Layout used by the atlas and shared texture sampling descriptor sets. */
    VkDescriptorSetLayout font_set_layout = VK_NULL_HANDLE;
    /** @brief Linear sampler used for glyph coverage and textures. */
    VkSampler atlas_sampler = VK_NULL_HANDLE;
    /** @brief Nearest-neighbor sampler used for textures that require a pixelated look. */
    VkSampler nearest_sampler = VK_NULL_HANDLE;
    /** @brief Pool currently allocating sampling descriptors. */
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
};

/** @brief Owns the Vulkan instance, device, and atlas sampling resources. */
struct DeviceResources
{

    /** @brief Owns the Vulkan instance, device, and atlas sampling resources. */
    DeviceResources() = default;
    DeviceResources(const DeviceResources&) = delete;
    DeviceResources& operator=(const DeviceResources&) = delete;
    /** @brief Releases the optional validation layer debug messenger. */
    ~DeviceResources();

    /** @brief Creates a Vulkan instance that supports Metal surfaces and requests the available portability extensions. */
    void CreateInstance();
    /** @brief Picks a physical device with compatible graphics and present queues that passes surface validation. */
    void PickPhysicalDevice(SwapchainResources& swapchain);
    /** @brief Creates the logical device and acquires the selected queue. */
    void CreateDevice();
    /** @brief Creates the atlas descriptor layout, samplers, and initial resource pool. */
    void CreateFontDescriptors();
    /** @brief Permanently marks the device as unusable. */
    void MarkUnusable() noexcept;
    /** @brief Marks the device as lost; device loss is unrecoverable. */
    void MarkLost() noexcept;
    /** @brief Records a device loss status returned by Vulkan. */
    void ObserveResult(VkResult result) noexcept;
    /** @brief Checks whether a captured exception carries a Vulkan result that invalidated the device. */
    void ObserveException(const std::exception_ptr& error) noexcept;
    /** @brief Switches to a new pool. Existing atlases keep retaining the pool that actually allocated their descriptors. */
    void GrowDescriptorPool();

    /** @brief Queries whether the device has permanently failed. */
    bool IsUnusable() const noexcept;
    /** @brief Queries whether the device has reported VK_ERROR_DEVICE_LOST. */
    bool IsLost() const noexcept;

    /** @brief Borrows the current Vulkan handle values without extending their resource lifetime. */
    DeviceHandles GetHandles() const noexcept;

    /** @brief Borrows the logical device handle. */
    VkDevice GetDevice() const noexcept;

    /** @brief Borrows the selected physical device handle. */
    VkPhysicalDevice GetPhysicalDevice() const noexcept;
    /** @brief Borrows all queue family indices usable for graphics and presentation. */
    std::span<const uint32_t> GetQueueFamilies() const noexcept;

    /** @brief Shares ownership of the current descriptor pool. */
    std::shared_ptr<DescriptorPoolOwner> RetainDescriptorPool() const noexcept;
    /** @brief Borrows a dedicated queue for the given surface, falling back to the shared queue when no family is free. */
    QueueLease AcquireQueue(VkSurfaceKHR surface);
    /** @brief Returns a dedicated queue obtained from AcquireQueue; fallback leases do nothing. */
    void ReleaseQueue(const QueueLease& lease) noexcept;

  private:
    /** @brief Binds the parent handle used by the deleters of members that depend on the logical device. */
    void BindDevice(VkDevice parent);

    struct QueueSlot
    {
        uint32_t family = 0;
        VkQueue queue = VK_NULL_HANDLE;
        bool leased = false;
    };

    InstanceOwner instance_;
    DeviceOwner device_;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queue_family_ = 0;
    std::vector<uint32_t> queue_families_;
    std::vector<QueueSlot> queue_slots_;
    DescriptorSetLayoutOwner font_set_layout_;
    SamplerOwner atlas_sampler_;
    SamplerOwner nearest_sampler_;
    /** @brief Owns only the current pool. Allocated atlases independently retain the pools they use. */
    std::shared_ptr<DescriptorPoolOwner> descriptor_pool_;
    VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
    PFN_vkDestroyDebugUtilsMessengerEXT destroy_debug_messenger_ = nullptr;
    bool unusable_ = false;
    bool lost_ = false;
};
}
