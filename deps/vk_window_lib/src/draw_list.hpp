#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <type_traits>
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

/** @brief Operation type that determines how a drawing command's payload is interpreted. */
enum class DrawOp
{
    Clear,
    Rect,
    Shadow,
    Line,
    Text,
    Mesh,
    Texture
};

/** @brief RGB is decoded to linear space. Premultiplication with opacity and coverage happens at rasterization time. */
struct LinearColor
{
    float r;
    float g;
    float b;
    float a;
};

/** @brief Holds a single command and the drawing state captured while recording. */
struct DrawCommand
{
    /** @brief Determines which command payload should be read. */
    DrawOp op = DrawOp::Clear;
    /** @brief Transform from local pixels to target pixels at recording time. */
    Transform2D transform{};
    /** @brief Physical pixel clipping bounds at recording time. */
    PixelRegion scissor{};
    /** @brief Clear region already limited to this frame's redraw region, ignoring the command transform and user clipping. */
    PixelRegion clear_region{};
    /** @brief Body geometry of the rectangle or shadow. */
    Rect rect{};
    /** @brief Outer bounds in local pixel space, including the antialiasing transition. */
    Rect coverage_bounds{};
    /** @brief Local pixel radii of the rectangle's four corners. */
    CornerRadii radii{};
    /** @brief Linear main color of this command. */
    LinearColor color{};
    /** @brief Linear color used for the rectangle stroke. */
    LinearColor border{};
    /** @brief Inward pixel width of the rectangle stroke. */
    float border_width = 0.0f;
    /** @brief Pixel distance the shadow extends beyond the body bounds. */
    float spread = 0.0f;
    /** @brief Line start point in local pixel space. */
    Point from{};
    /** @brief Line end point in local pixel space. */
    Point to{};
    /** @brief Full pixel width of the line segment. */
    float thickness = 0.0f;
    /** @brief Image resource referenced and kept alive by a text or texture command. */
    std::shared_ptr<VulkanTexture> texture;
    /** @brief Positioned and transformed text quad vertices. */
    std::vector<TextureVertex> text_vertices;
    /** @brief Positioned and transformed texture quad vertices. */
    std::array<TextureVertex, 6> texture_quad{};
    /** @brief Whether the texture command uses nearest-neighbor sampling. */
    bool nearest = false;
    /** @brief Linear tint multiplied with the texture's straight color. */
    LinearColor tint{1.0f, 1.0f, 1.0f, 1.0f};
    /** @brief Triangle coverage mesh using target pixel coordinates directly. */
    std::vector<CoverageVertex> mesh;
};

/** @brief Holds the commands of one frame in recording order for sequential execution by the backend. */
class DrawList
{
  public:
    /** @brief Sets the transform and target-pixel clipping captured by subsequent commands. */
    void SetState(const Transform2D& transform, PixelRegion scissor) noexcept;
    /** @brief Appends a transparent clear in target pixels; empty regions produce no command. */
    void Clear(PixelRegion region);
    /** @brief Records a geometrically validated local-pixel rectangle with an optional stroke. */
    void DrawRect(Rect rect, CornerRadii radii, Color fill, Color border, float border_width);
    /** @brief Records an outward shadow for a local-pixel rectangle. */
    void DrawShadow(Rect rect, CornerRadii radii, Color color, float spread);
    /** @brief Records a round-capped line segment in local pixel space. */
    void DrawLine(Point from, Point to, Color color, float thickness);
    /** @brief Positions and transforms text vertices into target pixels, then records the atlas page and its vertices. */
    void DrawText(std::shared_ptr<VulkanTexture> texture, std::vector<TextureVertex> vertices, Color color, Point offset);
    /** @brief Transforms a texture quad into target pixels and records the image resource. */
    void DrawTexture(std::shared_ptr<VulkanTexture> texture, std::array<TextureVertex, 6> vertices, bool nearest, Color tint = {1, 1, 1, 1});
    /** @brief Takes ownership of a coverage mesh already in target pixel space. */
    void DrawMesh(std::vector<CoverageVertex> mesh, Color color);
    /** @brief Removes trailing commands from the given index, used to roll back a drawing call. */
    void Truncate(std::size_t size) noexcept;
    /** @brief Releases the recorded commands and the resources they hold. */
    void Reset() noexcept;

    /** @brief Borrows the current ordered command list; reacquire the view after modifying the list. */
    std::span<const DrawCommand> GetCommands() const noexcept;

  private:
    /** @brief Appends a command of the given kind and snapshots the current drawing state. */
    DrawCommand& Push(DrawOp op);
    /** @brief Appends a shape command after validating the outer geometry including the antialiasing margin. */
    DrawCommand& PushShape(DrawOp op, double left, double top, double right, double bottom, double padding);

    std::vector<DrawCommand> commands_;
    Transform2D transform_{};
    PixelRegion scissor_{};
};

}
