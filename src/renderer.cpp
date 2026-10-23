#include "renderer.hpp"

#include "visual_ui.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace
{
// Owl 的 Color 与 visual_ui 的 Color 是不同名字空间下的同形结构
// Owl's Color and visual_ui's Color are same-shaped but live in different scopes
vu::Color ToVu(Color c)
{
    return vu::Color{c.r, c.g, c.b, c.a};
}
} // namespace

// 渲染器的全部可变状态：visual_ui 渲染器、点 → 像素倍率、裁剪与帧状态、图标纹理缓存
// Every mutable bit of state: the visual_ui renderer, scale, clip, frame flags and the icon cache
struct Renderer::Impl
{
    explicit Impl(vu::VulkanContext& context) : renderer(std::make_unique<vu::Renderer>(context)) {}

    // 图标纹理在 renderer 之后声明，析构时先销毁；renderer 持有的后端因此活得更久
    // Icons are declared after the renderer so they die first and the backend outlives them
    std::unique_ptr<vu::Renderer> renderer;
    float scale = 1.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool frame = false;
    vu::Rect clip{0.0f, 0.0f, 0.0f, 0.0f};
    // 应用图标纹理按源位图指针缓存：同一 PID 的位图只上传一次，之后每帧画一个纹理四边形
    // Icon textures keyed by the source bitmap pointer: upload once, draw a quad every frame
    std::unordered_map<const uint32_t*, vu::Image> icons;

    // 字号的物理像素取整：与 visual_ui 内部 (int)(size + 0.5) 的规则一致
    // Round a point size to physical pixels, matching visual_ui's own rounding
    float PixelSize(float size) const
    {
        float px = std::floor(size * scale + 0.5f);
        return px < 1.0f ? 1.0f : px;
    }

    // 矩形是否与当前裁剪区相交；完全在外时可以跳过这笔绘制（真正的裁剪由 GPU 做）
    // Whether a rect touches the current clip; fully outside draws can be skipped
    bool Visible(const vu::Rect& rect) const
    {
        return rect.x < clip.x + clip.w && rect.x + rect.w > clip.x && rect.y < clip.y + clip.h &&
               rect.y + rect.h > clip.y;
    }
};

// 构造即绑定上下文并建好字体；失败时 visual_ui 抛 vu::Error，本对象不会存在
// Construction binds the context and builds the font; visual_ui throws on failure
Renderer::Renderer(vu::VulkanContext& context) : impl_(std::make_unique<Impl>(context)) {}

// 成员按声明的逆序析构：图标纹理先释放，然后是 vu::Renderer（字体齐集依赖 context）
// Members die in reverse order: icon textures first, then vu::Renderer
Renderer::~Renderer() = default;

// 开始一帧：visual_ui 取交换链图像并开启渲染通道，裁剪区重置为整张 drawable
// Begin a frame and reset the clip to the whole drawable
bool Renderer::BeginFrame(int width, int height, float scale)
{
    if (!impl_->renderer)
        return false;

    if (!impl_->renderer->BeginFrame())
        return false;

    impl_->w = (float)width;
    impl_->h = (float)height;
    impl_->scale = scale > 0.0f ? scale : 1.0f;
    // 交换链的实际像素尺寸才是画布：窗口尺寸与 surface 报回的尺寸可能有细微差异
    // The swapchain's actual pixel size is the canvas; it can differ from the window math
    const float pixel_w = (float)impl_->renderer->GetPixelWidth();
    if (pixel_w > 0.0f && width > 0)
        impl_->scale = pixel_w / (float)width;

    impl_->frame = true;
    impl_->clip = vu::Rect{0.0f, 0.0f, pixel_w, (float)impl_->renderer->GetPixelHeight()};
    return true;
}

void Renderer::EndFrame()
{
    if (!impl_->renderer || !impl_->frame)
        return;
    impl_->frame = false;
    impl_->renderer->EndFrame();
}

void Renderer::AbortFrame()
{
    if (!impl_->renderer || !impl_->frame)
        return;
    impl_->frame = false;
    impl_->renderer->AbortFrame();
}

bool Renderer::IsFrameActive() const
{
    return impl_->frame;
}

// 把点坐标的矩形与四角半径换成物理像素；真正的裁剪由 GPU 的 scissor 完成，这里只做整笔剔除
// Convert point bounds to pixels; the GPU scissor does the exact clipping, this only skips misses
void Renderer::DrawRoundedRectEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                                 Color c)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame)
        return;
    const vu::Rect r{rect.x * d.scale, rect.y * d.scale, rect.w * d.scale, rect.h * d.scale};
    if (!d.Visible(r))
        return;
    d.renderer->DrawRoundedRectEx(r, rad_tl * d.scale, rad_tr * d.scale, rad_br * d.scale,
                                  rad_bl * d.scale, ToVu(c));
}

void Renderer::DrawRoundedOutlineEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                                    Color c, float thickness)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame || thickness <= 0.0f)
        return;
    const vu::Rect r{rect.x * d.scale, rect.y * d.scale, rect.w * d.scale, rect.h * d.scale};
    if (!d.Visible(r))
        return;
    d.renderer->DrawRoundedOutlineEx(r, rad_tl * d.scale, rad_tr * d.scale, rad_br * d.scale,
                                     rad_bl * d.scale, ToVu(c), thickness * d.scale);
}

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

// 阴影：按扩散后的范围做整笔剔除，形状原样交给 GPU（scissor 会裁掉越界部分）
// Shadows are culled by their spread; the GPU scissor clips the actual overhang
void Renderer::DrawShadowEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                            Color color, float spread)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame || spread <= 0.0f || color.a <= 0.0f)
        return;
    const float sp = spread * d.scale;
    const vu::Rect body{rect.x * d.scale, rect.y * d.scale, rect.w * d.scale, rect.h * d.scale};
    const vu::Rect reach{body.x - sp, body.y - sp, body.w + sp * 2.0f, body.h + sp * 2.0f};
    if (!d.Visible(reach))
        return;
    d.renderer->DrawShadowEx(body, rad_tl * d.scale, rad_tr * d.scale, rad_br * d.scale,
                             rad_bl * d.scale, ToVu(color), sp);
}

void Renderer::DrawShadow(Rect rect, float radius, Color color, float spread)
{
    DrawShadowEx(rect, radius, radius, radius, radius, color, spread);
}

// 线段：端点与粗细都乘倍率；完全在裁剪区外就跳过
// Lines scale both ends and thickness, skipping those entirely outside the clip
void Renderer::DrawLine(Point from, Point to, Color c, float thickness)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame || thickness <= 0.0f || c.a <= 0.0f)
        return;
    const float x0 = from.x * d.scale;
    const float y0 = from.y * d.scale;
    const float x1 = to.x * d.scale;
    const float y1 = to.y * d.scale;
    const float pad = thickness * d.scale * 0.5f + 1.0f;
    const vu::Rect bounds{std::min(x0, x1) - pad, std::min(y0, y1) - pad,
                          std::fabs(x1 - x0) + pad * 2.0f, std::fabs(y1 - y0) + pad * 2.0f};
    if (!d.Visible(bounds))
        return;
    d.renderer->DrawLine(vu::Point{x0, y0}, vu::Point{x1, y1}, ToVu(c), thickness * d.scale);
}

// 裁剪：点坐标换成物理像素后交给 visual_ui 的动态 scissor，文字与图像也一并被裁
// Scissor: points to pixels, handed to visual_ui's dynamic scissor (text and images included)
void Renderer::SetScissor(Rect rect)
{
    Impl& d = *impl_;
    const vu::Rect r{rect.x * d.scale, rect.y * d.scale, rect.w * d.scale, rect.h * d.scale};
    d.clip = r;
    if (d.renderer)
        d.renderer->SetScissor(r);
}

void Renderer::ClearScissor()
{
    Impl& d = *impl_;
    if (!d.renderer)
        return;
    d.clip =
        vu::Rect{0.0f, 0.0f, (float)d.renderer->GetPixelWidth(), (float)d.renderer->GetPixelHeight()};
    d.renderer->ClearScissor();
}

float Renderer::GetScreenWidth() const
{
    return impl_->w;
}
float Renderer::GetScreenHeight() const
{
    return impl_->h;
}
float Renderer::GetScale() const
{
    return impl_->scale;
}

// 文字宽度：visual_ui 按物理像素字号量宽度，这里换回点
// Width in points: visual_ui measures at the physical pixel size
float Renderer::GetTextWidth(const char* text, float size)
{
    if (!impl_->renderer || !text || !*text)
        return 0.0f;
    const float px = impl_->renderer->GetFont().GetTextWidth(text, impl_->PixelSize(size));
    return px / impl_->scale;
}

// 上下度量：同样从物理像素换回点
// Ascent/descent converted back to points
void Renderer::GetTextMetrics(float size, float& ascent, float& descent)
{
    ascent = 0.0f;
    descent = 0.0f;
    if (!impl_->renderer)
        return;
    float a = 0.0f;
    float d = 0.0f;
    impl_->renderer->GetFont().GetLineMetrics(impl_->PixelSize(size), a, d);
    ascent = a / impl_->scale;
    descent = d / impl_->scale;
}

float Renderer::GetLineHeight(float size)
{
    if (!impl_->renderer)
        return 0.0f;
    return impl_->renderer->GetFont().GetLineHeight(impl_->PixelSize(size)) / impl_->scale;
}

// 画一行文字：先预缓存整句字形再交给 visual_ui；裁剪由 scissor 精确完成
// Draw one line: cache the glyphs, then let visual_ui draw it; the scissor does exact clipping
void Renderer::DrawText(float x, float y, const char* text, Color c, float size)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame || !text || !*text)
        return;

    const float size_px = d.PixelSize(size);
    const float px = x * d.scale;
    const float py = y * d.scale;
    vu::FontRenderer& font = d.renderer->GetFont();
    const vu::Rect bounds{px, py, font.GetTextWidth(text, size_px), font.GetLineHeight(size_px)};
    if (!d.Visible(bounds))
        return;

    font.CacheText(text, size_px);
    font.DrawText(px, py, text, ToVu(c), size_px);
}

// 应用图标：按源位图指针缓存一块 RGBA8 纹理，之后每帧画一个四边形；透明像素由图像着色器丢弃
// App icons: one RGBA8 texture per source bitmap, drawn as a quad; the shader drops transparent texels
void Renderer::DrawIcon(Rect box, const uint32_t* rgba, int width, int height)
{
    Impl& d = *impl_;
    if (!d.renderer || !d.frame || !rgba || width <= 0 || height <= 0 || box.w <= 0.0f || box.h <= 0.0f)
        return;

    const vu::Rect dst{box.x * d.scale, box.y * d.scale, box.w * d.scale, box.h * d.scale};
    if (!d.Visible(dst))
        return;

    auto it = d.icons.find(rgba);
    if (it == d.icons.end())
    {
        vu::Image image = d.renderer->CreateImage(width, height);
        d.renderer->UpdateImage(image, rgba);
        it = d.icons.emplace(rgba, std::move(image)).first;
    }
    d.renderer->DrawImage(dst, it->second, vu::Color{1.0f, 1.0f, 1.0f, 1.0f});
}
