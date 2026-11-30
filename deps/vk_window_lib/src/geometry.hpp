#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
/** @brief Tags a logical point before the display scale is applied. */
struct LogicalPoint
{
    Point value;

    /** @brief Tags a logical point before the display scale is applied. */
    explicit constexpr LogicalPoint(Point point) : value(point) {}
};

/** @brief Tags framebuffer physical pixel coordinates. */
struct FramebufferPoint
{
    Point value;

    /** @brief Tags framebuffer physical pixel coordinates. */
    explicit constexpr FramebufferPoint(Point point) : value(point) {}
};
/** @brief Tags a logical rectangle before the display scale is applied. */
struct LogicalRect
{
    Rect value;

    /** @brief Tags a logical rectangle before the display scale is applied. */
    explicit constexpr LogicalRect(Rect rect) : value(rect) {}
};

/** @brief A framebuffer rectangle whose coordinates and edges are finite. */
class FramebufferRect
{
  public:
    explicit FramebufferRect(Rect rect);
    Rect Get() const noexcept
    {
        return rect_;
    }

  private:
    Rect rect_;
};

/** @brief Generates rectangle corners in top-left, top-right, bottom-right, bottom-left order. */
std::array<Point, 4> GetRectCorners(Rect rect);

/** @brief Validates that a value is representable as a finite float. @exception UsageError The value is NaN or infinite. */
void RequireFinite(float value);
/** @brief Validates that both point coordinates are finite. */
void RequirePoint(Point point);
/** @brief Validates that all four corner radii are finite. */
void RequireRadii(CornerRadii radii);
/** @brief Validates that the rectangle's coordinates, size and computed bounds are finite. */
void RequireRect(Rect rect);
/** @brief Validates that the region rectangle is finite with non-negative width and height. */
void RequireRegion(Rect rect);
/** @brief Validates that all four color components are finite. */
void RequireColor(Color color);
/** @brief Validates that every transform matrix component is finite. */
void RequireTransform(const Transform2D& transform);
/** @brief Validates that vertices remain representable as finite floats after applying the offset and transform. */
template <class Vertex, std::size_t Extent>
void RequireTransformedVertices(const Transform2D& transform, std::span<Vertex, Extent> vertices, Point offset = {})
{
    if (transform.IsIdentity()) return;

    for (const auto& vertex : vertices)
    {
        (void)transform.ToTransformed(Point{vertex.x + offset.x, vertex.y + offset.y});
    }
}

/** @brief Converts a coordinate to integer pixels, validating the representable range first. */
int ToPixelCoordinate(double coordinate);
/** @brief Validates the transformed value, then safely converts from double to float. */
float ToTransformFloat(double value);

/** @brief Clips a physical rectangle to the target, then rounds each edge to integer pixels. */
PixelRegion ToClippedPixelRegion(FramebufferRect rect, PixelSize target);

/** @brief Checks whether a non-empty pixel region lies entirely inside the target. */
bool PixelRegionFits(PixelRegion region, PixelSize target) noexcept;

/** @brief Converts pointer coordinates using the per-axis ratio between the framebuffer and content area sizes. */
FramebufferPoint ToFramebufferCursor(LogicalPoint point, Size logical_size, PixelSize pixel_size);

}
