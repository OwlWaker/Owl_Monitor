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
}
