// context.hpp - Vulkan 后端的声明：IBackend 接口、VulkanContextImpl、全部 Vulkan 状态 VulkanContextState、
// 字形图集纹理 AtlasTexture 与句柄的 RAII 包装；实现都在 context.cpp，由 visual_ui_internal.hpp 收拢，不随安装外传
#pragma once

// 公开声明与基础类型（Color/Rect/Error 等）都来自公开头
#include "visual_ui.hpp"

// Vulkan 头与 Objective-C 运行时：ObjcRef 手工 retain/release Cocoa 对象，句柄包装与状态结构直接用 Vulkan 类型
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <objc/NSObjCRuntime.h>
#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>
#include <vulkan/vulkan.h>

namespace vu
{

namespace detail
{

// 与着色器 push constant 逐字段对齐的向量：vec2 对齐到 8、vec4 对齐到 16，正是 std430 规则，结构与对应着色器 uniform 逐字节一致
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

// 二维向量的构造助手，省得把聚合初始化的大括号全写出来
inline Vec2 MakeVec2(float x, float y)
{
    return Vec2{x, y};
}

// 四维向量的构造助手
inline Vec4 MakeVec4(float x, float y, float z, float w)
{
    return Vec4{x, y, z, w};
}

// 颜色写进 push constant 的 vec4
inline Vec4 FromColor(Color c)
{
    return Vec4{c.r, c.g, c.b, c.a};
}

// 四个圆角半径写进 vec4，次序为 右下、右上、左下、左上，与着色器里 sdRoundedBox 的取法一致
inline Vec4 FromRadii(float rad_tl, float rad_tr, float rad_br, float rad_bl)
{
    return Vec4{rad_br, rad_tr, rad_bl, rad_tl};
}

// 圆角矩形与描边；开头的 resolution 由 context 在推送前补上，不在这里出现
struct UiRect
{
    Vec2 rect_pos;
    Vec2 rect_size;
    Vec4 radius;
    Vec4 color;
    Vec4 border_color;
    float border_width = 0.0f;
};

// 阴影
struct UiShadow
{
    Vec2 rect_pos;
    Vec2 rect_size;
    Vec4 radius;
    Vec4 shadow_color;
    float shadow_spread = 0.0f;
};

// 线段：两个端点与粗细，单位都是帧缓冲的物理像素
struct UiLine
{
    Vec2 p0;
    Vec2 p1;
    Vec4 color;
    float thickness = 0.0f;
};

// 文字：颜色
struct UiText
{
    Vec4 text_color;
};

// 图像：与纹理颜色相乘的 tint；顶点里已经带位置与 UV，所以这里只有颜色
struct UiImage
{
    Vec4 tint;
};

// context 状态的前置声明，只在文件下半部分的实现里定义
struct VulkanContextState;

// 绘制层与 Vulkan 后端之间的接口：Renderer 与 FontRenderer 只依赖它，不依赖 VulkanContextImpl；公开 API 里不出现这个接口
class IBackend
{
  public:
    virtual ~IBackend() = default;

    // 开始一帧：取一个在飞槽位、获取一张交换链图像并开启命令缓冲与渲染通道；返回 false 表示这帧画不了，调用方跳过
    virtual bool BeginFrame() = 0;
    // 结束一帧：关闭渲染通道、提交并呈现
    virtual void EndFrame() = 0;
    // 放弃本帧：关掉渲染通道但不提交，并让该槽位的同步对象在下一帧重建
    virtual void AbortFrame() = 0;
    // 记录整张图像的像素尺寸，着色器据此把像素坐标映射到裁剪空间，每次绘制都会推送
    virtual void SetResolution(float w, float h) = 0;
    // 裁剪矩形：之后每一笔绘制都会应用；BeginFrame 重置为整张图像
    virtual void SetScissor(const Rect& rect) = 0;
    // 五条绘制路径：顶点与 uniform 由调用方算好
    virtual void DrawShape(const float* verts6x2, const UiRect& u) = 0;
    virtual void DrawShadow(const float* verts6x2, const UiShadow& u) = 0;
    virtual void DrawLine(const float* verts6x2, const UiLine& u) = 0;
    // 记下这一帧采样了这张图集：改写它的像素之前，要先等这些提交的 fence
    virtual void DrawFont(const float* verts, int vertex_count, AtlasTexture* texture,
                          const UiText& u) = 0;
    // 图像：顶点是位置 xy 与纹理坐标 uv 交错的 6 个顶点
    virtual void DrawImage(const float* verts, int vertex_count, AtlasTexture* texture,
                           const UiImage& u) = 0;
    // 单通道字形图集：返回的纹理拥有自己的 Vulkan 对象，并在销毁时释放它们
    virtual std::unique_ptr<AtlasTexture> CreateTextureR8(int width, int height) = 0;
    // RGBA8 图像：上传来的是 sRGB 编码的像素，采样时由 ui_image.frag 转成线性
    virtual std::unique_ptr<AtlasTexture> CreateTextureRGBA8(int width, int height) = 0;
    // 上传一块区域：等价于 Begin + Queue + End，给单独上传的调用方与测试用
    virtual void UpdateTextureR8(AtlasTexture* texture, int x, int y, int w, int h,
                                 const void* data) = 0;
    virtual void UpdateTextureRGBA8(AtlasTexture* texture, int x, int y, int w, int h,
                                    const void* data) = 0;
    // 批量上传：Begin 之后连续 Queue 多块区域，End 时只提交一次、等一次；Abort 丢弃本批（布局恢复原样）
    virtual void BeginAtlasUploads() = 0;
    virtual void QueueTextureRegion(AtlasTexture* texture, int x, int y, int w, int h,
                                    const void* data) = 0;
    virtual void EndAtlasUploads() = 0;
    virtual void AbortAtlasUploads() noexcept = 0;
    // 是否正处在一批上传里；淘汰图集页前据此决定要不要先提交
    virtual bool AtlasUploadsActive() const = 0;
    // 这张图集是否被某个可能仍在执行的提交采样过；是则它既不能改写也不能被淘汰
    virtual bool TextureInFlight(const AtlasTexture* texture) const = 0;
    // 当前交换链图像的像素尺寸
    virtual int GetPixelWidth() const = 0;
    virtual int GetPixelHeight() const = 0;
};

// 具体的 Vulkan context 实现：一个实例、设备、交换链、渲染通道与五条管线，每帧一张命令缓冲
// 每个 Vulkan 句柄都藏在 VulkanContextState 后面，所以公开接口里从不出现 Vulkan 类型
class VulkanContextImpl : public IBackend
{
  public:
    // 构造即建出实例；给了原生窗口就先挂 CAMetalLayer、建出 VkSurface，再选设备与队列并建渲染通道与五条管线，
    // 最后建交换链；任何一步失败都抛 vu::Error，抛出前已获取的部分都已释放；内嵌 SPIR-V 直接交给设备，没有运行期编译
    explicit VulkanContextImpl(void* native_window = nullptr, bool transparent = false,
                               float content_scale = 0.0f);
    ~VulkanContextImpl();

    VulkanContextImpl(const VulkanContextImpl&) = delete;
    VulkanContextImpl& operator=(const VulkanContextImpl&) = delete;

    // 设备句柄
    void* GetDevice() const;

    // 从一块已建好的 CAMetalLayer 建出 VkSurface 并接管两者；离屏跑帧用它代替窗口。
    // framebuffer_only 为假时图层允许把交换链图像拷回 CPU，测试读回用
    void AttachLayer(void* cametal_layer, bool framebuffer_only = true);

    // 开始一帧：取一个在飞槽位、获取一张交换链图像并开启命令缓冲与渲染通道；返回 false 表示这帧画不了，调用方跳过
    bool BeginFrame();

    // 记录并应用每张交换链图像的像素尺寸
    void SetDrawableSize(int width, int height);
    // 结束一帧：关闭渲染通道、提交并呈现
    void EndFrame();
    // 放弃本帧：关掉渲染通道但不提交，并让该槽位的同步对象在下一帧重建
    void AbortFrame();

    // 整张图像的像素尺寸，着色器据此把像素坐标映射到裁剪空间，每次绘制都会推送
    void SetResolution(float w, float h);

    // 裁剪矩形：显示坐标是物理像素，越界部分按 drawable 夹住
    void SetScissor(const Rect& rect);

    // 五条绘制路径，顶点与 uniform 由调用方算好
    void DrawShape(const float* verts6x2, const UiRect& u);
    void DrawShadow(const float* verts6x2, const UiShadow& u);
    void DrawLine(const float* verts6x2, const UiLine& u);
    // 记下这一帧采样了这张图集：改写它的像素之前，要先等这些提交的 fence
    void DrawFont(const float* verts, int vertex_count, AtlasTexture* texture, const UiText& u);
    void DrawImage(const float* verts, int vertex_count, AtlasTexture* texture, const UiImage& u);

    // 单通道字形图集 / RGBA8 图像：返回的纹理拥有自己的 Vulkan 对象，并在销毁时释放它们
    std::unique_ptr<AtlasTexture> CreateTextureR8(int width, int height);
    std::unique_ptr<AtlasTexture> CreateTextureRGBA8(int width, int height);
    void UpdateTextureR8(AtlasTexture* texture, int x, int y, int w, int h, const void* data);
    void UpdateTextureRGBA8(AtlasTexture* texture, int x, int y, int w, int h,
                            const void* data);
    void BeginAtlasUploads();
    void QueueTextureRegion(AtlasTexture* texture, int x, int y, int w, int h, const void* data);
    void EndAtlasUploads();
    void AbortAtlasUploads() noexcept;
    bool AtlasUploadsActive() const;
    // 这张图集是否被某个可能仍在执行的提交采样过；是则它既不能改写也不能被淘汰
    bool TextureInFlight(const AtlasTexture* texture) const;

    // 当前交换链图像的像素尺寸
    int GetPixelWidth() const;
    int GetPixelHeight() const;

    // 结束一帧并把刚画完的交换链图像读回 CPU（BGRA8）；只给离屏测试用
    std::vector<unsigned char> EndFrameAndReadPixels();

  private:
    // 给原生窗口挂一个 CAMetalLayer 并据此建出 VkSurface；构造时给了窗口就调它
    void AttachToWindow(void* native_window, bool transparent, float content_scale);

    // 按依赖顺序调用的八个搭建步骤，每一步只搭起一小块状态；失败抛 vu::Error，由构造函数统一回滚已搭好的部分
    void CreateInstance();
    void PickPhysicalDevice();
    void CreateDevice();
    void CreateCommandPool();
    void CreateRenderPass();
    void CreateFontDescriptors();
    void CreatePipelines();
    void CreatePerFrameResources();

    // EndFrame 与测试读回共用的收尾：关渲染通道、可选地把图像拷回暂存缓冲、提交并呈现
    void SubmitFrame(std::vector<unsigned char>* readback);

    // 建一块指定格式的纹理、上传一块区域：两种公开纹理入口共用的实现
    std::unique_ptr<AtlasTexture> CreateTexture(int width, int height, VkFormat format,
                                                int bytes_per_pixel);
    void UpdateTexture(AtlasTexture* texture, int x, int y, int w, int h, const void* data);

    // 等采样过这张图集的已提交帧全部完成；本次调用之前记的提交才需要等
    void WaitForSamplingFrames(const AtlasTexture* texture);
    // 结束并提交当前这一批上传、等它完成；restart 为真时接着开始下一批的录制
    void SubmitUploadBatch(bool restart);

    // Vulkan 状态的每一部分，只在文件下半部分的实现里完整定义
    std::unique_ptr<VulkanContextState> state_;
};

// 下面这些类型只服务于 Vulkan 后端：ObjcRef 管理 Cocoa 对象引用，句柄包装与删除器做 RAII，
// VulkanContextState 收拢全部 Vulkan 状态，AtlasTexture 是单通道字形图集；tests/ 的离屏跑帧与管线自检也直接用到它们

// 持有一个 Objective-C 对象的引用并在析构时释放；本工程不是 ARC，持有的 Cocoa 对象都得手工 retain/release
class ObjcRef
{
  public:
    ObjcRef() = default;
    ~ObjcRef()
    {
        Reset();
    }

    ObjcRef(const ObjcRef&) = delete;
    ObjcRef& operator=(const ObjcRef&) = delete;

    // 取得对象自己的一个引用，先释放原先持有的
    void Set(id object)
    {
        if (object == object_)
            return;
        if (object != nil)
            ((id (*)(id, SEL))objc_msgSend)(object, sel_registerName("retain"));
        Reset();
        object_ = object;
    }

    // 放弃我们的引用
    void Reset()
    {
        if (object_ != nil)
        {
            ((void (*)(id, SEL))objc_msgSend)(object_, sel_registerName("release"));
            object_ = nil;
        }
    }

    // 接管一个已经拥有的引用（alloc/init 或 retain），接手它的释放
    void Adopt(id object)
    {
        Reset();
        object_ = object;
    }

    // 持有的对象，没有时为 nil
    id Get() const
    {
        return object_;
    }

  private:
    id object_ = nil;
};

template <typename Handle, typename Parent, auto Destroy>
struct VulkanHandleDeleter
{
    Parent parent{};

    void operator()(Handle handle) const noexcept
    {
        if (handle != VK_NULL_HANDLE)
            (void)Destroy(parent, handle, nullptr);
    }
};

template <typename Handle, auto Destroy>
struct VulkanSelfHandleDeleter
{
    void operator()(Handle handle) const noexcept
    {
        if (handle != VK_NULL_HANDLE)
            (void)Destroy(handle, nullptr);
    }
};

template <typename Handle, typename Deleter>
class VulkanHandleOwner
{
  public:
    VulkanHandleOwner() = default;
    explicit VulkanHandleOwner(Deleter deleter) : deleter_(deleter) {}
    VulkanHandleOwner(const VulkanHandleOwner&) = delete;
    VulkanHandleOwner& operator=(const VulkanHandleOwner&) = delete;

    VulkanHandleOwner(VulkanHandleOwner&& other) noexcept
        : handle_(std::exchange(other.handle_, VK_NULL_HANDLE)), deleter_(other.deleter_)
    {
    }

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

struct VulkanDescriptorSetDeleter
{
    VkDevice device = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;

    void operator()(VkDescriptorSet set) const noexcept
    {
        if (set != VK_NULL_HANDLE)
            (void)vkFreeDescriptorSets(device, pool, 1, &set);
    }
};

struct VulkanCommandBufferDeleter
{
    VkDevice device = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;

    void operator()(VkCommandBuffer command_buffer) const noexcept
    {
        if (command_buffer != VK_NULL_HANDLE)
            vkFreeCommandBuffers(device, pool, 1, &command_buffer);
    }
};

// 同时在飞的帧数：每帧各一份命令缓冲、fence、图像可用信号量与一块常驻顶点缓冲
constexpr int kFramesInFlight = 2;

// context 的全部 Vulkan 状态都在这里，头文件只做前置声明
struct VulkanContextState
{
    using InstanceOwner =
        VulkanHandleOwner<VkInstance, VulkanSelfHandleDeleter<VkInstance, vkDestroyInstance>>;
    using DeviceOwner =
        VulkanHandleOwner<VkDevice, VulkanSelfHandleDeleter<VkDevice, vkDestroyDevice>>;
    using SurfaceOwner =
        VulkanHandleOwner<VkSurfaceKHR, VulkanHandleDeleter<VkSurfaceKHR, VkInstance, vkDestroySurfaceKHR>>;
    using RenderPassOwner =
        VulkanHandleOwner<VkRenderPass, VulkanHandleDeleter<VkRenderPass, VkDevice, vkDestroyRenderPass>>;
    using PipelineLayoutOwner = VulkanHandleOwner<
        VkPipelineLayout, VulkanHandleDeleter<VkPipelineLayout, VkDevice, vkDestroyPipelineLayout>>;
    using PipelineOwner =
        VulkanHandleOwner<VkPipeline, VulkanHandleDeleter<VkPipeline, VkDevice, vkDestroyPipeline>>;
    using DescriptorSetLayoutOwner = VulkanHandleOwner<
        VkDescriptorSetLayout, VulkanHandleDeleter<VkDescriptorSetLayout, VkDevice, vkDestroyDescriptorSetLayout>>;
    using DescriptorPoolOwner =
        VulkanHandleOwner<VkDescriptorPool, VulkanHandleDeleter<VkDescriptorPool, VkDevice, vkDestroyDescriptorPool>>;
    using SamplerOwner =
        VulkanHandleOwner<VkSampler, VulkanHandleDeleter<VkSampler, VkDevice, vkDestroySampler>>;
    using CommandPoolOwner =
        VulkanHandleOwner<VkCommandPool, VulkanHandleDeleter<VkCommandPool, VkDevice, vkDestroyCommandPool>>;
    using FenceOwner =
        VulkanHandleOwner<VkFence, VulkanHandleDeleter<VkFence, VkDevice, vkDestroyFence>>;
    using SemaphoreOwner =
        VulkanHandleOwner<VkSemaphore, VulkanHandleDeleter<VkSemaphore, VkDevice, vkDestroySemaphore>>;
    using BufferOwner =
        VulkanHandleOwner<VkBuffer, VulkanHandleDeleter<VkBuffer, VkDevice, vkDestroyBuffer>>;
    using MemoryOwner =
        VulkanHandleOwner<VkDeviceMemory, VulkanHandleDeleter<VkDeviceMemory, VkDevice, vkFreeMemory>>;
    using SwapchainOwner = VulkanHandleOwner<
        VkSwapchainKHR, VulkanHandleDeleter<VkSwapchainKHR, VkDevice, vkDestroySwapchainKHR>>;
    using ImageViewOwner =
        VulkanHandleOwner<VkImageView, VulkanHandleDeleter<VkImageView, VkDevice, vkDestroyImageView>>;
    using FramebufferOwner =
        VulkanHandleOwner<VkFramebuffer, VulkanHandleDeleter<VkFramebuffer, VkDevice, vkDestroyFramebuffer>>;
    using DescriptorSetOwner = VulkanHandleOwner<VkDescriptorSet, VulkanDescriptorSetDeleter>;
    using CommandBufferOwner = VulkanHandleOwner<VkCommandBuffer, VulkanCommandBufferDeleter>;

    struct BufferAllocation
    {
        BufferAllocation() = default;
        BufferAllocation(VkDevice device, VkDeviceSize capacity)
            : memory({device}), buffer({device}), device(device), capacity(capacity)
        {
        }
        BufferAllocation(const BufferAllocation&) = delete;
        BufferAllocation& operator=(const BufferAllocation&) = delete;
        BufferAllocation(BufferAllocation&& other) noexcept
            : memory(std::move(other.memory)), buffer(std::move(other.buffer)),
              mapped(std::exchange(other.mapped, nullptr)), device(other.device),
              capacity(std::exchange(other.capacity, 0))
        {
        }
        BufferAllocation& operator=(BufferAllocation&& other) noexcept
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
        ~BufferAllocation()
        {
            ReleaseMapping();
        }

        void ReleaseMapping() noexcept
        {
            if (mapped)
            {
                vkUnmapMemory(device, memory);
                mapped = nullptr;
            }
        }

        MemoryOwner memory;
        BufferOwner buffer;
        void* mapped = nullptr;
        VkDevice device = VK_NULL_HANDLE;
        VkDeviceSize capacity = 0;
    };

    void BindDeviceOwners(VkDevice parent)
    {
        render_pass.SetDeleter({parent});
        shape_layout.SetDeleter({parent});
        font_layout.SetDeleter({parent});
        rect_pipeline.SetDeleter({parent});
        shadow_pipeline.SetDeleter({parent});
        line_pipeline.SetDeleter({parent});
        font_pipeline.SetDeleter({parent});
        image_pipeline.SetDeleter({parent});
        font_set_layout.SetDeleter({parent});
        descriptor_pool.SetDeleter({parent});
        for (DescriptorPoolOwner& pool : retired_descriptor_pools)
            pool.SetDeleter({parent});
        atlas_sampler.SetDeleter({parent});
        command_pool.SetDeleter({parent});
        upload_fence.SetDeleter({parent});
        staging_buffer.memory.SetDeleter({parent});
        staging_buffer.buffer.SetDeleter({parent});
        for (int i = 0; i < kFramesInFlight; ++i)
        {
            frame_fences[i].SetDeleter({parent});
            image_available[i].SetDeleter({parent});
            vertex_buffers[i].memory.SetDeleter({parent});
            vertex_buffers[i].buffer.SetDeleter({parent});
        }
    }

    void BindInstanceOwners(VkInstance parent)
    {
        surface.SetDeleter({parent});
    }

    ~VulkanContextState()
    {
        if (device.Get() != VK_NULL_HANDLE)
            vkDeviceWaitIdle(device);
    }

    InstanceOwner instance;
    DeviceOwner device;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queue_family = 0;

    ObjcRef layer;
    SurfaceOwner surface;

    RenderPassOwner render_pass;
    PipelineLayoutOwner shape_layout;
    PipelineLayoutOwner font_layout;
    PipelineOwner rect_pipeline;
    PipelineOwner shadow_pipeline;
    PipelineOwner line_pipeline;
    PipelineOwner font_pipeline;
    PipelineOwner image_pipeline;

    DescriptorSetLayoutOwner font_set_layout;
    // 当前描述符池；池满时换一个新的，旧池留在这里，免得已分配的集变悬垂
    DescriptorPoolOwner descriptor_pool;
    std::vector<DescriptorPoolOwner> retired_descriptor_pools;
    SamplerOwner atlas_sampler;

    CommandPoolOwner command_pool;

    // 每帧每个资源各一份副本：命令缓冲、fence、图像可用信号量与一块常驻顶点缓冲
    CommandBufferOwner command_buffers[kFramesInFlight];
    FenceOwner frame_fences[kFramesInFlight];
    SemaphoreOwner image_available[kFramesInFlight];
    BufferAllocation vertex_buffers[kFramesInFlight];

    // 已提交的帧数（EndFrame 成功提交后自增）；图集改写据此判断某个采样过它的提交是否还在飞
    uint64_t submit_count = 0;
    // 纹理上传自己的一块 fence：等它能确认这次拷贝做完，不必排空整个队列
    FenceOwner upload_fence;

    // 本帧被换下的顶点缓冲：本帧已记下的命令仍引用着它们，要等这个槽位的 fence 再次被等待过才销毁
    std::vector<BufferAllocation> retired_vertex_buffers[kFramesInFlight];
    VkDeviceSize vertex_cursor = 0;
    uint32_t current_frame = 0;

    // 纹理上传用的暂存缓冲，宿主机可见；一批上传在提交并等待完成之后才复用，所以一块就够
    BufferAllocation staging_buffer;

    // 纹理上传专用的命令缓冲：BeginAtlasUploads 开始录制，End 时一次提交
    CommandBufferOwner upload_command;
    bool upload_batch_active = false;
    // 命令缓冲当前是否处于录制状态；Abort 只在录制中才调用 vkEndCommandBuffer
    bool upload_recording = false;
    VkDeviceSize upload_cursor = 0;
    // 本批已切到 TRANSFER_DST 的图集与它原来的布局；Abort 时据此恢复，不必真的提交
    std::vector<std::pair<AtlasTexture*, VkImageLayout>> upload_touched;

    // 交换链
    SwapchainOwner swapchain;
    // surface 校验后选定的格式与呈现模式；没有 surface 时保持默认值供离屏路径使用
    VkFormat swapchain_format = VK_FORMAT_B8G8R8A8_SRGB;
    VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
    VkExtent2D swapchain_extent = {0, 0};
    std::vector<VkImage> swapchain_images;
    std::vector<ImageViewOwner> swapchain_views;
    std::vector<FramebufferOwner> framebuffers;
    // 每张交换链图像一个渲染完成信号量；一张图像在其 present 被等待过之前不得再次写入
    std::vector<SemaphoreOwner> render_finished;
    uint32_t image_index = 0;

    int drawable_w = 0;
    int drawable_h = 0;
    bool swapchain_dirty = false;

    bool frame_active = false;
    // 本槽位的 image_available 可能已点亮（AbortFrame 丢掉了等待方）；下一次 BeginFrame 先重建同步对象
    bool frame_sync_dirty[kFramesInFlight] = {};
    // 动态裁剪状态：每笔绘制前应用一次，BeginFrame 重置为整张图像
    VkRect2D scissor = {{0, 0}, {0, 0}};
    bool scissor_dirty = true;
    // 帧外绘制只在 Debug 下告警一次
    bool warned_outside_frame = false;
    int pixel_w = 0;
    int pixel_h = 0;
    float resolution_w = 0.0f;
    float resolution_h = 0.0f;

    // 所附着的原生窗口（NSWindow*），AttachToWindow 之前为 nil
    void* native_window = nullptr;

    // 透明窗口开关：为真时图层不设 opaque、交换链改用预乘合成
    bool transparent = false;
    // 图层的内容倍率；0 表示跟随窗口所在显示器的 backingScaleFactor
    float content_scale = 0.0f;
    // 测试读回开关：为真时图层允许拷回、交换链额外带 TRANSFER_SRC 用途
    bool readback_enabled = false;
};

// 一块单通道字形图集纹理及其背后的 Vulkan 对象：纹理拥有 image、memory、view 与描述符集，
// 销毁时先排空队列再逐个释放，因为已提交的帧可能还在采样它
class AtlasTexture
{
  public:
    AtlasTexture(VkDevice device, VkDescriptorPool pool, VkQueue queue)
        : memory(VulkanHandleDeleter<VkDeviceMemory, VkDevice, vkFreeMemory>{device}),
          image(VulkanHandleDeleter<VkImage, VkDevice, vkDestroyImage>{device}),
          view(VulkanContextState::ImageViewOwner(
              VulkanHandleDeleter<VkImageView, VkDevice, vkDestroyImageView>{device})),
          set(VulkanDescriptorSetDeleter{device, pool}), queue_(queue)
    {
    }
    ~AtlasTexture();

    AtlasTexture(const AtlasTexture&) = delete;
    AtlasTexture& operator=(const AtlasTexture&) = delete;

    VulkanContextState::MemoryOwner memory;
    VulkanHandleOwner<VkImage, VulkanHandleDeleter<VkImage, VkDevice, vkDestroyImage>> image;
    VulkanContextState::ImageViewOwner view;
    VulkanContextState::DescriptorSetOwner set;
    int width = 0;
    int height = 0;
    // 纹理格式与每像素字节数：字形图集是单通道、每像素 1 字节，图像是 RGBA8、每像素 4 字节
    VkFormat format = VK_FORMAT_R8_UNORM;
    int bytes_per_pixel = 1;
    // 它当前所处的图像布局，决定每次改写与采样之间过渡的起点
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    // 每个帧槽最近一次采样本图集的提交编号（0 表示从未被已提交的帧采样过）；改写像素前据此只等可能仍在采样的提交，不排空整个队列
    uint64_t touch_submit[kFramesInFlight] = {};

  private:
    VkQueue queue_ = VK_NULL_HANDLE;
};

} // namespace detail

} // namespace vu
