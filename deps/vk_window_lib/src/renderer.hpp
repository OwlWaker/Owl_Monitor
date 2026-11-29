#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <vk_window_lib/drawing.hpp>
#include <vk_window_lib/texture.hpp>

#include "font.hpp"
#include "geometry.hpp"
#include "vulkan_context.hpp"

namespace vk_window_lib
{
/** @brief Maintains drawing state for one window and converts logical points to physical pixels during recording. */
class Renderer
{
  public:
    /** @brief Initializes the window's Vulkan backend and optionally loads the font immediately per configuration. */
    Renderer(void* native_window, bool transparent, bool vsync, const FontOptions& options, const GraphicsDevice& device);
    Renderer(const Renderer&) = delete;
    /** @brief Cancels unfinished frames before destroying the glyph atlases and backend. */
    ~Renderer();
    Renderer& operator=(const Renderer&) = delete;

    /** @brief Draws a filled circle in the active frame. The center and radius keep logical subpixel precision. */
    void DrawCircle(LogicalPoint center, float radius, Color color);
    /** @brief Strokes inward along the circumference. Zero thickness skips drawing; a thickness equal to the radius fills the circle. */
    void DrawCircleOutline(LogicalPoint center, float radius, Color color, float thickness = 1);
    /** @brief Draws an antialiased triangle using area coverage of target pixels. Collinear vertices produce no shape. */
    void DrawTriangle(LogicalPoint a, LogicalPoint b, LogicalPoint c, Color color);
    /** @brief Draws a rectangle with an optional stroke in the active frame's logical coordinates.
     * @param thickness Inward stroke width in logical points. Zero means no stroke. */
    void DrawRect(LogicalRect rect, Color fill, Color border = {}, float thickness = 0);
    /** @brief Rounds all four corners of a rectangle with the same radius. Radius and stroke width are in logical points. */
    void DrawRoundedRect(LogicalRect rect, float radius, Color fill, Color border = {}, float thickness = 0);
    /** @brief Draws a rectangle with individually specified corner radii and an optional inward stroke. */
    void DrawRoundedRect(LogicalRect rect, CornerRadii radii, Color fill, Color border = {}, float thickness = 0);
    /** @brief Draws the inner outline of a rectangle with a uniform corner radius. */
    void DrawRoundedOutline(LogicalRect rect, float radius, Color color, float thickness);
    /** @brief Draws the inner outline of a rectangle using four independent corner radii. */
    void DrawRoundedOutline(LogicalRect rect, CornerRadii radii, Color color, float thickness);
    /** @brief Draws a fading shadow outside a uniformly rounded rectangle. @param spread Logical distance the shadow extends past the body bounds. */
    void DrawShadow(LogicalRect rect, float radius, Color color, float spread);
    /** @brief Draws a fading shadow outside a rectangle with individual corner radii.
     * @param spread Logical distance the shadow extends beyond the body bounds. */
    void DrawShadow(LogicalRect rect, CornerRadii radii, Color color, float spread);
    /** @brief Draws a round-capped line segment in logical points. Coincident endpoints form a dot.
     * @param thickness Full width between the segment sides. */
    void DrawLine(LogicalPoint from, LogicalPoint to, Color color, float thickness = 1);
    /// @brief Draws UTF-8 text using pre-cached glyphs, splitting lines at newline characters.
    /// @param rect x and w define the horizontal alignment span of each line, y is the top of the first line and h is unused by layout.
    /// @param font_size Must match the logical font size used when preparing the glyphs.
    /// @param align Horizontal alignment of each line.
    /// @param line_spacing Positive ratio of adjacent baseline spacing to the line height.
    /// @exception FontUsageError Thrown before any text command is recorded when glyphs are missing from the whole text.
    void DrawText(LogicalRect rect, std::string_view text, Color color, float font_size, TextAlign align = TextAlign::Left, float line_spacing = 1);
    /** @brief Returns the shared graphics device used by this window. */
    GraphicsDevice GetGraphicsDevice() const;
    /** @brief Creates a texture on this window's shared device outside a frame. */
    Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
    /** @brief Draws a textured quad in the active frame, optionally rotated and with a selectable sampling filter. */
    void DrawTexture(LogicalRect destination, const Texture& texture, std::optional<Rect> source, float rotation, bool nearest, Color tint);
    /** @brief Replaces the current clipping region using target logical coordinates. An empty range clips out all drawing. */
    void SetScissor(LogicalRect rect);
    /** @brief Saves the current clipping region and intersects it with the given target logical rectangle. */
    void PushScissor(LogicalRect rect);
    /** @brief Restores the clipping region from before the push. @exception UsageError The clipping stack is empty. */
    void PopScissor();
    /** @brief Restores the clipping region to this frame's redraw region; pushed regions can still be restored. */
    void ClearScissor();
    /** @brief Clears the intersection of the given logical region with this frame's redraw region to transparent black.
     * The current transform and user clipping are ignored. */
    void ClearRect(LogicalRect rect);
    /** @brief Right-multiplies a local transform into the current matrix in the active frame. Translation components are in logical points. */
    void PushTransform(const Transform2D& transform);
    /** @brief Restores the transform from before the push. @exception UsageError The transform stack is empty. */
    void PopTransform();
    /** @brief Clears the transform stack and restores the identity matrix. */
    void ResetTransform();
    /** @brief Stores the current logical-point to pixel scale outside a frame. */
    void SetDisplayScale(float display_scale);
    /// @brief Prepares the codepoints, shaped glyphs and horizontal subpixel phases for a whole UTF-8 string outside a frame.
    /// @param text The complete text to draw.
    /// @param font_size Logical font size, converted to an integer pixel size at the current display scale.
    /// @exception FontUsageError The pixel size is out of range or the font lacks required glyphs.
    void CacheText(std::string_view text, float font_size);
    /** @brief Removes cached codepoints for the given logical font size outside a frame. Other text sharing those codepoints is affected too. */
    void RemoveTextCache(std::string_view text, float font_size);
    /** @brief Submits the active frame. Recording ends whether it returns or throws. @pre Drawing started successfully. */
    void Present();
    /** @brief Cancels the current unsubmitted recording and resets the frame state. Repeated cancellation is safe. */
    void Cancel() noexcept;
    /** @brief Passes the physical size reported by GLFW to the swapchain. */
    void SetDrawableSize(PixelSize size);
    /** @brief Rejects operations that are only allowed outside a frame. @param operation Call name used in the exception message. */
    void RequireIdle(std::string_view operation) const;

    /** @brief Returns whether presentation should be retried so the caller can schedule another Redraw. */
    bool NeedsPresentationRetry() const;
    /** @brief Checks the codepoints and shaped glyphs required by the whole text outside a frame.
     * @return True when the cache is complete. Empty text is also true for a valid font size. */
    bool IsFontCached(std::string_view text, float font_size);
    /** @brief Acquires a drawing target for the full frame or the given region when the window can present, and records the background. */
    bool Redraw(Color background, bool can_present, std::optional<LogicalRect> region);
    /** @brief Returns whether the Vulkan backend still has a usable device and synchronization state. */
    bool IsUsable() const noexcept;

    /** @brief Returns the logical layout width of one line outside a frame, including whitespace advances. */
    float GetTextWidth(std::string_view text, float font_size);
    /** @brief Returns the single-line height outside a frame, the sum of ascent, descent and additional line gap. */
    float GetLineHeight(float font_size);

    /** @brief Reads the primary font's ascent, descent and additional line gap in logical points outside a frame. */
    LineMetrics GetLineMetrics(float font_size);
    /** @brief Returns draw, upload and conversion statistics accumulated by this window's backend since creation. */
    RenderStats GetRenderStats() const;
    /** @brief Reads back a canvas region as straight sRGB RGBA8 outside a frame. */
    std::vector<std::uint8_t> ReadPixels(PixelRegion region) const;
    /** @brief Measures the vertical range of visible ink for cached single-line text outside a frame.
     * The baseline is the origin, downward is positive, and units are logical points. */
    TextInkBounds GetTextInkBounds(std::string_view text, float font_size);
    /** @brief Returns the active frame's current affine transform, with translation in logical points. */
    Transform2D GetTransform() const;

  private:
    /** @brief Initializes the canvas, clipping and transform from the backend's actual pixel size. */
    void PrepareFrame(PixelSize size, PixelRegion region);
    /** @brief Runs one drawing operation. Invalid arguments roll back only newly added commands; other exceptions cancel the whole frame. */
    template <class Operation, class... Args> void RecordDrawing(Operation operation, Args&&... args);
    /** @brief Validates and appends the fill and stroke of a local-pixel rectangle, snapping to pixels when needed. */
    void RecordRect(Rect rect, CornerRadii radii, Color fill, Color border, float border_width, bool snap_to_pixels);
    /** @brief Maps a circle or inner ring to a pixel rectangle with four equal corner radii. */
    void RecordCircle(LogicalPoint center, float radius, Color color, std::optional<float> thickness);
    /** @brief Validates shadow parameters and records the body and spread in local pixel space. */
    void RecordShadow(Rect rect, CornerRadii radii, Color color, float spread);
    /** @brief Converts the visible triangle area into a target-pixel coverage mesh and appends the command. */
    void RecordTriangle(Point first, Point second, Point third, Color color);
    /** @brief Records a round-capped line segment from local pixel endpoints and a full width. */
    void RecordLine(Point from, Point to, Color color, float thickness);
    /** @brief Validates the cache of every non-empty line first, then records using horizontal alignment and baseline positions. */
    void RecordText(Rect rect, std::string_view text, Color color, float font_size, TextAlign align, float line_spacing);
    /** @brief Validates the texture, source rectangle and rotation, then records the quad in target pixel space. */
    void RecordTexture(Rect destination, const Texture& texture, std::optional<Rect> source, float rotation, bool nearest, Color tint);
    /** @brief Clips a target-pixel rectangle to the frame bounds and updates the current clipping state. */
    void RecordScissor(FramebufferRect rect);
    /** @brief Clips a pixel region to the canvas and records a transparent clear. */
    void RecordClear(Rect rect);
    /** @brief Verifies that a drawing frame is active when called. */
    void RequireActiveFrame() const;
    /** @brief Resets the active-frame flag and releases the commands it holds. */
    void FinishFrame() noexcept;
    /** @brief Restores the identity transform and removes all stack entries. */
    void ClearTransforms() noexcept;
    /** @brief Saves the current transform and right-multiplies a local transform expressed in pixels. */
    void PushPixelTransform(const Transform2D& transform);
    /** @brief Restores the previously pushed pixel transform. */
    void PopPixelTransform();
    /** @brief Restores the default transform and the state used by the recording list. */
    void ResetPixelTransform();
    /** @brief Copies the current transform and clipping into the state used by commands about to be recorded. */
    void SyncListState();

    /** @brief Rounds a logical font size to a valid integer pixel size at the current scale. */
    int ToPixelFontSize(float size) const;

    /** @brief Converts four logical-point radii into local pixels. */
    CornerRadii ToPixelRadii(CornerRadii radii) const;
    /** @brief Snaps edges to pixels in the default drawing space. Explicit transforms keep subpixel precision. */
    Rect SnapUntransformedRect(Rect rect) const;
    /** @brief Multiplies by the current display scale to obtain physical pixel coordinates. */
    Point ToFramebuffer(LogicalPoint point) const;
    /** @brief Multiplies by the current display scale to obtain physical pixel coordinates. */
    Rect ToFramebuffer(LogicalRect rect) const;
    /** @brief Validates a logical rectangle and checks that the converted pixel coordinates remain representable. */
    Rect ToFramebufferRegion(LogicalRect rect) const;

    /** @brief Loads the window's configured font on demand and creates the glyph atlas manager. */
    FontRenderer& GetFont();

    /** @brief Borrowed by the font and drawing commands; must be destroyed after those members. */
    VulkanContext backend_;
    DrawList list_;
    std::string font_path_;
    FontConfig font_config_{};
    Transform2D transform_{};
    std::vector<Transform2D> transform_stack_;
    PixelSize frame_size_{};
    PixelRegion frame_region_{};
    PixelRegion frame_scissor_{};
    /** @brief Stores already converted target-pixel rectangles for direct use when restoring. */
    std::vector<Rect> scissor_stack_;
    bool frame_active_ = false;
    float display_scale_ = 1.0f;
    FontRenderer* font_ = nullptr;
};

/** @brief Computes clipped triangle coverage per target pixel row and returns a mesh with the transform applied. */
std::vector<CoverageVertex> BuildTriangleCoverage(std::array<Point, 3> points, const Transform2D& transform, PixelSize target, PixelRegion scissor);

}
