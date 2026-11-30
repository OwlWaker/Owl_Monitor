#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

#include "text.hpp"
#include "renderer.hpp"
#include "triangle.hpp"
#include "window.hpp"

namespace vk_window_lib
{

static Rect ToRect(PixelRegion region)
{
    return {static_cast<float>(region.x), static_cast<float>(region.y), static_cast<float>(region.width), static_cast<float>(region.height)};
}

static PixelRegion IntersectRegions(PixelRegion first, PixelRegion second)
{
    const int left = std::max(first.x, second.x);
    const int top = std::max(first.y, second.y);
    const int right = std::min(first.x + first.width, second.x + second.width);
    const int bottom = std::min(first.y + first.height, second.y + second.height);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

static Rect IntersectRects(Rect first, Rect second)
{
    const float left = std::max(first.x, second.x);
    const float top = std::max(first.y, second.y);
    const float right = std::min(first.GetRight(), second.GetRight());
    const float bottom = std::min(first.GetBottom(), second.GetBottom());
    return {left, top, std::max(0.0f, right - left), std::max(0.0f, bottom - top)};
}

static float GetMaxCornerRadius(Rect rect)
{
    return std::max(0.0f, std::min(rect.w, rect.h) * 0.5f);
}

static void ClampRadii(Rect rect, CornerRadii& radii)
{
    const float max_r = GetMaxCornerRadius(rect);
    radii.top_left = fminf(fmaxf(radii.top_left, 0.0f), max_r);
    radii.top_right = fminf(fmaxf(radii.top_right, 0.0f), max_r);
    radii.bottom_right = fminf(fmaxf(radii.bottom_right, 0.0f), max_r);
    radii.bottom_left = fminf(fmaxf(radii.bottom_left, 0.0f), max_r);
}

Renderer::Renderer(void* native_window, bool transparent, bool vsync, const FontOptions& options, const GraphicsDevice& device)
    : backend_(native_window, transparent, vsync, device), font_path_(options.font_path), font_config_(options.font_config)
{
    if (font_config_.atlas_size < 16 || font_config_.max_pages < 1 || font_config_.max_size_caches < 1)
    {
        throw FontUsageError("Invalid font cache configuration");
    }
    if (options.font_initialization == FontInitialization::Eager) GetFont();
}

Renderer::~Renderer()
{
    Cancel();
}

void Renderer::RequireActiveFrame() const
{
    if (!frame_active_) throw UsageError("Start a frame with Redraw or RedrawRegion before drawing or presenting");
}

void Renderer::RequireIdle(std::string_view operation) const
{
    if (frame_active_)
    {
        throw UsageError(std::string(operation) + " requires an idle window. Call it before starting a frame or after Present or CancelDrawing.");
    }
}

void Renderer::SyncListState()
{
    list_.SetState(transform_, frame_scissor_);
}

template <class Operation, class... Args> void Renderer::RecordDrawing(Operation operation, Args&&... args)
{
    RequireActiveFrame();
    const auto first_command = list_.GetCommands().size();
    try
    {
        std::invoke(operation, *this, std::forward<Args>(args)...);
    }
    catch (const UsageError&)
    {
        list_.Truncate(first_command);
        throw;
    }
    catch (...)
    {
        Cancel();
        throw;
    }
}

void Renderer::ClearTransforms() noexcept
{
    transform_ = {};
    transform_stack_.clear();
}

void Renderer::PrepareFrame(PixelSize size, PixelRegion region)
{
    frame_size_ = size;
    frame_region_ = frame_scissor_ = region;
    scissor_stack_.clear();
    list_.Reset();
    ClearTransforms();
    SyncListState();
}

void Renderer::Cancel() noexcept
{
    if (!frame_active_) return;

    backend_.AbortFrame();
    FinishFrame();
}

void Renderer::FinishFrame() noexcept
{
    frame_active_ = false;
    list_.Reset();
}

bool Renderer::Redraw(Color background, bool can_present, std::optional<LogicalRect> region)
{
    RequireColor(background);
    std::optional<FramebufferRect> requested;

    if (region) requested = FramebufferRect{ToFramebufferRegion(*region)};

    if (!can_present) return false;

    frame_active_ = true;

    try
    {
        // Uses the swapchain size only after acquiring the frame, avoiding stale-size clipping initialization during recreation.
        const auto frame_region = backend_.BeginFrame(requested);
        if (!frame_region)
        {
            FinishFrame();
            return false;
        }
        PrepareFrame(backend_.GetPixelSize(), *frame_region);
        RecordRect(ToRect({0, 0, frame_size_.width, frame_size_.height}), {}, background, {}, 0, true);
        return true;
    }
    catch (...)
    {
        Cancel();
        throw;
    }
}

void Renderer::Present()
{
    RequireActiveFrame();
    try
    {
        backend_.SubmitFrame(list_);
        FinishFrame();
    }
    catch (...)
    {
        Cancel();
        throw;
    }
}

void Renderer::SetDrawableSize(PixelSize size)
{
    backend_.SetDrawableSize(size);
}

bool Renderer::IsUsable() const noexcept
{
    return backend_.IsUsable();
}

RenderStats Renderer::GetRenderStats() const
{
    return backend_.GetRenderStats();
}

std::vector<std::uint8_t> Renderer::ReadPixels(PixelRegion region) const
{
    return backend_.ReadPixels(region);
}

bool Renderer::NeedsPresentationRetry() const
{
    return backend_.NeedsPresentationRetry();
}

Point Renderer::ToFramebuffer(LogicalPoint point) const
{
    return {point.value.x * display_scale_, point.value.y * display_scale_};
}

Rect Renderer::ToFramebuffer(LogicalRect rect) const
{
    const auto [x, y, width, height] = rect.value;
    return {x * display_scale_, y * display_scale_, width * display_scale_, height * display_scale_};
}

Rect Renderer::ToFramebufferRegion(LogicalRect rect) const
{
    RequireRegion(rect.value);
    const auto pixels = ToFramebuffer(rect);
    RequireRect(pixels);
    return pixels;
}

CornerRadii Renderer::ToPixelRadii(CornerRadii radii) const
{
    return {radii.top_left * display_scale_, radii.top_right * display_scale_, radii.bottom_right * display_scale_,
            radii.bottom_left * display_scale_};
}

int Renderer::ToPixelFontSize(float size) const
{
    if (!std::isfinite(size) || size <= 0.0f) throw FontUsageError("Font size must be finite and positive");

    const double rounded = std::floor(double(size) * display_scale_ + 0.5);

    if (rounded < 1.0 || rounded > 16384.0) throw FontUsageError("Font size must round to 1..16384 pixels");

    return static_cast<int>(rounded);
}

Rect Renderer::SnapUntransformedRect(Rect rect) const
{
    if (!transform_stack_.empty()) return rect;

    float left = floorf(rect.x + 0.5f);
    float top = floorf(rect.y + 0.5f);
    float right = floorf(rect.x + rect.w + 0.5f);
    float bottom = floorf(rect.y + rect.h + 0.5f);

    if (right < left) right = left;

    if (bottom < top) bottom = top;

    return Rect{left, top, right - left, bottom - top};
}

void Renderer::SetDisplayScale(float display_scale)
{
    RequireIdle("SetDisplayScale");

    if (!std::isfinite(display_scale) || display_scale <= 0) throw UsageError("Display scale must be finite and positive");

    if (display_scale != display_scale_) backend_.InvalidateCanvas();

    display_scale_ = display_scale;
}

static Transform2D ToPixelTransform(const Transform2D& transform, float scale)
{
    RequireTransform(transform);
    // Both coordinate spaces use the same uniform scale, so only the translation components with length units need conversion.
    auto result = transform;
    result.tx = ToTransformFloat(double(transform.tx) * scale);
    result.ty = ToTransformFloat(double(transform.ty) * scale);
    return result;
}

void Renderer::PushTransform(const Transform2D& transform)
{
    RequireActiveFrame();
    PushPixelTransform(ToPixelTransform(transform, display_scale_));
}

void Renderer::PushPixelTransform(const Transform2D& transform)
{
    const auto next = transform_ * transform;
    transform_stack_.push_back(transform_);
    transform_ = next;
    SyncListState();
}

void Renderer::PopTransform()
{
    RequireActiveFrame();
    PopPixelTransform();
}

void Renderer::PopPixelTransform()
{
    if (transform_stack_.empty()) throw UsageError("PopTransform called without PushTransform");

    transform_ = transform_stack_.back();
    transform_stack_.pop_back();
    SyncListState();
}

void Renderer::ResetTransform()
{
    RequireActiveFrame();
    ResetPixelTransform();
}

void Renderer::ResetPixelTransform()
{
    ClearTransforms();
    SyncListState();
}

Transform2D Renderer::GetTransform() const
{
    RequireActiveFrame();
    auto result = transform_;
    result.tx = ToTransformFloat(double(result.tx) / display_scale_);
    result.ty = ToTransformFloat(double(result.ty) / display_scale_);
    return result;
}

void Window::SetScissor(Rect rect)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordScissor(FramebufferRect{renderer.ToFramebufferRegion(LogicalRect{rect})});
}

void Renderer::ClearScissor()
{
    RequireActiveFrame();
    frame_scissor_ = frame_region_;
    SyncListState();
}

void Renderer::PushScissor(LogicalRect input)
{
    RequireActiveFrame();
    const Rect rect = ToFramebufferRegion(input);
    const Rect current = ToRect(frame_scissor_);
    scissor_stack_.push_back(current);
    RecordScissor(FramebufferRect{IntersectRects(rect, current)});
}

void Renderer::PopScissor()
{
    RequireActiveFrame();

    if (scissor_stack_.empty()) throw UsageError("PopScissor called without a matching PushScissor");

    const Rect previous = scissor_stack_.back();
    scissor_stack_.pop_back();
    RecordScissor(FramebufferRect{previous});
}

void Renderer::RecordScissor(FramebufferRect input)
{
    RequireActiveFrame();
    RequireRect(input.value);
    frame_scissor_ = IntersectRegions(ToClippedPixelRegion(input, frame_size_), frame_region_);
    SyncListState();
}

void Renderer::RecordClear(Rect rect)
{
    RequireActiveFrame();
    RequireRect(rect);

    list_.Clear(IntersectRegions(ToClippedPixelRegion(FramebufferRect{rect}, frame_size_), frame_region_));
}

void Window::ClearRect(Rect rect)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordClear, renderer.ToFramebufferRegion(LogicalRect{rect}));
}

void Window::DrawRect(Rect rect, Color fill, Color border, float thickness)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordRect, renderer.ToFramebuffer(LogicalRect{rect}), CornerRadii{}, fill, border,
                           thickness * renderer.display_scale_, true);
}

void Window::DrawCircle(Point center, float radius, Color color)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordCircle, LogicalPoint{center}, radius, color, std::optional<float>{});
}

void Window::DrawCircleOutline(Point center, float radius, Color color, float thickness)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordCircle, LogicalPoint{center}, radius, color, std::optional{thickness});
}

void Window::DrawTriangle(Point a, Point b, Point c, Color color)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordTriangle, renderer.ToFramebuffer(LogicalPoint{a}), renderer.ToFramebuffer(LogicalPoint{b}),
                           renderer.ToFramebuffer(LogicalPoint{c}), color);
}

void Window::DrawShadow(Rect rect, float radius, Color color, float spread)
{
    DrawShadow(rect, {radius, radius, radius, radius}, color, spread);
}

void Window::DrawShadow(Rect rect, CornerRadii radii, Color color, float spread)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordShadow, renderer.ToFramebuffer(LogicalRect{rect}), renderer.ToPixelRadii(radii), color,
                           spread * renderer.display_scale_);
}

void Window::DrawRoundedRect(Rect rect, float radius, Color fill, Color border, float thickness)
{
    DrawRoundedRect(rect, {radius, radius, radius, radius}, fill, border, thickness);
}

void Window::DrawRoundedRect(Rect rect, CornerRadii radii, Color fill, Color border, float thickness)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordRect, renderer.ToFramebuffer(LogicalRect{rect}), renderer.ToPixelRadii(radii), fill, border,
                           thickness * renderer.display_scale_, true);
}

void Window::DrawRoundedOutline(Rect rect, float radius, Color color, float thickness)
{
    DrawRoundedOutline(rect, {radius, radius, radius, radius}, color, thickness);
}

void Window::DrawRoundedOutline(Rect rect, CornerRadii radii, Color color, float thickness)
{
    DrawRoundedRect(rect, radii, {}, color, thickness);
}

void Window::DrawLine(Point from, Point to, Color color, float thickness)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordLine, renderer.ToFramebuffer(LogicalPoint{from}), renderer.ToFramebuffer(LogicalPoint{to}), color,
                           thickness * renderer.display_scale_);
}

void Renderer::RecordCircle(LogicalPoint center, float radius, Color color, std::optional<float> thickness)
{
    RequireFinite(radius);
    const float width = thickness.value_or(0.0f);
    RequireFinite(width);

    if (radius < 0 || width < 0) throw UsageError("Circle radius and thickness must be non-negative");

    const auto point = ToFramebuffer(center);
    const float pixel_radius = radius * display_scale_;
    const Rect rect{point.x - pixel_radius, point.y - pixel_radius, pixel_radius * 2, pixel_radius * 2};
    const CornerRadii radii{pixel_radius, pixel_radius, pixel_radius, pixel_radius};
    const float pixel_width = width * display_scale_;
    RequireFinite(pixel_width);

    if (thickness && width == 0.0f)
    {
        RequireRect(rect);
        RequireColor(color);
        return;
    }
    if (!thickness || width >= radius) RecordRect(rect, radii, color, {}, 0.0f, false);

    else RecordRect(rect, radii, {}, color, pixel_width, false);
}

void Renderer::RecordRect(Rect input, CornerRadii radii, Color fill, Color border, float border_width, bool snap_to_pixels)
{
    RequireActiveFrame();
    RequireRect(input);
    RequireColor(fill);
    RequireColor(border);
    RequireFinite(border_width);
    RequireRadii(radii);

    if (input.w <= 0.0f || input.h <= 0.0f || (fill.a <= 0.0f && border.a <= 0.0f)) return;

    Rect rect = input;

    if (snap_to_pixels) rect = SnapUntransformedRect(input);

    if (rect.w <= 0.0f || rect.h <= 0.0f) return;

    ClampRadii(rect, radii);
    border_width = std::clamp(border_width, 0.0f, GetMaxCornerRadius(rect));
    SyncListState();
    list_.DrawRect(rect, radii, fill, border, border_width);
}

void Renderer::RecordShadow(Rect input, CornerRadii radii, Color color, float spread)
{
    RequireActiveFrame();
    RequireRect(input);
    RequireColor(color);
    RequireFinite(spread);
    RequireRadii(radii);

    if (input.w <= 0.0f || input.h <= 0.0f || spread <= 0.0f || color.a <= 0.0f) return;

    const Rect rect = SnapUntransformedRect(input);

    if (rect.w <= 0.0f || rect.h <= 0.0f) return;

    ClampRadii(rect, radii);
    SyncListState();
    list_.DrawShadow(rect, radii, color, spread);
}

void Renderer::RecordTriangle(Point first, Point second, Point third, Color color)
{
    RequireActiveFrame();
    for (const auto point : {first, second, third})
    {
        RequirePoint(point);
    }
    RequireColor(color);

    const double cross = (double(second.x) - first.x) * (double(third.y) - first.y) - (double(second.y) - first.y) * (double(third.x) - first.x);

    if (cross == 0 || color.a <= 0) return;

    auto coverage = BuildTriangleCoverage({first, second, third}, transform_, frame_size_, frame_scissor_);

    if (coverage.empty()) return;

    SyncListState();
    list_.DrawMesh(std::move(coverage), color);
}

void Renderer::RecordLine(Point from, Point to, Color color, float thickness)
{
    RequireActiveFrame();
    RequirePoint(from);
    RequirePoint(to);
    RequireFinite(thickness);
    RequireColor(color);

    if (thickness <= 0.0f || color.a <= 0.0f) return;

    SyncListState();
    list_.DrawLine(from, to, color, thickness);
}

void Window::DrawText(Rect rect, std::string_view text, Color color, float font_size, TextAlign align, float line_spacing)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordText, renderer.ToFramebuffer(LogicalRect{rect}), text, color, font_size, align, line_spacing);
}

static float SumLineMetrics(LineMetrics metrics)
{
    return metrics.ascent + metrics.descent + metrics.line_gap;
}

void Renderer::RecordText(Rect alignment_rect, std::string_view text, Color color, float font_size, TextAlign align, float line_spacing)
{
    const int pixel_size = ToPixelFontSize(font_size);
    RequireRect(alignment_rect);
    RequireColor(color);
    RequireFinite(line_spacing);

    if (align != TextAlign::Left && align != TextAlign::Center && align != TextAlign::Right) throw UsageError("Invalid text alignment");

    if (line_spacing <= 0.0f) throw UsageError("Line spacing must be positive");

    if (text.empty()) return;

    // All lines must pass cache validation before recording can start.
    FontRenderer& font = GetFont();
    const auto lines = font.GetCachedLineLayouts(text, pixel_size);
    const auto metrics = font.GetLineMetrics(pixel_size);
    // Accumulate baselines in double and round each line to avoid accumulating line-spacing error.
    const double baseline_step = double(SumLineMetrics(metrics)) * line_spacing;
    double baseline_y = double(alignment_rect.y) + metrics.ascent;
    SyncListState();
    for (const auto& layout : lines)
    {
        if (layout)
        {
            float line_x = alignment_rect.x;

            if (align == TextAlign::Center) line_x = alignment_rect.GetCenterX() - layout->width * 0.5f;

            else if (align == TextAlign::Right) line_x = alignment_rect.GetRight() - layout->width;

            // The integer part positions the line; the remaining fraction combines with glyph positions to determine the horizontal phase.
            const float origin_x = std::floor(line_x);
            (void)ToPixelCoordinate(origin_x);
            const Point line_origin{origin_x, ToTransformFloat(std::round(baseline_y))};
            for (auto& run : font.BuildLineRuns(pixel_size, line_x - origin_x, *layout))
            {
                list_.DrawText(std::move(run.texture), std::move(run.vertices), color, line_origin);
            }
        }
        baseline_y += baseline_step;
    }
}

GraphicsDevice Renderer::GetGraphicsDevice() const
{
    return backend_.GetGraphicsDevice();
}

Texture Renderer::CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options)
{
    RequireIdle("CreateTexture");
    return GetGraphicsDevice().CreateTexture(size, rgba8, options);
}

void Window::DrawTexture(Rect destination, const Texture& texture, float rotation, bool nearest, Color tint)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordTexture, renderer.ToFramebuffer(LogicalRect{destination}), texture, std::nullopt, rotation, nearest,
                           tint);
}

void Window::DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation, bool nearest, Color tint)
{
    Renderer& renderer = impl_->renderer;
    renderer.RecordDrawing(&Renderer::RecordTexture, renderer.ToFramebuffer(LogicalRect{destination}), texture, std::optional<Rect>{source}, rotation,
                           nearest, tint);
}

void Renderer::RecordTexture(Rect destination, const Texture& texture, std::optional<Rect> source, float rotation, bool nearest, Color tint)
{
    RequireActiveFrame();
    RequireRect(destination);
    RequireFinite(rotation);
    RequireColor(tint);

    if (!texture.IsValid()) throw UsageError("DrawTexture requires a valid texture");

    if (!GetGraphicsDevice().CanUse(texture)) throw UsageError("Texture belongs to a different Vulkan device");

    const PixelSize texture_size = texture.GetSize();
    const float texture_width = static_cast<float>(texture_size.width);
    const float texture_height = static_cast<float>(texture_size.height);
    const Rect source_rect = source.value_or(Rect{0.0f, 0.0f, texture_width, texture_height});
    RequireRect(source_rect);

    if (destination.w <= 0.0f || destination.h <= 0.0f || source_rect.w <= 0.0f || source_rect.h <= 0.0f) return;

    if (source_rect.x < 0.0f || source_rect.y < 0.0f || source_rect.GetRight() > texture_width || source_rect.GetBottom() > texture_height)
    {
        throw UsageError("Texture source rectangle exceeds the texture");
    }

    const float u0 = source_rect.x / texture_width;
    const float v0 = source_rect.y / texture_height;
    const float u1 = source_rect.GetRight() / texture_width;
    const float v1 = source_rect.GetBottom() / texture_height;
    const auto corners = GetRectCorners(destination);
    const float center_x = destination.GetCenterX();
    const float center_y = destination.GetCenterY();
    const Transform2D rotation_matrix = Transform2D::Rotation(rotation);
    std::array<Point, 4> rotated{};
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const Point delta = rotation_matrix.ToTransformed({corners[i].x - center_x, corners[i].y - center_y});
        rotated[i] = {center_x + delta.x, center_y + delta.y};
    }

    const std::array<TextureVertex, 6> vertices{TextureVertex{rotated[0].x, rotated[0].y, u0, v0}, TextureVertex{rotated[1].x, rotated[1].y, u1, v0},
                                                TextureVertex{rotated[2].x, rotated[2].y, u1, v1}, TextureVertex{rotated[0].x, rotated[0].y, u0, v0},
                                                TextureVertex{rotated[2].x, rotated[2].y, u1, v1}, TextureVertex{rotated[3].x, rotated[3].y, u0, v1}};
    SyncListState();
    list_.DrawTexture(texture.resource_, vertices, nearest, tint);
}

void Renderer::CacheText(std::string_view text, float font_size)
{
    RequireIdle("CacheText");
    const int font_pixel_size = ToPixelFontSize(font_size);

    if (!text.empty()) GetFont().CacheText(text, font_pixel_size);
}

void Renderer::RemoveTextCache(std::string_view text, float font_size)
{
    RequireIdle("RemoveTextCache");
    const int font_pixel_size = ToPixelFontSize(font_size);

    if (auto* font = FindFont()) font->RemoveTextCache(text, font_pixel_size);
}

bool Renderer::IsFontCached(std::string_view text, float font_size)
{
    RequireIdle("IsFontCached");
    const int font_pixel_size = ToPixelFontSize(font_size);
    if (text.empty()) return true;

    auto* font = FindFont();
    return font && font->IsFontCached(text, font_pixel_size);
}

FontRenderer* Renderer::FindFont() const
{
    if (font_) return font_;

    return backend_.FindFont(font_path_, font_config_);
}

FontRenderer& Renderer::GetFont()
{
    if (!font_) font_ = &backend_.AcquireFont(font_path_, font_config_);

    return *font_;
}

float Renderer::GetTextWidth(std::string_view text, float font_size)
{
    RequireIdle("GetTextWidth");
    const int font_pixel_size = ToPixelFontSize(font_size);
    return GetFont().GetTextWidth(text, font_pixel_size) / display_scale_;
}

TextInkBounds Renderer::GetTextInkBounds(std::string_view text, float font_size)
{
    RequireIdle("GetTextInkBounds");
    const int font_pixel_size = ToPixelFontSize(font_size);
    const auto bounds = GetFont().GetTextInkBounds(text, font_pixel_size);
    return {bounds.top / display_scale_, bounds.bottom / display_scale_};
}

LineMetrics Renderer::GetLineMetrics(float font_size)
{
    RequireIdle("GetLineMetrics");
    const int font_pixel_size = ToPixelFontSize(font_size);
    const auto metrics = GetFont().GetLineMetrics(font_pixel_size);
    return {metrics.ascent / display_scale_, metrics.descent / display_scale_, metrics.line_gap / display_scale_};
}

float Renderer::GetLineHeight(float font_size)
{
    RequireIdle("GetLineHeight");
    const int font_pixel_size = ToPixelFontSize(font_size);
    return SumLineMetrics(GetFont().GetLineMetrics(font_pixel_size)) / display_scale_;
}

}
