#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
/** @brief Backend exception carrying the raw Vulkan result. */
class VulkanError : public Error
{
  public:
    /** @brief Backend exception carrying the raw Vulkan result. */
    VulkanError(const std::string& message, int32_t result) : Error(message), result_(result) {}

    /** @brief Returns the raw VkResult value that caused the exception. */
    int32_t GetResult() const noexcept
    {
        return result_;
    }

  private:
    int32_t result_;
};
/** @brief Deduplicates in-flight resources by pointer identity. Small sets live inline; larger ones promote to a hash table. */
template <class T, std::size_t Inline = 8> class SmallPointerSet
{
  public:
    bool contains(T* value) const
    {
        if (promoted_) return large_.contains(value);

        return std::find(small_.begin(), small_.begin() + count_, value) != small_.begin() + count_;
    }
    /** @brief Inserts a pointer into the non-owning set. @return The pointer and whether it was new; it can undo one insertion. */
    std::pair<T*, bool> insert(T* value)
    {
        if (promoted_) return {value, large_.insert(value).second};

        if (contains(value)) return {value, false};

        if (count_ < Inline)
        {
            small_[count_++] = value;
            return {value, true};
        }
        std::unordered_set<T*> candidate(small_.begin(), small_.begin() + count_);
        candidate.insert(value);
        large_.swap(candidate);
        promoted_ = true;
        return {value, true};
    }
    void erase(T* value)
    {
        if (promoted_)
        {
            large_.erase(value);
            return;
        }
        const auto it = std::find(small_.begin(), small_.begin() + count_, value);

        if (it != small_.begin() + count_) *it = small_[--count_];
    }
    void clear() noexcept
    {
        const bool stay_large = promoted_ && large_.size() > Inline;
        large_.clear();
        promoted_ = stay_large;
        count_ = 0;
    }

  private:
    bool promoted_ = false;
    std::size_t count_ = 0;
    std::array<T*, Inline> small_{};
    std::unordered_set<T*> large_;
};

template <typename Handle, typename Parent, auto Destroy> struct VulkanHandleDeleter
{
    Parent parent{};

    void operator()(Handle handle) const noexcept
    {
        if (handle != VK_NULL_HANDLE) (void)Destroy(parent, handle, nullptr);
    }
};

template <typename Handle, auto Destroy> struct VulkanSelfHandleDeleter
{
    void operator()(Handle handle) const noexcept
    {
        if (handle != VK_NULL_HANDLE) (void)Destroy(handle, nullptr);
    }
};

/** @brief Owns a Vulkan handle exclusively. The device or pool borrowed by the deleter must be created earlier and released later. */
template <typename Handle, typename Deleter> class VulkanHandleOwner
{
  public:
    VulkanHandleOwner() = default;
    explicit VulkanHandleOwner(Deleter deleter) : deleter_(deleter) {}
    VulkanHandleOwner(const VulkanHandleOwner&) = delete;
    VulkanHandleOwner& operator=(const VulkanHandleOwner&) = delete;

    VulkanHandleOwner(VulkanHandleOwner&& other) noexcept : handle_(std::exchange(other.handle_, VK_NULL_HANDLE)), deleter_(other.deleter_) {}

    VulkanHandleOwner& operator=(VulkanHandleOwner&& other) noexcept
    {
        if (this != std::addressof(other))
        {
            Reset();
            handle_ = std::exchange(other.handle_, VK_NULL_HANDLE);
            deleter_ = other.deleter_;
        }
        return *this;
    }

    ~VulkanHandleOwner()
    {
        Reset();
    }

    Handle Get() const noexcept
    {
        return handle_;
    }

    operator Handle() const noexcept
    {
        return handle_;
    }

    explicit operator bool() const noexcept
    {
        return handle_ != VK_NULL_HANDLE;
    }

    /** @brief Destroys the current handle, then returns an output address for a Vulkan creation function.
     * @note To keep existing resources when creation fails, receive the new handle in a temporary owner first. */
    Handle* Put() noexcept
    {
        Reset();
        return &handle_;
    }

    void Reset(Handle handle = VK_NULL_HANDLE) noexcept
    {
        if (handle_ != handle)
        {
            deleter_(handle_);
            handle_ = handle;
        }
    }

    void SetDeleter(Deleter deleter) noexcept
    {
        deleter_ = deleter;
    }

  private:
    Handle handle_ = VK_NULL_HANDLE;
    Deleter deleter_{};
};

/** @brief Returns the atlas descriptor to the pool that actually allocated it. */
struct VulkanDescriptorSetDeleter
{
    VkDevice device = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;

    void operator()(VkDescriptorSet set) const noexcept;
};

/** @brief Returns the command buffer to its command pool. */
struct VulkanCommandBufferDeleter
{
    VkDevice device = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;

    void operator()(VkCommandBuffer command_buffer) const noexcept;
};

using InstanceOwner = VulkanHandleOwner<VkInstance, VulkanSelfHandleDeleter<VkInstance, vkDestroyInstance>>;
using DeviceOwner = VulkanHandleOwner<VkDevice, VulkanSelfHandleDeleter<VkDevice, vkDestroyDevice>>;
using SurfaceOwner = VulkanHandleOwner<VkSurfaceKHR, VulkanHandleDeleter<VkSurfaceKHR, VkInstance, vkDestroySurfaceKHR>>;
using RenderPassOwner = VulkanHandleOwner<VkRenderPass, VulkanHandleDeleter<VkRenderPass, VkDevice, vkDestroyRenderPass>>;
using PipelineLayoutOwner = VulkanHandleOwner<VkPipelineLayout, VulkanHandleDeleter<VkPipelineLayout, VkDevice, vkDestroyPipelineLayout>>;
using PipelineOwner = VulkanHandleOwner<VkPipeline, VulkanHandleDeleter<VkPipeline, VkDevice, vkDestroyPipeline>>;
using DescriptorSetLayoutOwner =
    VulkanHandleOwner<VkDescriptorSetLayout, VulkanHandleDeleter<VkDescriptorSetLayout, VkDevice, vkDestroyDescriptorSetLayout>>;
using DescriptorPoolOwner = VulkanHandleOwner<VkDescriptorPool, VulkanHandleDeleter<VkDescriptorPool, VkDevice, vkDestroyDescriptorPool>>;
using SamplerOwner = VulkanHandleOwner<VkSampler, VulkanHandleDeleter<VkSampler, VkDevice, vkDestroySampler>>;
using CommandPoolOwner = VulkanHandleOwner<VkCommandPool, VulkanHandleDeleter<VkCommandPool, VkDevice, vkDestroyCommandPool>>;
using FenceOwner = VulkanHandleOwner<VkFence, VulkanHandleDeleter<VkFence, VkDevice, vkDestroyFence>>;
using SemaphoreOwner = VulkanHandleOwner<VkSemaphore, VulkanHandleDeleter<VkSemaphore, VkDevice, vkDestroySemaphore>>;
using BufferOwner = VulkanHandleOwner<VkBuffer, VulkanHandleDeleter<VkBuffer, VkDevice, vkDestroyBuffer>>;
using MemoryOwner = VulkanHandleOwner<VkDeviceMemory, VulkanHandleDeleter<VkDeviceMemory, VkDevice, vkFreeMemory>>;
using SwapchainOwner = VulkanHandleOwner<VkSwapchainKHR, VulkanHandleDeleter<VkSwapchainKHR, VkDevice, vkDestroySwapchainKHR>>;
using ImageViewOwner = VulkanHandleOwner<VkImageView, VulkanHandleDeleter<VkImageView, VkDevice, vkDestroyImageView>>;
using FramebufferOwner = VulkanHandleOwner<VkFramebuffer, VulkanHandleDeleter<VkFramebuffer, VkDevice, vkDestroyFramebuffer>>;
using ImageOwner = VulkanHandleOwner<VkImage, VulkanHandleDeleter<VkImage, VkDevice, vkDestroyImage>>;
using DescriptorSetOwner = VulkanHandleOwner<VkDescriptorSet, VulkanDescriptorSetDeleter>;
using CommandBufferOwner = VulkanHandleOwner<VkCommandBuffer, VulkanCommandBufferDeleter>;

struct alignas(8) Vec2
{
    float x = 0.0f;
    float y = 0.0f;
};

struct alignas(16) Vec4
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

/** @brief Matches the primitive mode values used by the fragment shader. */
enum class ShapeMode : int32_t
{
    Rect = 0,
    Shadow = 1,
    Line = 2,
};

/** @brief Carries local coordinates for distance evaluation plus target coordinates for rasterization. */
struct ShapeVertex
{
    float local_x = 0.0f;
    float local_y = 0.0f;
    float screen_x = 0.0f;
    float screen_y = 0.0f;
};

/** @brief Push constant block laid out to match the shape fragment shader. */
struct ShapeUniform
{
    Vec2 resolution;
    Vec2 rect_pos;
    Vec2 rect_size;
    /** @brief Explicitly zeroed alignment padding so geometry batches can be compared byte by byte. */
    Vec2 padding{};
    Vec4 radius;
    Vec4 color;
    Vec4 border_color;
    float border_width = 0.0f;
    float shadow_spread = 0.0f;
    Vec2 line_p0;
    Vec2 line_p1;
    float thickness = 0.0f;
    ShapeMode mode = ShapeMode::Rect;
};

/** @brief Push constant block laid out to match the coverage vertex and fragment shaders. */
struct CoverageUniform
{
    Vec2 resolution;
    /** @brief Keeps the color at byte 48 of the push constant block. */
    std::array<Vec2, 5> padding{};
    Vec4 color;
};

/** @brief Push constant block laid out to match the text vertex and fragment shaders. */
struct TextUniform
{
    Vec2 resolution;
    /** @brief When non-zero, the texture fragment shader uses the nearest-neighbor sampler. */
    float use_nearest = 0.0f;
    float padding = 0.0f;
    Vec4 text_color;
};

static_assert(sizeof(ShapeVertex) == 4 * sizeof(float));
static_assert(sizeof(CoverageUniform) == 64, "CoverageUniform must match the coverage.* push_constant blocks");
static_assert(offsetof(CoverageUniform, color) == 48, "CoverageUniform::color offset");
static_assert(offsetof(TextUniform, text_color) == 16, "TextUniform::text_color offset");
static_assert(sizeof(ShapeUniform) == 112, "ShapeUniform must match shape.frag push_constant block");
static_assert(offsetof(ShapeUniform, mode) == 108, "ShapeUniform::mode offset");
static_assert(sizeof(TextUniform) == 32, "TextUniform must match the text.* push_constant block");

/** @brief Converts a framebuffer pixel region to Vulkan's offset and extent. */
inline VkRect2D ToVulkanRect(PixelRegion region)
{
    return {{region.x, region.y}, {static_cast<uint32_t>(region.width), static_cast<uint32_t>(region.height)}};
}

/** @brief Maps common Vulkan results to the constant names used in diagnostics. */
const char* VkResultName(VkResult result) noexcept;

/** @brief Validates that a Vulkan call succeeded. @exception VulkanError The return value is not VK_SUCCESS. */
void Check(VkResult result, std::string_view operation);

/** @brief Retains the Vulkan results of the end and reset operations performed when a command is aborted. */
struct CommandCleanup
{
    /** @brief Refuses further use when an earlier command cleanup error was left behind. */
    void RequireUsable(std::string_view owner) const;
    /** @brief Rethrows the primary exception inside a handler, appending the stored cleanup diagnostics. */
    [[noreturn]] void Rethrow(std::string_view owner) const;

    /** @brief Checks whether ending or resetting the command failed during cleanup. */
    bool HasFailed() const noexcept;

    /** @brief Builds diagnostic text containing each cleanup result. */
    std::string Describe(std::string_view owner) const;
    VkResult end_result = VK_SUCCESS;
    VkResult reset_result = VK_SUCCESS;
};

/** @brief Sentinel returned when no memory type matches. */
constexpr uint32_t kNoMemoryType = UINT32_MAX;

/** @brief Owns a buffer, the device memory bound to it, and an optional CPU mapping. */
struct BufferAllocation
{
    /** @brief Owns a buffer, the device memory bound to it, and an optional CPU mapping. */
    BufferAllocation() = default;
    /** @brief Owns a buffer, the device memory bound to it, and an optional CPU mapping. */
    BufferAllocation(VkDevice device, VkDeviceSize capacity);
    BufferAllocation(const BufferAllocation&) = delete;
    BufferAllocation& operator=(const BufferAllocation&) = delete;
    /** @brief Owns a buffer, the device memory bound to it, and an optional CPU mapping. */
    BufferAllocation(BufferAllocation&& other) noexcept;
    BufferAllocation& operator=(BufferAllocation&& other) noexcept;
    ~BufferAllocation();

    /** @brief Releases the existing CPU mapping. */
    void ReleaseMapping() noexcept;
    /** @brief Device memory bound to the buffer; destroyed after buffer. */
    MemoryOwner memory;
    /** @brief Buffer bound to memory; destroyed before the device memory. */
    BufferOwner buffer;
    /** @brief Mapped address of host-visible memory; the destructor unmaps it first. */
    void* mapped = nullptr;
    VkDevice device = VK_NULL_HANDLE;
    VkDeviceSize capacity = 0;
};

/** @brief Finds a memory type that matches both the type bit mask and the required properties. */
uint32_t FindMemoryType(VkPhysicalDevice physical, uint32_t type_bits, VkMemoryPropertyFlags props);

/** @brief Creates a buffer with device memory that meets the requirements, mapping it when host visible. */
BufferAllocation CreateBuffer(VkPhysicalDevice physical, VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props);
}
