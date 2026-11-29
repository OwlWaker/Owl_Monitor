#include <algorithm>
#include <cmath>
#include <limits>

#include "renderer.hpp"

namespace vk_window_lib
{
/** @brief Limits the number of generated mesh vertices. Scan rows and pixel work are bounded by separate budgets. */
static constexpr std::size_t kMaxCoverageVertices = 786432;
static constexpr std::size_t kMaxCoverageWork = std::size_t{8} * 1024 * 1024;

struct CoveragePoint
{
    double x;
    double y;
};

struct CoveragePolygon
{
    std::size_t count = 0;
    // Clipped-sequence temporary polygons fit in a fixed-length buffer so inner loops need no allocation.
    std::array<CoveragePoint, 12> points{};
};

static CoveragePolygon ClipCoveragePolygon(const CoveragePolygon& source, bool horizontal, double bound, bool minimum)
{
    CoveragePolygon result;

    if (source.count == 0) return result;

    auto previous = source.points[source.count - 1];
    double previous_coordinate = previous.y;

    if (horizontal) previous_coordinate = previous.x;

    double previous_distance = previous_coordinate - bound;

    if (!minimum) previous_distance = -previous_distance;

    for (std::size_t i = 0; i < source.count; ++i)
    {
        const auto current = source.points[i];
        double current_coordinate = current.y;

        if (horizontal) current_coordinate = current.x;

        double distance = current_coordinate - bound;

        if (!minimum) distance = -distance;

        if ((distance < 0) != (previous_distance < 0))
        {
            const double t = previous_distance / (previous_distance - distance);
            auto intersection = CoveragePoint{previous.x + t * (current.x - previous.x), previous.y + t * (current.y - previous.y)};

            // Set the intersection's clip-axis coordinate to the exact bound so adjacent pixels do not produce different intersections.
            if (horizontal) intersection.x = bound;

            else intersection.y = bound;

            result.points.at(result.count++) = intersection;
        }
        if (distance >= 0) result.points.at(result.count++) = current;

        previous = current;
        previous_distance = distance;
    }
    return result;
}

static double SignedCoveragePolygonArea(const CoveragePolygon& polygon)
{
    double area = 0;
    for (std::size_t i = 1; i + 1 < polygon.count; ++i)
    {
        const auto a = polygon.points[0], b = polygon.points[i], c = polygon.points[i + 1];
        area += (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }
    return area * 0.5;
}

static double CoveragePolygonArea(const CoveragePolygon& polygon)
{
    return std::abs(SignedCoveragePolygonArea(polygon));
}

static void RequireCoverageWork(std::size_t& work)
{
    if (++work > kMaxCoverageWork) throw UsageError("Triangle coverage exceeds the rasterization work limit");
}

/** @brief Finds the interior span shared by all horizontal scanlines from the polygon's left and right monotone chains.
 * The winding determines which edge is on the left. */
static std::pair<double, double> CoverageInterior(const CoveragePolygon& polygon, bool positive_area)
{
    double left = -std::numeric_limits<double>::infinity();
    double right = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < polygon.count; ++i)
    {
        const auto a = polygon.points[i], b = polygon.points[(i + 1) % polygon.count];

        if (a.y == b.y) continue;

        if ((b.y > a.y) == positive_area) right = std::min(right, std::min(a.x, b.x));

        else left = std::max(left, std::max(a.x, b.x));
    }
    return {left, right};
}

static void AppendCoverageSpan(std::vector<CoverageVertex>& mesh, int y, int first, int last, float coverage)
{
    if (coverage <= 0 || first >= last) return;

    if (mesh.size() > kMaxCoverageVertices - 6) throw UsageError("Triangle coverage produces too many mesh vertices");

    coverage = std::min(coverage, 1.0f);
    const float x0 = float(first), x1 = float(last), y0 = float(y), y1 = float(y + 1);
    mesh.insert(mesh.end(), {{x0, y0, coverage}, {x1, y0, coverage}, {x1, y1, coverage}, {x0, y0, coverage}, {x1, y1, coverage}, {x0, y1, coverage}});
}

std::vector<CoverageVertex> BuildTriangleCoverage(std::array<Point, 3> points, const Transform2D& transform, PixelSize target, PixelRegion scissor)
{
    // Limits the target size so every integer pixel boundary used by the mesh is representable as a float.
    if (target.width < 0 || target.height < 0 || target.width > (1 << 23) || target.height > (1 << 23))
    {
        throw UsageError("Triangle coverage target exceeds the exact pixel range");
    }
    const int left = scissor.x, top = scissor.y;
    const int right = left + scissor.width, bottom = top + scissor.height;
    std::vector<CoverageVertex> mesh;
    std::size_t work = 0;

    CoveragePolygon polygon;
    for (Point point : points)
    {
        const double x = double(transform.m00) * point.x + double(transform.m01) * point.y + transform.tx;
        const double y = double(transform.m10) * point.x + double(transform.m11) * point.y + transform.ty;
        (void)ToTransformFloat(x);
        (void)ToTransformFloat(y);
        polygon.points[polygon.count++] = {x, y};
    }

    if (left >= right || top >= bottom) return {};

    // Clips away invisible regions first so integration time depends on the visible area.
    polygon = ClipCoveragePolygon(polygon, true, left, true);
    polygon = ClipCoveragePolygon(polygon, true, right, false);
    polygon = ClipCoveragePolygon(polygon, false, top, true);
    polygon = ClipCoveragePolygon(polygon, false, bottom, false);
    const double polygon_area = SignedCoveragePolygonArea(polygon);

    if (polygon.count < 3 || polygon_area == 0) return {};

    double min_y = bottom, max_y = top;
    for (std::size_t i = 0; i < polygon.count; ++i)
    {
        min_y = std::min(min_y, polygon.points[i].y);
        max_y = std::max(max_y, polygon.points[i].y);
    }
    for (int y = int(std::floor(min_y)); y < int(std::ceil(max_y)); ++y)
    {
        RequireCoverageWork(work);
        auto row = ClipCoveragePolygon(polygon, false, y, true);
        row = ClipCoveragePolygon(row, false, y + 1, false);

        if (row.count < 3) continue;

        double min_x = right, max_x = left, row_low = y + 1, row_high = y;
        for (std::size_t i = 0; i < row.count; ++i)
        {
            min_x = std::min(min_x, row.points[i].x);
            max_x = std::max(max_x, row.points[i].x);
            row_low = std::min(row_low, row.points[i].y);
            row_high = std::max(row_high, row.points[i].y);
        }
        if (row_high <= row_low) continue;

        // The shared interior span collapses into one coverage run; only the pixels on either side need area integration.
        const auto [inner_left, inner_right] = CoverageInterior(row, polygon_area > 0);
        const int first = int(std::floor(min_x)), last = int(std::ceil(max_x));
        const int full_first = int(std::ceil(inner_left)), full_last = int(std::floor(inner_right));
        for (int x = first; x < last;)
        {
            RequireCoverageWork(work);
            if (x == full_first && full_first < full_last)
            {
                AppendCoverageSpan(mesh, y, full_first, full_last, static_cast<float>(row_high - row_low));
                x = full_last;
                continue;
            }
            auto pixel = ClipCoveragePolygon(row, true, x, true);
            pixel = ClipCoveragePolygon(pixel, true, x + 1, false);
            AppendCoverageSpan(mesh, y, x, x + 1, static_cast<float>(CoveragePolygonArea(pixel)));
            ++x;
        }
    }
    return mesh;
}
}
