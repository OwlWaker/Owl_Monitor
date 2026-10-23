// visual_ui.hpp - 公开头：只放公开 C++ API 与它必需的声明，实现拆在 src/*.cpp 里
// 包含本头并链接 libvisual_ui.a 即可使用；内部类型（Vulkan 后端、Objective-C 胶水等）都在 visual_ui_internal.hpp，不随本头外传
#pragma once

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>

#include "color.hpp"
#include "color_palette.hpp"

namespace vu
{

class Renderer;
class VulkanContext;
class FontRenderer;

namespace detail
{
// 具体实现的声明都在 detail 里，公开 API 只用 vu 的 POD 与这几个不完整类型
class IBackend;
class VulkanContextImpl;
// 一块单通道字形图集纹理及其背后的 Vulkan 对象；指针拥有它们，所以这里只需前置声明
// 类型在更下方定义
class AtlasTexture;
// 测试与实现单元用的渲染器工厂；定义在内部头 renderer_internal.hpp，公开 API 里只有这个名字
struct RendererFactory;

} // namespace detail

// 获取资源失败时抛出：构造 VulkanContext / Renderer、挂图层、重建交换链、扩容顶点缓冲；库不发放错误码，拿不到资源就抛
class Error : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

// 调用方把接口用错了（帧还没结束就再开一帧、画没预缓存的字、上传矩形越界）：与拿不到资源分开，
// 这类错误靠改调用方的代码解决。它仍派生自 Error，所以原来的 catch (const vu::Error&) 继续有效
class UsageError : public Error
{
  public:
    using Error::Error;
};

// 二维点
struct Point
{
    float x = 0.0f, y = 0.0f;
    Point() = default;
    Point(float x, float y) : x(x), y(y) {}
    Point operator+(Point o) const
    {
        return {x + o.x, y + o.y};
    }
};

// 矩形，x y 是左上角，w h 是宽高
struct Rect
{
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    Rect() = default;
    Rect(float x, float y, float w, float h) : x(x), y(y), w(w), h(h) {}

    // 只有宽高的矩形，左上角在原点；单独取名，避免 Rect{8, 4} 被误读成坐标
    static Rect FromSize(float w, float h)
    {
        return Rect{0.0f, 0.0f, w, h};
    }

    Point GetTopLeft() const
    {
        return {x, y};
    }

    float GetRight() const
    {
        return x + w;
    }
    float GetBottom() const
    {
        return y + h;
    }
    float GetCenterY() const
    {
        return y + h * 0.5f;
    }
    bool Contains(float px, float py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

// 后端无关的几何辅助函数：纯数值，不碰图形 API，也不需要图形上下文

// 把四个圆角半径夹到不超过矩形尺寸的一半
inline void ClampRadii(float w, float h, float& rad_tl, float& rad_tr, float& rad_br, float& rad_bl)
{
    float max_r = fminf(w, h) * 0.5f;
    if (max_r < 0.0f)
        max_r = 0.0f;
    rad_tl = fminf(rad_tl, max_r);
    rad_tr = fminf(rad_tr, max_r);
    rad_br = fminf(rad_br, max_r);
    rad_bl = fminf(rad_bl, max_r);
}

// 填出矩形的两个三角形顶点
inline void FillQuadVerts(float* verts, Rect rect)
{
    verts[0] = rect.x;
    verts[1] = rect.y;
    verts[2] = rect.GetRight();
    verts[3] = rect.y;
    verts[4] = rect.GetRight();
    verts[5] = rect.GetBottom();
    verts[6] = rect.x;
    verts[7] = rect.y;
    verts[8] = rect.GetRight();
    verts[9] = rect.GetBottom();
    verts[10] = rect.x;
    verts[11] = rect.GetBottom();
}

// 文字的水平对齐
enum class TextAlign
{
    Left,
    Center,
    Right,
};

// 字形图集页的默认分辨率（正方形）；实际值由 FontConfig::atlas_size 给出
inline constexpr int kDefaultAtlasSize = 1024;

// 一个字形的 x 方向亚像素相位个数：位图按 1/4 像素的相位分别光栅化，整数像素摆放也能表现非整数笔位置，不必靠图集插值（见 AppendLineQuads）
inline constexpr int kSubpixelPhases = 4;

// 字形图集缓存的配置；构造 Renderer / FontRenderer 时给一次
struct FontConfig
{
    // 每页图集的分辨率（正方形），单页内存是它的平方字节
    int atlas_size = kDefaultAtlasSize;
    // 每个字号最多留几页图集，到上限后淘汰最久没用的一页
    int max_pages = 4;
    // 同时保留几个字号缓存，到上限后淘汰最久没用且能安全释放的一个
    int max_size_caches = 8;
};

// 一块 RGBA8 纹理：由 Renderer::CreateImage 建出，Renderer::UpdateImage 上传像素，Renderer::DrawImage 画成四边形。
// 纹理依赖 Renderer 背后的 Vulkan 设备，所以必须比 Renderer 先析构；移动语义让它能放进容器。
// An RGBA8 texture: create it with Renderer::CreateImage, upload with UpdateImage and draw it with DrawImage.
// It depends on the renderer's Vulkan device, so it must be destroyed before the renderer; it is movable
// so it can live in containers.
class Image
{
  public:
    Image() = default;
    ~Image();

    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    Image(Image&& other) noexcept;
    Image& operator=(Image&& other) noexcept;

    // 是否持有纹理（默认构造或移动之后为假）
    bool IsValid() const
    {
        return texture_ != nullptr;
    }
    int GetWidth() const
    {
        return width_;
    }
    int GetHeight() const
    {
        return height_;
    }

  private:
    friend class Renderer;
    // 具体纹理类型在内部头里；公开头只保留一个共享指针
    std::shared_ptr<detail::AtlasTexture> texture_;
    int width_ = 0;
    int height_ = 0;
    // 是否至少上传过一次；从未上传的纹理不能采样，DrawImage 会跳过它
    bool uploaded_ = false;
};

// 本库不是线程安全的：context、renderer 与字体缓存的所有调用都必须串行（同一线程），库内部没有加锁
// Vulkan context：构造即获取，析构即释放
// 实例、设备、交换链、五条管线与每一笔绘制都在 VulkanContextImpl 后面，调用方看不到
// 名字在 namespace vu，与 MacTypes.h 的 Point、Rect 不同作用域
class VulkanContext
{
  public:
    // 构造即建出实例；给了原生窗口就先挂 CAMetalLayer、建 VkSurface，再选设备与队列并建渲染通道、五条管线与交换链；
    // 任何一步失败都抛 vu::Error，抛出前已释放已获取的部分。native_window 是 glfwGetCocoaWindow 的返回值（取 void* 以免依赖 glfw），图层与
    // surface 随窗口消亡；nullptr 表示只建设备与管线（管线自检用）。transparent 为真时图层不设 opaque、交换链改用预乘合成，
    // 需窗口本身也透明（GLFW_TRANSPARENT_FRAMEBUFFER）。content_scale 是图层的内容倍率：0 跟随显示器（Retina 上为 2），
    // 给 1 表示按点渲染，交换链只有窗口点尺寸那么大，画面由合成器放大（省显存与带宽，边缘变软）
    explicit VulkanContext(void* native_window = nullptr, bool transparent = false,
                           float content_scale = 0.0f);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    // 设备句柄
    void* GetDevice() const;

    // 记录并应用每张交换链图像的像素尺寸，调用方每帧把 glfwGetFramebufferSize 交进来即可
    // 本库不问窗口本身：窗口与视图的几何会滞后（实测改变尺寸后拿到过旧值），帧缓冲尺寸才是权威的
    void SetDrawableSize(int width, int height);

  private:
    // 渲染器是唯一能碰后端的内部使用者，别的调用方碰不到它
    friend class Renderer;

    // 后端接口的访问器，只给 Renderer；绘制层据此与 VulkanContextImpl 解耦
    detail::IBackend& GetBackend();
    // 与 GetBackend 指向同一对象，但持有它：Renderer 拿到这个共享指针，context 先析构也不会悬垂
    std::shared_ptr<detail::IBackend> GetBackendOwner() const;

    // 具体实现，公开头里只保留一个不完整类型指针
    std::shared_ptr<detail::VulkanContextImpl> impl_;
};

// Vulkan 渲染器：绘制矩形、圆角框、阴影、线段、文字与 RGBA 图像；所有坐标都是帧缓冲的物理像素，中间没有缩放层
class Renderer
{
  public:
    // 构造即绑定 context 并一步建好字体（Vulkan 管线与描述符都在 VulkanContext 里），不预缓存任何字号；
    // font_path 为空时用平台候选字体，字体建不出来就抛 vu::Error，此时本对象不存在
    Renderer(VulkanContext& ctx, const char* font_path = nullptr,
             const FontConfig& font_config = {});
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // 开始一帧；返回 false 表示这帧画不了（没有图层或取不到交换链图像），交换链重建或顶点缓冲扩容失败抛 vu::Error
    bool BeginFrame();
    // 结束一帧，提交并呈现
    void EndFrame();
    // 放弃当前帧：不提交，丢弃本帧已记录的绘制
    void AbortFrame();

    // 画一个实心矩形
    void DrawRect(Rect rect, Color c);
    // 画一个圆角矩形
    void DrawRoundedRect(Rect rect, float radius, Color c);
    // 画一个圆角描边
    void DrawRoundedOutline(Rect rect, float radius, Color c, float thickness);
    // 画一个四角半径各异的矩形
    void DrawRoundedRectEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                           Color c);
    // 画一个四角半径各异的描边
    void DrawRoundedOutlineEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                              Color c, float thickness);
    // 画一个向外扩散的阴影
    void DrawShadow(Rect rect, float radius, Color color, float spread);
    // 画一个四角半径各异的阴影
    void DrawShadowEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                      Color color, float spread);
    // 画一条线段，方向任意；thickness 是线条粗细，单位像素，端点不做像素对齐
    void DrawLine(Point from, Point to, Color c, float thickness = 1.0f);

    // 设置裁剪矩形，单位是帧缓冲物理像素：之后所有绘制（图元、文字、图像）都限制在它与 drawable 的交集里。
    // 裁剪是动态状态，BeginFrame 会把它重置为整张图像；空矩形（宽或高小于 1 像素）裁掉全部绘制
    void SetScissor(Rect rect);
    // 清除裁剪，恢复整张 drawable
    void ClearScissor();

    // 建一块 RGBA8 纹理；像素按 sRGB 编码，行优先、自上而下，宽度和高度都必须大于 0
    Image CreateImage(int width, int height);
    // 上传整张图：pixels 是 width * height 个 RGBA8 像素，行优先、自上而下
    void UpdateImage(Image& image, const void* pixels);
    // 上传一块区域：pixels 是 width * height 个 RGBA8 像素；矩形必须落在图内
    void UpdateImage(Image& image, int x, int y, int width, int height, const void* pixels);
    // 把图像画进矩形；纹理坐标是 (0,0) 左上到 (1,1) 右下，tint 与纹理颜色在线性空间相乘
    void DrawImage(Rect rect, const Image& image,
                   Color tint = Color{1.0f, 1.0f, 1.0f, 1.0f});

    // 在矩形的水平范围内逐行对齐文字：'\n' 换行，行距为自然行高乘 line_spacing；不使用矩形高度、不自动折行，
    // 但受 SetScissor 的裁剪区限制
    // 文字里的每个字都必须先经 CacheText 预缓存过，否则抛 vu::Error
    void DrawText(Rect alignment_rect, const char* text, Color c, float font_size,
                  TextAlign align = TextAlign::Left, float line_spacing = 1.0f);
    // 缓存一句话里的每个字（逐码点预光栅化全部亚像素相位）；不同字号各自独立缓存
    void CacheText(const char* text, float font_size);
    // 把一句话里的每个字从缓存移除；之后 DrawText 遇到它们抛 vu::Error
    void RemoveText(const char* text, float font_size);
    // 这句话的每个字是否都已缓存（空串返回 true）
    bool IsCached(const char* text, float font_size);
    // 释放一个字号的全部图集缓存；该字号不存在或仍有在飞帧采样它时返回 false
    bool ReleaseSize(float font_size);
    // 帧缓冲像素尺寸，与 VulkanContextImpl::GetPixelWidth/Height 一致，每次 BeginFrame 刷新
    float GetPixelWidth() const;
    float GetPixelHeight() const;

    // 取字体渲染器
    FontRenderer& GetFont();

  private:
    // 让字体渲染器能经 GetBackend() 拿到后端接口
    friend class FontRenderer;
    // 只给内部工厂用：直接绑定一个后端，绕过 VulkanContext 的窗口路径
    friend struct detail::RendererFactory;
    Renderer(std::shared_ptr<detail::IBackend> backend, const char* font_path,
             const FontConfig& config);

    // 矩形绘制的核心实现
    void DrawRectImpl(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl, Color fill,
                      Color border, float border_width);

    // 后端接口，所有绘制经它提交；绘制路径不依赖 VulkanContextImpl。
    // owner_ 先声明，所以比 backend_ 与 font_ 活得久：图集析构时后端仍然存在
    std::shared_ptr<detail::IBackend> backend_owner_;
    detail::IBackend& backend_;

    // 取后端接口，只给 FontRenderer
    detail::IBackend& GetBackend();

    // 帧缓冲尺寸，单位像素
    float pixel_width_ = 0, pixel_height_ = 0;

    // DrawText 逐行绘制时复用的一行切片，避免每行都分配一次字符串
    std::string line_buf_;

    // 字体渲染器
    std::unique_ptr<FontRenderer> font_;
};


} // namespace vu

#include "font.hpp"
