#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include "geometry.hpp"

namespace vk_window_lib
{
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

FramebufferRect::FramebufferRect(Rect rect) : rect_(rect)
{
    RequireRect(rect_);
}

static int ClipPixel(double coordinate, int extent)
{
    return static_cast<int>(std::clamp(std::floor(coordinate + 0.5), 0.0, static_cast<double>(extent)));
}

PixelRegion ToClippedPixelRegion(FramebufferRect input, PixelSize target)
{
    const Rect rect = input.Get();
    // Rounds shared edges with the same rule so adjacent regions still meet exactly on pixels.
    const int left = ClipPixel(rect.x, target.width);
    const int top = ClipPixel(rect.y, target.height);
    const int right = ClipPixel(double(rect.x) + rect.w, target.width);
    const int bottom = ClipPixel(double(rect.y) + rect.h, target.height);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

bool PixelRegionFits(PixelRegion region, PixelSize target) noexcept
{
    return region.x >= 0 && region.y >= 0 && region.width > 0 && region.height > 0 && region.x <= target.width && region.y <= target.height &&
           region.width <= target.width - region.x && region.height <= target.height - region.y;
}

Point::Point(float x, float y) : x(x), y(y) {}

Point Point::operator+(Point o) const
{
    return {x + o.x, y + o.y};
}

Rect::Rect(float x, float y, float w, float h) : x(x), y(y), w(w), h(h) {}

Rect Rect::FromSize(float w, float h)
{
    return Rect{0.0f, 0.0f, w, h};
}

Point Rect::GetTopLeft() const
{
    return {x, y};
}

float Rect::GetRight() const
{
    return x + w;
}

float Rect::GetBottom() const
{
    return y + h;
}

float Rect::GetCenterX() const
{
    return x + w * 0.5f;
}

float Rect::GetCenterY() const
{
    return y + h * 0.5f;
}

bool Rect::Contains(float px, float py) const
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

FramebufferPoint ToFramebufferCursor(LogicalPoint point, Size logical_size, PixelSize pixel_size)
{
    float x = 0.0f;
    float y = 0.0f;

    if (logical_size.width > 0) x = point.value.x * static_cast<float>(pixel_size.width) / logical_size.width;

    if (logical_size.height > 0) y = point.value.y * static_cast<float>(pixel_size.height) / logical_size.height;

    return FramebufferPoint{{x, y}};
}
}
