#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "draw_list.hpp"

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

void DrawList::Clear(PixelRegion region)
{
    if (region.width > 0 && region.height > 0) commands_.push_back({{}, ClearCommand{region}});
}

static double GetCoveragePadding(const Transform2D& transform)
{
    if (transform.IsIdentity()) return 1.0;

    Transform2D inverse;

    if (!transform.TryInvert(inverse)) return 1.0;

    // Converts one target pixel of antialiasing padding into the primitive's local space using the inverse transform.
    return std::max(std::abs(double(inverse.m00)) + std::abs(double(inverse.m01)), std::abs(double(inverse.m10)) + std::abs(double(inverse.m11)));
}

static std::array<ShapeVertex, 4> GetCoverageVertices(const Transform2D& transform, double left, double top, double right, double bottom,
                                                      double padding)
{
    const Rect bounds{ToTransformFloat(left - padding), ToTransformFloat(top - padding), ToTransformFloat(right - left + 2 * padding),
                      ToTransformFloat(bottom - top + 2 * padding)};
    const auto corners = GetRectCorners(bounds);
    std::array<ShapeVertex, 4> vertices;
    // Convert and validate the expanded geometry before recording the command.
    for (std::size_t index = 0; index < corners.size(); ++index)
    {
        const Point local = corners[index];
        const Point screen = transform.ToTransformed(local);
        vertices[index] = {local.x, local.y, screen.x, screen.y};
    }
    return vertices;
}

void DrawList::DrawRect(Rect rect, CornerRadii radii, Color fill, Color border, float border_width, const Transform2D& transform, PixelRegion scissor)
{
    const auto corners = GetCoverageVertices(transform, rect.x, rect.y, rect.GetRight(), rect.GetBottom(), GetCoveragePadding(transform));
    commands_.push_back({scissor, RectCommand{corners, rect, radii, ToLinearColor(fill), ToLinearColor(border), border_width}});
}

void DrawList::DrawShadow(Rect rect, CornerRadii radii, Color color, float spread, const Transform2D& transform, PixelRegion scissor)
{
    const auto corners = GetCoverageVertices(transform, rect.x, rect.y, rect.GetRight(), rect.GetBottom(), spread);
    commands_.push_back({scissor, ShadowCommand{corners, rect, radii, ToLinearColor(color), spread}});
}

void DrawList::DrawLine(Point from, Point to, Color color, float thickness, const Transform2D& transform, PixelRegion scissor)
{
    const double padding = thickness * 0.5 + GetCoveragePadding(transform);
    const auto corners =
        GetCoverageVertices(transform, std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y), padding);
    commands_.push_back({scissor, LineCommand{corners, from, to, ToLinearColor(color), thickness}});
}

void DrawList::DrawText(std::shared_ptr<VulkanTexture> texture, std::vector<TextureVertex> vertices, Color color, Point offset,
                        const Transform2D& transform, PixelRegion scissor)
{
    if (vertices.empty()) return;

    if (!transform.IsIdentity() || offset.x != 0 || offset.y != 0)
    {
        for (auto& vertex : vertices)
        {
            const Point point = transform.ToTransformed({vertex.x + offset.x, vertex.y + offset.y});
            vertex.x = point.x;
            vertex.y = point.y;
        }
    }
    commands_.push_back({scissor, TextCommand{std::move(texture), std::move(vertices), ToLinearColor(color)}});
}

void DrawList::DrawTexture(std::shared_ptr<VulkanTexture> texture, std::array<TextureVertex, 6> vertices, bool nearest, Color tint,
                           const Transform2D& transform, PixelRegion scissor)
{
    if (!texture) return;

    if (!transform.IsIdentity())
    {
        for (auto& vertex : vertices)
        {
            const Point point = transform.ToTransformed({vertex.x, vertex.y});
            vertex.x = point.x;
            vertex.y = point.y;
        }
    }
    commands_.push_back({scissor, TextureCommand{std::move(texture), vertices, ToLinearColor(tint), nearest}});
}

void DrawList::DrawMesh(std::vector<CoverageVertex> mesh, Color color, PixelRegion scissor)
{
    commands_.push_back({scissor, MeshCommand{std::move(mesh), ToLinearColor(color)}});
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
}
