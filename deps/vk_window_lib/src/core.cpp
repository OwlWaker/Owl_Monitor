#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "draw_list.hpp"
#include "input.hpp"

namespace vk_window_lib
{

/** @brief Decodes an sRGB channel to a linear value; the color's opacity is kept separately. */
static float ToLinearChannel(float value)
{
    if (value <= 0.04045f) return value / 12.92f;

    return std::pow((value + 0.055f) / 1.055f, 2.4f);
}

static LinearColor ToLinearColor(Color color)
{
    return {ToLinearChannel(color.r), ToLinearChannel(color.g), ToLinearChannel(color.b), color.a};
}

void DrawList::SetState(const Transform2D& transform, PixelRegion scissor) noexcept
{
    transform_ = transform;
    scissor_ = scissor;
}

DrawCommand& DrawList::Push(DrawOp op)
{
    DrawCommand& command = commands_.emplace_back();
    command.op = op;
    command.transform = transform_;
    command.scissor = scissor_;
    return command;
}

void DrawList::Clear(PixelRegion region)
{
    if (region.width > 0 && region.height > 0) Push(DrawOp::Clear).clear_region = region;
}

static double GetCoveragePadding(const Transform2D& transform)
{
    if (transform.IsIdentity()) return 1.0;

    Transform2D inverse;

    if (!transform.TryInvert(inverse)) return 1.0;

    // Converts one target pixel of antialiasing padding into the primitive's local space using the inverse transform.
    return std::max(std::abs(double(inverse.m00)) + std::abs(double(inverse.m01)), std::abs(double(inverse.m10)) + std::abs(double(inverse.m11)));
}

DrawCommand& DrawList::PushShape(DrawOp op, double left, double top, double right, double bottom, double padding)
{
    const Rect bounds{ToTransformFloat(left - padding), ToTransformFloat(top - padding), ToTransformFloat(right - left + 2 * padding),
                      ToTransformFloat(bottom - top + 2 * padding)};
    // Validates the four corners of the outer bounds before writing the command, preventing unrepresentable vertices at submit time.
    for (const auto corner : GetRectCorners(bounds))
    {
        (void)transform_.ToTransformed(corner);
    }
    auto& command = Push(op);
    command.coverage_bounds = bounds;
    return command;
}

void DrawList::DrawRect(Rect rect, CornerRadii radii, Color fill, Color border, float border_width)
{
    DrawCommand& command = PushShape(DrawOp::Rect, rect.x, rect.y, rect.GetRight(), rect.GetBottom(), GetCoveragePadding(transform_));
    command.rect = rect;
    command.radii = radii;
    command.color = ToLinearColor(fill);
    command.border = ToLinearColor(border);
    command.border_width = border_width;
}

void DrawList::DrawShadow(Rect rect, CornerRadii radii, Color color, float spread)
{
    DrawCommand& command = PushShape(DrawOp::Shadow, rect.x, rect.y, rect.GetRight(), rect.GetBottom(), spread);
    command.rect = rect;
    command.radii = radii;
    command.color = ToLinearColor(color);
    command.spread = spread;
}

void DrawList::DrawLine(Point from, Point to, Color color, float thickness)
{
    const double padding = thickness * 0.5 + GetCoveragePadding(transform_);
    DrawCommand& command =
        PushShape(DrawOp::Line, std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y), padding);
    command.from = from;
    command.to = to;
    command.color = ToLinearColor(color);
    command.thickness = thickness;
}

void DrawList::DrawText(std::shared_ptr<VulkanTexture> texture, std::vector<TextureVertex> vertices, Color color, Point offset)
{
    if (vertices.empty()) return;

    if (!transform_.IsIdentity() || offset.x != 0 || offset.y != 0)
    {
        for (auto& vertex : vertices)
        {
            const Point point = transform_.ToTransformed({vertex.x + offset.x, vertex.y + offset.y});
            vertex.x = point.x;
            vertex.y = point.y;
        }
    }
    DrawCommand& command = Push(DrawOp::Text);
    command.texture = std::move(texture);
    command.text_vertices = std::move(vertices);
    command.color = ToLinearColor(color);
}

void DrawList::DrawTexture(std::shared_ptr<VulkanTexture> texture, std::array<TextureVertex, 6> vertices, bool nearest, Color tint)
{
    if (!texture) return;

    if (!transform_.IsIdentity())
    {
        for (auto& vertex : vertices)
        {
            const Point point = transform_.ToTransformed({vertex.x, vertex.y});
            vertex.x = point.x;
            vertex.y = point.y;
        }
    }
    DrawCommand& command = Push(DrawOp::Texture);
    command.texture = std::move(texture);
    command.texture_quad = vertices;
    command.nearest = nearest;
    command.tint = ToLinearColor(tint);
}

void DrawList::DrawMesh(std::vector<CoverageVertex> mesh, Color color)
{
    DrawCommand& command = Push(DrawOp::Mesh);
    command.mesh = std::move(mesh);
    command.color = ToLinearColor(color);
}

void DrawList::Reset() noexcept
{
    commands_.clear();
}

void DrawList::Truncate(std::size_t size) noexcept
{
    while (commands_.size() > size)
    {
        commands_.pop_back();
    }
}

std::span<const DrawCommand> DrawList::GetCommands() const noexcept
{
    return commands_;
}

std::array<Point, 4> GetRectCorners(Rect rect)
{
    const float right = rect.GetRight();
    const float bottom = rect.GetBottom();
    return {{{rect.x, rect.y}, {right, rect.y}, {right, bottom}, {rect.x, bottom}}};
}

void RequireFinite(float value)
{
    if (!std::isfinite(value)) throw UsageError("Drawing parameters must be finite");
}

void RequirePoint(Point point)
{
    RequireFinite(point.x);
    RequireFinite(point.y);
}

void RequireRadii(CornerRadii radii)
{
    RequireFinite(radii.top_left);
    RequireFinite(radii.top_right);
    RequireFinite(radii.bottom_right);
    RequireFinite(radii.bottom_left);
}

void RequireRect(Rect rect)
{
    RequireFinite(rect.x);
    RequireFinite(rect.y);
    RequireFinite(rect.w);
    RequireFinite(rect.h);
    RequireFinite(rect.x + rect.w);
    RequireFinite(rect.y + rect.h);
}

void RequireRegion(Rect rect)
{
    RequireRect(rect);

    if (rect.w < 0 || rect.h < 0) throw UsageError("Drawing regions require non-negative size");
}

void RequireColor(Color color)
{
    RequireFinite(color.r);
    RequireFinite(color.g);
    RequireFinite(color.b);
    RequireFinite(color.a);
}

float ToTransformFloat(double value)
{
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
    {
        throw UsageError("Transformed coordinates are not representable");
    }
    return static_cast<float>(value);
}

void RequireTransform(const Transform2D& transform)
{
    for (const float value : {transform.m00, transform.m01, transform.m10, transform.m11, transform.tx, transform.ty})
    {
        RequireFinite(value);
    }
}

bool Transform2D::IsIdentity() const noexcept
{
    return m00 == 1 && m01 == 0 && m10 == 0 && m11 == 1 && tx == 0 && ty == 0;
}

bool Transform2D::TryInvert(Transform2D& inverse) const noexcept
{
    for (const float value : {m00, m01, m10, m11, tx, ty})
    {
        if (!std::isfinite(value)) return false;
    }
    const double determinant = double(m00) * m11 - double(m01) * m10;

    if (determinant == 0) return false;

    const std::array<double, 6> values{m11 / determinant,
                                       -m01 / determinant,
                                       -m10 / determinant,
                                       m00 / determinant,
                                       (double(m01) * ty - double(m11) * tx) / determinant,
                                       (double(m10) * tx - double(m00) * ty) / determinant};
    for (const double value : values)
    {
        if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) return false;
    }
    inverse = {float(values[0]), float(values[1]), float(values[2]), float(values[3]), float(values[4]), float(values[5])};
    return true;
}

static Point ToTransformedPoint(const Transform2D& transform, Point point)
{
    RequireTransform(transform);
    RequirePoint(point);
    return {ToTransformFloat(double(transform.m00) * point.x + double(transform.m01) * point.y + transform.tx),
            ToTransformFloat(double(transform.m10) * point.x + double(transform.m11) * point.y + transform.ty)};
}

Point Transform2D::ToTransformed(Point point) const
{
    return ToTransformedPoint(*this, point);
}

Transform2D Transform2D::Translation(float x, float y)
{
    RequirePoint({x, y});
    return {.tx = x, .ty = y};
}

Transform2D Transform2D::Rotation(float degrees)
{
    RequireFinite(degrees);
    const double angle = std::remainder(double(degrees), 360.0) * std::numbers::pi / 180;
    const float cosine = static_cast<float>(std::cos(angle));
    const float sine = static_cast<float>(std::sin(angle));
    return {cosine, -sine, sine, cosine, 0, 0};
}

Transform2D Transform2D::Scale(float x, float y)
{
    RequirePoint({x, y});
    return {.m00 = x, .m11 = y};
}

Transform2D Transform2D::operator*(const Transform2D& other) const
{
    RequireTransform(*this);
    RequireTransform(other);
    return {ToTransformFloat(double(m00) * other.m00 + double(m01) * other.m10),
            ToTransformFloat(double(m00) * other.m01 + double(m01) * other.m11),
            ToTransformFloat(double(m10) * other.m00 + double(m11) * other.m10),
            ToTransformFloat(double(m10) * other.m01 + double(m11) * other.m11),
            ToTransformFloat(double(m00) * other.tx + double(m01) * other.ty + tx),
            ToTransformFloat(double(m10) * other.tx + double(m11) * other.ty + ty)};
}

int ToPixelCoordinate(double coordinate)
{
    if (!std::isfinite(coordinate) || coordinate < std::numeric_limits<int>::min() || coordinate > std::numeric_limits<int>::max())
    {
        throw UsageError("Text coordinate exceeds the integer pixel range");
    }
    return static_cast<int>(coordinate);
}

static int ClipPixel(double coordinate, int extent)
{
    return static_cast<int>(std::clamp(std::floor(coordinate + 0.5), 0.0, static_cast<double>(extent)));
}

PixelRegion ToClippedPixelRegion(FramebufferRect input, PixelSize target)
{
    const Rect rect = input.value;
    RequireRect(rect);
    // Rounds shared edges with the same rule so adjacent regions still meet exactly on pixels.
    const int left = ClipPixel(rect.x, target.width);
    const int top = ClipPixel(rect.y, target.height);
    const int right = ClipPixel(double(rect.x) + rect.w, target.width);
    const int bottom = ClipPixel(double(rect.y) + rect.h, target.height);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

static void ApplyButtonEdges(ButtonState& state, bool press, bool release)
{
    if (press)
    {
        state.down = true;
        state.pressed = true;
    }
    if (release && state.down)
    {
        state.down = false;
        state.released = true;
    }
}

template <std::size_t N> static void ClearButtonEdges(std::array<ButtonState, N>& states)
{
    for (auto& state : states)
    {
        state.pressed = false;
        state.released = false;
    }
}

template <class States, class Enum> static decltype(auto) GetCheckedInputState(States& states, Enum value)
{
    const auto index = static_cast<std::size_t>(value);

    if (index >= states.size()) throw UsageError("Invalid input identifier");

    return states[index];
}

FramebufferPoint ToFramebufferCursor(LogicalPoint point, Size logical_size, PixelSize pixel_size)
{
    float x = 0.0f;
    float y = 0.0f;

    if (logical_size.width > 0) x = point.value.x * static_cast<float>(pixel_size.width) / logical_size.width;

    if (logical_size.height > 0) y = point.value.y * static_cast<float>(pixel_size.height) / logical_size.height;

    return FramebufferPoint{{x, y}};
}

void InputState::RecordKey(Key key, bool press, bool release)
{
    ApplyButtonEdges(GetCheckedInputState(pending_.keys, key), press, release);
}

void InputState::RecordMouseButton(MouseButton button, bool press, bool release)
{
    ApplyButtonEdges(GetCheckedInputState(pending_.buttons, button), press, release);
}

void InputState::RecordText(char32_t codepoint)
{
    pending_.text.push_back(codepoint);
}

void InputState::RecordScroll(Point delta)
{
    pending_.scroll.x += delta.x;
    pending_.scroll.y += delta.y;
}

void InputState::PublishSnapshot()
{
    current_.keys = pending_.keys;
    current_.buttons = pending_.buttons;
    current_.scroll = pending_.scroll;
    // Swaps the pending and published strings to reuse both storage buffers.
    current_.text.swap(pending_.text);
    ClearButtonEdges(pending_.keys);
    ClearButtonEdges(pending_.buttons);
    pending_.scroll = {};
    pending_.text.clear();
}

void InputState::ClearPendingInput()
{
    pending_.keys = {};
    pending_.buttons = {};
    pending_.scroll = {};
    pending_.text.clear();
}

std::u32string_view InputState::GetTextInput() const
{
    return current_.text;
}

Point InputState::GetScrollDelta() const
{
    return current_.scroll;
}

const ButtonState& InputState::GetKeyState(Key key) const
{
    return GetCheckedInputState(current_.keys, key);
}

const ButtonState& InputState::GetMouseButtonState(MouseButton button) const
{
    return GetCheckedInputState(current_.buttons, button);
}

}
