// vu_renderer.cpp - 绘图前端（原 Visual_UI 的 renderer.cpp，合并时改名以避免与应用的 renderer.cpp 冲突）：Renderer 的矩形、圆角框、阴影、线段与文字排版入口。所有绘制经
// detail::IBackend 提交，不依赖 VulkanContextImpl
#include "renderer_internal.hpp"

#include <cstring>
#include <utility>

namespace vu
{
using namespace detail;

// Image 的构造/析构/移动：纹理的实际类型在内部头里，公开头只保留共享指针
Image::~Image() = default;

Image::Image(Image&& other) noexcept
    : texture_(std::move(other.texture_)), width_(other.width_), height_(other.height_),
      uploaded_(other.uploaded_)
{
    other.width_ = 0;
    other.height_ = 0;
    other.uploaded_ = false;
}

Image& Image::operator=(Image&& other) noexcept
{
    if (this != &other)
    {
        texture_ = std::move(other.texture_);
        width_ = other.width_;
        height_ = other.height_;
        uploaded_ = other.uploaded_;
        other.width_ = 0;
        other.height_ = 0;
        other.uploaded_ = false;
    }
    return *this;
}

// 构造即建好字体；font_path 为空时按平台候选表取，建不出来就抛，本对象不会存在
Renderer::Renderer(VulkanContext& ctx, const char* font_path, const FontConfig& font_config)
    : Renderer(ctx.GetBackendOwner(), font_path, font_config)
{
}

// 内部路径：调用方已经持有后端（测试与实现单元），所有权交给本对象
Renderer::Renderer(std::shared_ptr<detail::IBackend> backend, const char* font_path,
                   const FontConfig& font_config)
    : backend_owner_(std::move(backend)), backend_(*backend_owner_)
{
    font_ = std::make_unique<FontRenderer>(*this, font_path, font_config);
}

// font_ 是 unique_ptr，析构时释放字体映射与全部字号缓存
Renderer::~Renderer() = default;

// 开始一帧：从 context 取本帧的交换链图像与命令缓冲，帧缓冲尺寸与分辨率随之而来
bool Renderer::BeginFrame()
{
    if (!backend_.BeginFrame())
        return false;

    pixel_width_ = (float)backend_.GetPixelWidth();
    pixel_height_ = (float)backend_.GetPixelHeight();
    backend_.SetResolution(pixel_width_, pixel_height_);

    return true;
}

// 结束一帧：把本帧命令交给 context 提交
void Renderer::EndFrame()
{
    backend_.EndFrame();
}

// 放弃当前帧：不提交，丢弃本帧已记录的绘制
void Renderer::AbortFrame()
{
    backend_.AbortFrame();
}

// 三个简化入口：一个直角矩形，以及四角同半径的圆角矩形与描边，都转给 Ex 版本
void Renderer::DrawRect(Rect rect, Color c)
{
    DrawRoundedRectEx(rect, 0, 0, 0, 0, c);
}

void Renderer::DrawRoundedRect(Rect rect, float radius, Color c)
{
    DrawRoundedRectEx(rect, radius, radius, radius, radius, c);
}

void Renderer::DrawRoundedOutline(Rect rect, float radius, Color c, float thickness)
{
    DrawRoundedOutlineEx(rect, radius, radius, radius, radius, c, thickness);
}

// 矩形绘制的核心，填好 uniform 并把四条边取整到整像素
void Renderer::DrawRectImpl(Rect rect, float rad_tl, float rad_tr, float rad_br,
                            float rad_bl, Color fill, Color border, float border_width)
{
    // 描边或分隔线正好落在像素边界上，而不是跨半像素变软
    rect = SnapRect(rect);

    ClampRadii(rect.w, rect.h, rad_tl, rad_tr, rad_br, rad_bl);

    // 半径按 右下、右上、左下、左上 的顺序，与着色器里 sdRoundedBox 的取法一致
    UiRect u{};
    u.rect_pos = MakeVec2(rect.x, rect.y);
    u.rect_size = MakeVec2(rect.w, rect.h);
    u.radius = FromRadii(rad_tl, rad_tr, rad_br, rad_bl);
    u.color = FromColor(fill);
    u.border_color = FromColor(border);
    u.border_width = border_width;

    float verts[12];
    FillQuadVerts(verts, rect);
    try
    {
        backend_.DrawShape(verts, u);
    }
    catch (...)
    {
        // 顶点缓冲扩容等失败会让本帧无法继续；丢掉本帧再把异常交给调用方
        backend_.AbortFrame();
        throw;
    }
}

// 填充与描边都走 DrawRectImpl，阴影有自己的着色器，把矩形按 spread 向外铺开
void Renderer::DrawRoundedRectEx(Rect rect, float rad_tl, float rad_tr, float rad_br,
                                        float rad_bl, Color c)
{
    DrawRectImpl(rect, rad_tl, rad_tr, rad_br, rad_bl, c, {0, 0, 0, 0}, 0.0f);
}

void Renderer::DrawRoundedOutlineEx(Rect rect, float rad_tl, float rad_tr, float rad_br,
                                    float rad_bl, Color c, float thickness)
{
    DrawRectImpl(rect, rad_tl, rad_tr, rad_br, rad_bl, {0, 0, 0, 0}, c, thickness);
}

void Renderer::DrawShadow(Rect rect, float radius, Color color, float spread)
{
    DrawShadowEx(rect, radius, radius, radius, radius, color, spread);
}

void Renderer::DrawShadowEx(Rect rect, float rad_tl, float rad_tr, float rad_br,
                                   float rad_bl, Color color, float spread)
{
    if (spread <= 0.0f || color.a <= 0.0f)
        return;

    // 阴影与它所属的主体一起对齐，所以主体的描边总能盖住阴影的内圈
    rect = SnapRect(rect);

    ClampRadii(rect.w, rect.h, rad_tl, rad_tr, rad_br, rad_bl);

    Rect shadow_rect = {rect.x - spread, rect.y - spread, rect.w + spread * 2.0f,
                        rect.h + spread * 2.0f};

    UiShadow u{};
    u.rect_pos = MakeVec2(rect.x, rect.y);
    u.rect_size = MakeVec2(rect.w, rect.h);
    u.radius = FromRadii(rad_tl, rad_tr, rad_br, rad_bl);
    u.shadow_color = FromColor(color);
    u.shadow_spread = spread;

    // 顶点覆盖阴影扩散到的一圈，SDF 距离把它向内收拢
    float verts[12];
    FillQuadVerts(verts, shadow_rect);
    try
    {
        backend_.DrawShadow(verts, u);
    }
    catch (...)
    {
        backend_.AbortFrame();
        throw;
    }
}

// 线段：顶点流只盖住线本身（四周各多留一像素给抗锯齿），距离由片元着色器按两个端点算，所以方向任意
void Renderer::DrawLine(Point from, Point to, Color c, float thickness)
{
    if (thickness <= 0.0f || c.a <= 0.0f)
        return;

    const float pad = thickness * 0.5f + 1.0f;
    const Rect bounds{fminf(from.x, to.x) - pad, fminf(from.y, to.y) - pad,
                      fabsf(to.x - from.x) + pad * 2.0f, fabsf(to.y - from.y) + pad * 2.0f};

    UiLine u{};
    u.p0 = MakeVec2(from.x, from.y);
    u.p1 = MakeVec2(to.x, to.y);
    u.color = FromColor(c);
    u.thickness = thickness;

    float verts[12];
    FillQuadVerts(verts, bounds);
    try
    {
        backend_.DrawLine(verts, u);
    }
    catch (...)
    {
        // 顶点缓冲扩容等失败会让本帧无法继续；丢掉本帧再把异常交给调用方
        backend_.AbortFrame();
        throw;
    }
}

// 裁剪矩形直接交给后端；物理像素、越界部分由后端夹到 drawable
void Renderer::SetScissor(Rect rect)
{
    backend_.SetScissor(rect);
}

// 清除裁剪：恢复整张 drawable
void Renderer::ClearScissor()
{
    backend_.SetScissor(Rect{0.0f, 0.0f, pixel_width_, pixel_height_});
}

// 建一块 RGBA8 纹理；尺寸非法属于调用方用错接口
Image Renderer::CreateImage(int width, int height)
{
    if (width <= 0 || height <= 0)
        throw UsageError("Image size must be positive");

    Image image;
    image.texture_ = backend_.CreateTextureRGBA8(width, height);
    image.width_ = width;
    image.height_ = height;
    return image;
}

// 上传整张图
void Renderer::UpdateImage(Image& image, const void* pixels)
{
    if (!pixels)
        throw UsageError("UpdateImage needs pixel data");
    UpdateImage(image, 0, 0, image.width_, image.height_, pixels);
}

// 上传一块区域；矩形越界或纹理为空都抛 UsageError
void Renderer::UpdateImage(Image& image, int x, int y, int width, int height, const void* pixels)
{
    if (!image.texture_)
        throw UsageError("UpdateImage called on an empty Image");
    if (!pixels || width <= 0 || height <= 0)
        throw UsageError("UpdateImage needs a non-empty pixel rectangle");
    if (x < 0 || y < 0 || width > image.width_ - x || height > image.height_ - y)
        throw UsageError("Image upload rectangle exceeds the image");

    backend_.UpdateTextureRGBA8(image.texture_.get(), x, y, width, height, pixels);
    image.uploaded_ = true;
}

// 把图像画进矩形：顶点与文字一样是位置 + 纹理坐标，矩形四条边取整到像素
void Renderer::DrawImage(Rect rect, const Image& image, Color tint)
{
    if (!image.texture_ || !image.uploaded_)
        return;

    rect = SnapRect(rect);
    if (rect.w <= 0.0f || rect.h <= 0.0f)
        return;

    const float verts[24] = {rect.x,           rect.y,           0.0f, 0.0f,
                             rect.GetRight(),  rect.y,           1.0f, 0.0f,
                             rect.GetRight(),  rect.GetBottom(), 1.0f, 1.0f,
                             rect.x,           rect.y,           0.0f, 0.0f,
                             rect.GetRight(),  rect.GetBottom(), 1.0f, 1.0f,
                             rect.x,           rect.GetBottom(), 0.0f, 1.0f};

    UiImage u{};
    u.tint = FromColor(tint);
    try
    {
        backend_.DrawImage(verts, 6, image.texture_.get(), u);
    }
    catch (...)
    {
        backend_.AbortFrame();
        throw;
    }
}

// 在矩形的水平范围内逐行对齐文字：'\n' 换行，行距为自然行高乘 line_spacing；未预缓存的字形抛 vu::Error
void Renderer::DrawText(Rect alignment_rect, const char* text, Color c, float font_size,
                        TextAlign align, float line_spacing)
{
    if (!text || !*text)
        return;

    FontRenderer& font = GetFont();

    try
    {
        const float line_height = font.GetLineHeight(font_size) * line_spacing;

        float pen_y = alignment_rect.y;
        const char* line = text;
        while (true)
        {
            const char* end = strchr(line, '\n');
            // 每行的切片复用同一个缓冲，避免逐行分配
            line_buf_.assign(line, end ? (std::size_t)(end - line) : strlen(line));
            if (!line_buf_.empty())
            {
                const float line_w = font.GetTextWidth(line_buf_.c_str(), font_size);
                float pen_x = alignment_rect.x;
                if (align == TextAlign::Center)
                    pen_x = alignment_rect.x + (alignment_rect.w - line_w) * 0.5f;
                else if (align == TextAlign::Right)
                    pen_x = alignment_rect.x + alignment_rect.w - line_w;
                font.DrawText(pen_x, pen_y, line_buf_.c_str(), c, font_size);
            }

            pen_y += line_height;
            if (!end)
                break;
            line = end + 1;
        }
    }
    catch (...)
    {
        // 缺字形等错误发生在帧中间：这里放弃本帧，调用方捕获后可以直接开始下一帧
        backend_.AbortFrame();
        throw;
    }
}

// 缓存一句话里的每个字
void Renderer::CacheText(const char* text, float font_size)
{
    GetFont().CacheText(text, font_size);
}

// 把一句话里的每个字从缓存移除
void Renderer::RemoveText(const char* text, float font_size)
{
    GetFont().RemoveText(text, font_size);
}

// 这句话的每个字是否都已缓存
bool Renderer::IsCached(const char* text, float font_size)
{
    return GetFont().IsCached(text, font_size);
}

// 释放一个字号的全部图集缓存
bool Renderer::ReleaseSize(float font_size)
{
    return GetFont().ReleaseSize(font_size);
}

// 帧缓冲像素尺寸的访问器
float Renderer::GetPixelWidth() const
{
    return pixel_width_;
}

float Renderer::GetPixelHeight() const
{
    return pixel_height_;
}

// 字体渲染器，建纹理、提交文字都要用它
FontRenderer& Renderer::GetFont()
{
    return *font_;
}

detail::IBackend& Renderer::GetBackend()
{
    return backend_;
}

namespace detail
{

std::unique_ptr<Renderer> RendererFactory::Make(std::shared_ptr<IBackend> backend,
                                                const char* font_path, const FontConfig& config)
{
    if (!backend)
        throw UsageError("RendererFactory needs a backend");
    return std::unique_ptr<Renderer>(new Renderer(std::move(backend), font_path, config));
}

} // namespace detail

} // namespace vu
