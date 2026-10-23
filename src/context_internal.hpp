// context_internal.hpp - context 拆分后各实现单元共用的内部助手：颜色格式、push constant 结构、Vulkan 调用
// 检查、句柄/缓冲/纹理上传的公共步骤；交换链的建立与校验在 context_swapchain.cpp，这里只放声明。
// 只供实现单元与 tests/ 使用，不随安装外传
#pragma once

#include "context.hpp"
#include "platform_glue.hpp"

#include <vulkan/vulkan_metal.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace vu
{
namespace detail
{

// 交换链与渲染通道共用的颜色格式：sRGB 附件，与 Metal 侧的 BGRA8Unorm_sRGB 同一布局，在 macOS 上被 MoltenVK 广泛支持
// sRGB 附件让硬件在采样与写入时做线性编解码，混合于是发生在线性空间，所以五个片元着色器都先做 sRGB 到线性转换、
// 输出的都是线性预乘色（见 visual_ui_shaders.h 的 SrgbToLinear）
constexpr VkFormat kColorFormat = VK_FORMAT_B8G8R8A8_SRGB;

// 完整的 push constant 结构：一段 resolution 头，后接各形状自己的载荷；字段顺序与偏移必须与
// src/visual_ui_shaders.h 里对应着色器的 push_constant 块逐字节一致，下面的 static_assert 把它钉死

// 矩形，偏移 0/8/16/32/48/64/80，共 96 字节
struct PushRect
{
    Vec2 resolution;
    Vec2 rect_pos;
    Vec2 rect_size;
    Vec4 radius;
    Vec4 color;
    Vec4 border_color;
    float border_width;
};

// 阴影，字段止于 64/68
struct PushShadow
{
    Vec2 resolution;
    Vec2 rect_pos;
    Vec2 rect_size;
    Vec4 radius;
    Vec4 shadow_color;
    float shadow_spread;
};

// 文字，text_color 落在偏移 16，结构共 32 字节，与 std430 下 vec2 + vec4 的排布（块大小向上取到 16 的倍数）一致
struct PushText
{
    Vec2 resolution;
    Vec4 text_color;
};

// 图像：与文字同一套排布，tint 同样落在偏移 16
struct PushImage
{
    Vec2 resolution;
    Vec4 tint;
};

// 线段：两个端点与粗细，字段止于 32/48/52，块大小向上取到 64
struct PushLine
{
    Vec2 resolution;
    Vec2 p0;
    Vec2 p1;
    Vec4 color;
    float thickness;
};

static_assert(sizeof(PushRect) == 96, "PushRect must match the ui_rect.frag push_constant block");
static_assert(offsetof(PushRect, radius) == 32, "PushRect::radius offset");
static_assert(offsetof(PushRect, border_width) == 80, "PushRect::border_width offset");
static_assert(offsetof(PushShadow, shadow_spread) == 64, "PushShadow::shadow_spread offset");
static_assert(offsetof(PushText, text_color) == 16, "PushText::text_color offset");
static_assert(sizeof(PushText) == 32, "PushText must match the ui_font.* push_constant block");
static_assert(offsetof(PushImage, tint) == 16, "PushImage::tint offset");
static_assert(sizeof(PushImage) == 32, "PushImage must match the ui_image.frag push_constant block");
static_assert(sizeof(PushLine) == 64, "PushLine must match the ui_line.frag push_constant block");
static_assert(offsetof(PushLine, color) == 32, "PushLine::color offset");
static_assert(offsetof(PushLine, thickness) == 48, "PushLine::thickness offset");

// 管线布局用的 push constant 范围：形状管线取最大的那个，字体管线量自己那块
constexpr uint32_t kShapePushRange = sizeof(PushRect);
constexpr uint32_t kFontPushRange = sizeof(PushText);
constexpr uint32_t kImagePushRange = sizeof(PushImage);

// FindMemoryType 无匹配时的返回值；真正的内存类型索引永远到不了它，调用方据此区分失败
constexpr uint32_t kNoMemoryType = UINT32_MAX;

// Vulkan 调用失败就抛，并把结果码写进消息；VK_SUBOPTIMAL_KHR 这类成功码由调用方单独判断
inline void Check(VkResult result, const char* what)
{
    if (result == VK_SUCCESS)
        return;
    char message[256];
    snprintf(message, sizeof(message), "%s (VkResult %d)", what, (int)result);
    throw Error(message);
}

// 初始描述符池的容量；池满时按同样的容量再建一个，而不是让创建纹理失败
constexpr uint32_t kAtlasSetsPerPool = 256;

inline VulkanContextState::DescriptorPoolOwner MakeDescriptorPool(VkDevice device)
{
    VulkanContextState::DescriptorPoolOwner pool(
        VulkanHandleDeleter<VkDescriptorPool, VkDevice, vkDestroyDescriptorPool>{device});
    VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kAtlasSetsPerPool};
    VkDescriptorPoolCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    ci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    ci.maxSets = kAtlasSetsPerPool;
    ci.poolSizeCount = 1;
    ci.pPoolSizes = &pool_size;
    if (vkCreateDescriptorPool(device, &ci, nullptr, pool.Put()) != VK_SUCCESS)
        throw Error("Cannot create the descriptor pool");
    return pool;
}

inline void GrowDescriptorPool(VulkanContextState& s)
{
    s.retired_descriptor_pools.push_back(std::move(s.descriptor_pool));
    s.descriptor_pool = MakeDescriptorPool(s.device);
}

// 找一个同时满足类型位与属性标志的内存块；无匹配时返回 kNoMemoryType，而不是把类型 0 当作答案塞回去
inline uint32_t FindMemoryType(VkPhysicalDevice physical, uint32_t type_bits,
                               VkMemoryPropertyFlags props)
{
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(physical, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
    {
        if ((type_bits & (1u << i)) != 0 && (mp.memoryTypes[i].propertyFlags & props) == props)
            return i;
    }
    return kNoMemoryType;
}

// 创建一个缓冲并绑定其内存，可选地把整块映射给 CPU 侧；失败抛 vu::Error，局部 BufferAllocation 会自动释放已获取的资源
inline VulkanContextState::BufferAllocation CreateBuffer(VkPhysicalDevice physical, VkDevice device,
                                                 VkDeviceSize size, VkBufferUsageFlags usage,
                                                 VkMemoryPropertyFlags props)
{
    VulkanContextState::BufferAllocation allocation(device, size);
    VkBufferCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ci.size = size;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &ci, nullptr, allocation.buffer.Put()) != VK_SUCCESS)
        throw Error("Cannot create the buffer");

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, allocation.buffer, &req);

    const uint32_t memory_type = FindMemoryType(physical, req.memoryTypeBits, props);
    if (memory_type == kNoMemoryType)
    {
        char msg[160];
        snprintf(msg, sizeof(msg), "No memory type for the buffer (type bits 0x%x, flags 0x%x)",
                 req.memoryTypeBits, (unsigned)props);
        throw Error(msg);
    }

    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type;
    if (vkAllocateMemory(device, &ai, nullptr, allocation.memory.Put()) != VK_SUCCESS)
        throw Error("Cannot allocate the buffer memory");
    if (vkBindBufferMemory(device, allocation.buffer, allocation.memory, 0) != VK_SUCCESS)
        throw Error("Cannot bind the buffer memory");

    if ((props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0)
    {
        if (vkMapMemory(device, allocation.memory, 0, VK_WHOLE_SIZE, 0,
                        &allocation.mapped) != VK_SUCCESS)
            throw Error("Cannot map the buffer memory");
    }
    return allocation;
}

// 记录一次图像布局过渡，两端的访问掩码与阶段由调用方给出
inline void TransitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout from,
                            VkImageLayout to, VkAccessFlags src_access,
                            VkPipelineStageFlags src_stage, VkAccessFlags dst_access,
                            VkPipelineStageFlags dst_stage)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.srcAccessMask = src_access;
    barrier.dstAccessMask = dst_access;
    vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

// 给本帧换一块容量为 size 的顶点缓冲，旧的一块挂到本槽位的退役列表上，等它的 fence 再被等待过才销毁；
// 首次建立时没有旧的一块，分配失败抛 vu::Error
inline void ReplaceVertexBuffer(VulkanContextState& s, uint32_t frame, VkDeviceSize size)
{
    VulkanContextState::BufferAllocation allocation =
        CreateBuffer(s.physical, s.device, size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (s.vertex_buffers[frame].buffer != VK_NULL_HANDLE)
        s.retired_vertex_buffers[frame].push_back(std::move(s.vertex_buffers[frame]));
    s.vertex_buffers[frame] = std::move(allocation);
}

// 提交失败后重建这个槽位的同步对象：fence 换成已点亮的，image_available 换成未点亮的，
// 否则下一帧 BeginFrame 会永久等待，或拿一盏已点亮的信号量去 acquire
inline bool RebuildFrameSync(VulkanContextState& s, uint32_t frame)
{
    s.frame_fences[frame].Reset();
    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    const VkResult fence_recreate =
        vkCreateFence(s.device, &fence_ci, nullptr, s.frame_fences[frame].Put());

    s.image_available[frame].Reset();
    VkSemaphoreCreateInfo sem_ci{};
    sem_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    const VkResult sem_recreate =
        vkCreateSemaphore(s.device, &sem_ci, nullptr, s.image_available[frame].Put());

    return fence_recreate == VK_SUCCESS && sem_recreate == VK_SUCCESS;
}

// 上传 fence 提交失败后换一盏已点亮的，下一次等待才不会永久挂住
inline bool RebuildUploadFence(VulkanContextState& s)
{
    s.upload_fence.Reset();
    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    return vkCreateFence(s.device, &fence_ci, nullptr, s.upload_fence.Put()) == VK_SUCCESS;
}

// 交换链的建立、校验与拆解；定义在 context_swapchain.cpp，构造与每帧重建共用
void ValidateSurfaceFormat(VulkanContextState& s);
void DestroySwapchain(VulkanContextState& s);
void CreateSwapchain(VulkanContextState& s);

} // namespace detail
} // namespace vu
