#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <type_traits>
#include <variant>
#include <vector>

#include "geometry.hpp"

namespace vk_window_lib
{
struct VulkanTexture;

/** @brief A text vertex. The position is relative to the line origin before recording and converted to target pixels during recording.
 * Texture coordinates are always normalized. */
struct TextureVertex
{
    /** @brief Horizontal coordinate in the framebuffer. */
    float x;
    /** @brief Vertical coordinate in the framebuffer. */
    float y;
    /** @brief Normalized horizontal texture coordinate. */
    float u;
    /** @brief Normalized vertical texture coordinate. */
    float v;
};

/** @brief Coverage mesh vertex already in target pixel space. */
struct CoverageVertex
{
    /** @brief Horizontal coordinate in the framebuffer. */
    float x;
    /** @brief Vertical coordinate in the framebuffer. */
    float y;
    /** @brief Fraction of this pixel segment covered by the primitive, in [0, 1]. */
    float coverage;
};

static_assert(std::is_standard_layout_v<TextureVertex> && sizeof(TextureVertex) == 4 * sizeof(float));
static_assert(std::is_standard_layout_v<CoverageVertex> && sizeof(CoverageVertex) == 3 * sizeof(float));
static_assert(std::is_trivially_copyable_v<TextureVertex> && std::is_trivially_copyable_v<CoverageVertex>);
static_assert(offsetof(TextureVertex, v) == 3 * sizeof(float));
static_assert(offsetof(TextureVertex, u) == 2 * sizeof(float));
static_assert(offsetof(CoverageVertex, coverage) == 2 * sizeof(float));

/** @brief Carries local coordinates for distance evaluation and target coordinates for rasterization. */
struct ShapeVertex
{
    float local_x;
    float local_y;
    float screen_x;
    float screen_y;
};

static_assert(std::is_standard_layout_v<ShapeVertex> && sizeof(ShapeVertex) == 4 * sizeof(float));

/** @brief RGB is decoded to linear space. Premultiplication with opacity and coverage happens at rasterization time. */
struct LinearColor
{
    float r;
    float g;
    float b;
    float a;
};

struct ClearCommand
{
    PixelRegion region;
};

struct RectCommand
{
    std::array<ShapeVertex, 4> corners;
    Rect rect;
    CornerRadii radii;
    LinearColor color;
    LinearColor border;
    float border_width;
};

struct ShadowCommand
{
    std::array<ShapeVertex, 4> corners;
    Rect rect;
    CornerRadii radii;
    LinearColor color;
    float spread;
};

struct LineCommand
{
    std::array<ShapeVertex, 4> corners;
    Point from;
    Point to;
    LinearColor color;
    float thickness;
};

struct TextCommand
{
    std::shared_ptr<VulkanTexture> texture;
    std::vector<TextureVertex> vertices;
    LinearColor color;
};

struct MeshCommand
{
    std::vector<CoverageVertex> vertices;
    LinearColor color;
};

struct TextureCommand
{
    std::shared_ptr<VulkanTexture> texture;
    std::array<TextureVertex, 6> vertices;
    LinearColor tint;
    bool nearest;
};

/** @brief Holds one operation with the target-pixel clipping captured during recording. */
struct DrawCommand
{
    PixelRegion scissor;
    std::variant<ClearCommand, RectCommand, ShadowCommand, LineCommand, TextCommand, MeshCommand, TextureCommand> payload;
};

/** @brief Holds the commands of one frame in recording order for sequential execution by the backend. */
class DrawList
{
  public:
    /** @brief Appends a transparent clear in target pixels; empty regions produce no command. */
    void Clear(PixelRegion region);
    /** @brief Records a geometrically validated local-pixel rectangle with an optional stroke. */
    void DrawRect(Rect rect, CornerRadii radii, Color fill, Color border, float border_width, const Transform2D& transform, PixelRegion scissor);
    /** @brief Records an outward shadow for a local-pixel rectangle. */
    void DrawShadow(Rect rect, CornerRadii radii, Color color, float spread, const Transform2D& transform, PixelRegion scissor);
    /** @brief Records a round-capped line segment in local pixel space. */
    void DrawLine(Point from, Point to, Color color, float thickness, const Transform2D& transform, PixelRegion scissor);
    /** @brief Positions and transforms text vertices into target pixels, then records the atlas page and its vertices. */
    void DrawText(std::shared_ptr<VulkanTexture> texture, std::vector<TextureVertex> vertices, Color color, Point offset,
                  const Transform2D& transform, PixelRegion scissor);
    /** @brief Transforms a texture quad into target pixels and records the image resource. */
    void DrawTexture(std::shared_ptr<VulkanTexture> texture, std::array<TextureVertex, 6> vertices, bool nearest, Color tint,
                     const Transform2D& transform, PixelRegion scissor);
    /** @brief Takes ownership of a coverage mesh already in target pixel space. */
    void DrawMesh(std::vector<CoverageVertex> mesh, Color color, PixelRegion scissor);
    /** @brief Removes trailing commands from the given index, used to roll back a drawing call. */
    void Truncate(std::size_t size) noexcept;
    /** @brief Releases the recorded commands and the resources they hold. */
    void Reset() noexcept;

    /** @brief Borrows the current ordered command list; reacquire the view after modifying the list. */
    std::span<const DrawCommand> GetCommands() const noexcept;

  private:
    std::vector<DrawCommand> commands_;
};

}
