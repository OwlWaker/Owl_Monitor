// context.cpp - VulkanContext 的转发壳与 VulkanContextImpl 的构造/析构、窗口图层与 drawable 尺寸；
// 设备与管线见 context_device.cpp，交换链见 context_swapchain.cpp，每帧录制与提交见 context_frame.cpp，
// 纹理上传见 context_texture.cpp
#include "context_internal.hpp"

#include <memory>

namespace vu
{
using namespace detail;

namespace
{
// Metal 的 MTLPixelFormatBGRA8Unorm_sRGB，与交换链的 B8G8R8A8_SRGB 同一布局；图层必须先设成它，
// MoltenVK 才会把 sRGB 交换链格式报给调用方（值取自 MTLPixelFormat.h）
constexpr NSUInteger kLayerPixelFormatBGRA8UnormSrgb = 81;

// 图层的内容倍率：调用方指定了就用它的，否则跟随窗口所在显示器的 backingScaleFactor；
// 没有窗口（离屏跑帧）时没有可跟随的对象，返回 1
CGFloat LayerContentScale(const VulkanContextState& s)
{
    if (s.content_scale > 0.0f)
        return (CGFloat)s.content_scale;
    if (s.native_window)
        return MsgSendScale((id)s.native_window, "backingScaleFactor");
    return 1.0;
}
} // namespace

// 公开的 VulkanContext 只是实现外面的一层薄壳，它的入口全部转发
VulkanContext::VulkanContext(void* native_window, bool transparent, float content_scale)
    : impl_(std::make_shared<detail::VulkanContextImpl>(native_window, transparent, content_scale))
{
}

VulkanContext::~VulkanContext() = default;

void* VulkanContext::GetDevice() const
{
    return impl_->GetDevice();
}

void VulkanContext::SetDrawableSize(int width, int height)
{
    impl_->SetDrawableSize(width, height);
}

detail::IBackend& VulkanContext::GetBackend()
{
    return *impl_;
}

std::shared_ptr<detail::IBackend> VulkanContext::GetBackendOwner() const
{
    return impl_;
}

// 构造：先建实例与 surface，再选设备与队列（present 支持此时可查）；给了窗口就在最后建交换链，
// 先按 1×1 建，首帧再按真实尺寸重建
VulkanContextImpl::VulkanContextImpl(void* native_window, bool transparent, float content_scale)
    : state_(std::make_unique<VulkanContextState>())
{
    CreateInstance();
    if (native_window)
        AttachToWindow(native_window, transparent, content_scale);
    PickPhysicalDevice();
    CreateDevice();
    CreateCommandPool();
    CreateRenderPass();
    CreateFontDescriptors();
    CreatePipelines();
    CreatePerFrameResources();
    if (native_window)
        CreateSwapchain(*state_);
}

VulkanContextImpl::~VulkanContextImpl() = default;

void* VulkanContextImpl::GetDevice() const
{
    return (void*)state_->device;
}

// 给原生窗口挂一个 CAMetalLayer 并据此建出 surface；失败抛 vu::Error
void VulkanContextImpl::AttachToWindow(void* native_window, bool transparent, float content_scale)
{
    if (state_->instance == VK_NULL_HANDLE || !native_window)
        throw UsageError("Cannot attach to a window without an instance");

    // 图层与交换链都读这个开关：AttachLayer 设不设 opaque、CreateSwapchain 选哪种合成
    state_->transparent = transparent;
    state_->content_scale = content_scale;

    // 纯 C++ 调用方自己开不了池，所以池随这次调用打开并排空
    AutoreleasePool pool;

    id window = (id)native_window;
    id view = MsgSendId(window, "contentView");
    if (view == nil)
        throw Error("The window has no content view");

    // alloc 给出唯一一个引用；这个持有者拥有它，并在离场时释放
    ObjcRef layer;
    layer.Adopt(ObjcAllocInit("CAMetalLayer"));
    if (layer.Get() == nil)
        throw Error("Cannot create the CAMetalLayer");

    // 内容倍率：没指定就跟随显示器，所以图层会跟上一个移动过的窗口或系统缩放变化
    MsgSendScaleArg(layer.Get(), "setContentsScale:", LayerContentScale(*state_));
    // 它挂在现有的 contentView 上，glfw 输入仍留在那个视图，不加额外子视图
    MsgSendBoolArg(view, "setWantsLayer:", YES);
    MsgSendIdArg(view, "setLayer:", layer.Get());

    state_->native_window = native_window;
    // 视图与 context 各取自己的一个引用；持有者的引用在这里丢掉，图层活到它被需要的时间为止
    AttachLayer((void*)layer.Get());
}

// 从一块已建好的 CAMetalLayer 建出 surface 并接管两者
void VulkanContextImpl::AttachLayer(void* cametal_layer, bool framebuffer_only)
{
    VulkanContextState& s = *state_;
    if (s.instance == VK_NULL_HANDLE || !cametal_layer)
        throw UsageError("Cannot attach a layer without an instance");

    // 再次挂图层会替换掉上一个 surface；依赖它的一切先拆下来，否则交换链会指向已销毁的 surface，旧图层也会泄漏
    if (s.surface != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(s.device);
        DestroySwapchain(s);
        s.surface.Reset();
    }
    s.layer.Reset();

    id layer = (id)cametal_layer;
    s.readback_enabled = !framebuffer_only;
    MsgSendUIntArg(layer, "setPixelFormat:", kLayerPixelFormatBGRA8UnormSrgb);
    MsgSendBoolArg(layer, "setFramebufferOnly:", framebuffer_only ? YES : NO);
    MsgSendBoolArg(layer, "setOpaque:", s.transparent ? NO : YES);

    // 非 ARC：调用方保留自己的引用，本 context 另取一个
    s.layer.Set(layer);

    VkMetalSurfaceCreateInfoEXT surface_ci{};
    surface_ci.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
    surface_ci.pLayer = (const void*)layer;
    if (vkCreateMetalSurfaceEXT(s.instance, &surface_ci, nullptr, s.surface.Put()) != VK_SUCCESS)
        throw Error("Cannot create the Metal surface");

    // 构造早期还没有物理设备，校验留给 PickPhysicalDevice；离屏测试直接调 AttachLayer 时在这里校验
    if (s.physical != VK_NULL_HANDLE)
        ValidateSurfaceFormat(s);

    s.swapchain_dirty = true;
}

// 记录并应用每张交换链图像的像素尺寸
void VulkanContextImpl::SetDrawableSize(int width, int height)
{
    VulkanContextState& s = *state_;
    if (width == s.drawable_w && height == s.drawable_h)
        return;

    s.drawable_w = width;
    s.drawable_h = height;
    s.swapchain_dirty = true;

    id layer = s.layer.Get();
    if (layer == nil)
        return;

    CGSize size = (width > 0 && height > 0) ? CGSizeMake((CGFloat)width, (CGFloat)height)
                                            : CGSizeMake(0.0, 0.0);
    MsgSendSizeArg(layer, "setDrawableSize:", size);

    // 内容倍率同样每帧同步，窗口移到另一块显示器时也跟着变；离屏跑帧没有倍率可同步
    if (s.native_window || s.content_scale > 0.0f)
        MsgSendScaleArg(layer, "setContentsScale:", LayerContentScale(s));
}

int VulkanContextImpl::GetPixelWidth() const
{
    return state_->pixel_w;
}

int VulkanContextImpl::GetPixelHeight() const
{
    return state_->pixel_h;
}

} // namespace vu
