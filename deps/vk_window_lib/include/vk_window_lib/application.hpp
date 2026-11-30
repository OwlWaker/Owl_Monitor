#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <vk_window_lib/drawing.hpp>
#include <vk_window_lib/graphics_device.hpp>
#include <vk_window_lib/texture.hpp>

namespace vk_window_lib
{
/** @brief Native error reported by the GLFW window interface. */
class WindowError : public Error
{
  public:
    /** @brief Stores the native error text and the corresponding GLFW error code. */
    WindowError(const std::string& message, int code);

    /** @brief Retrieves the GLFW error code that triggered the exception. @return The raw error code, directly comparable with GLFW constants. */
    int GetCode() const noexcept;

  private:
    int code_;
};

/** @brief Identifies the event source and the WindowEvent fields that can be read. */
enum class WindowEventType
{
    PointerMove,
    MousePress,
    MouseRelease,
    Scroll,
    KeyPress,
    TextInput,
    FocusLost,
    Refresh,
    Minimized,
    Restored,
    KeyRelease,
    FocusGained,
    PointerEnter,
    PointerLeave,
    CloseRequested,
    Moved,
    Resized,
    FramebufferResized,
    ContentScaleChanged,
    Maximized,
    Unmaximized
};

/** @brief One notification payload in the event queue. */
struct WindowEvent
{
    /** @brief Event category, which determines the payload. */
    WindowEventType type = WindowEventType::Refresh;
    /** @brief Logical coordinates within the window when pointer, mouse button, scroll, and key events occur. */
    Point position{};
    /** @brief Mouse button that raised MousePress or MouseRelease. */
    MouseButton button = MouseButton::Left;
    /** @brief Scroll delta in the native direction. Precise gestures are measured in logical points and ordinary wheels in steps. */
    Point scroll{};
    /** @brief Whether Scroll provides a precise delta. */
    bool precise = false;
    /** @brief Logical key that received KeyPress or KeyRelease. */
    Key key = Key::Escape;
    /** @brief Modifier key state when the key event fired. */
    KeyModifiers modifiers{};
    /** @brief Whether KeyPress came from system auto-repeat. */
    bool repeat = false;
    /** @brief Unicode code point submitted by TextInput; pre-edit text does not raise this event. */
    char32_t codepoint = 0;
    /** @brief Screen logical coordinates of the content area's top-left corner for Moved events. */
    Point window_position{};
    /** @brief Logical content area size for Resized events. */
    Size size{};
    /** @brief Physical pixel size for FramebufferResized events. */
    PixelSize pixel_size{};
    /** @brief Horizontal and vertical display scale factors for ContentScaleChanged events. */
    Point content_scale{};
};

/** @brief Width and height constraints expressed in content area logical points. */
struct WindowSizeLimits
{
    /** @brief Minimum content area width as a positive value. */
    int min_width = 1;
    /** @brief Minimum content area height as a positive value. */
    int min_height = 1;
    /** @brief Maximum content area width. Zero means no width limit. */
    int max_width = 0;
    /** @brief Maximum content area height. Zero means no height limit. */
    int max_height = 0;
};

/** @brief Semantic type of the window backdrop material. Non-Glass entries map to NSVisualEffectMaterial; Glass uses NSGlassEffectView. */
enum class BackdropMaterial
{
    /** @brief Disables the backdrop effect. */
    None,
    /** @brief Title bar material. */
    Titlebar,
    /** @brief Selection area material. */
    Selection,
    /** @brief Menu material. */
    Menu,
    /** @brief Popover material. */
    Popover,
    /** @brief Sidebar material. */
    Sidebar,
    /** @brief Header or footer material. */
    HeaderView,
    /** @brief Sheet material. */
    Sheet,
    /** @brief Opaque window background material. */
    WindowBackground,
    /** @brief HUD window material. */
    HudWindow,
    /** @brief Full-screen modal interface material. */
    FullScreenUI,
    /** @brief Tool tip material. */
    ToolTip,
    /** @brief Content area background material. */
    ContentBackground,
    /** @brief Material beneath the window background, a common choice for full-window frosted glass. */
    UnderWindowBackground,
    /** @brief Material beneath a document page. */
    UnderPageBackground,
    /** @brief Liquid Glass on macOS 26 and later; older systems fall back to UnderWindowBackground. */
    Glass,
    /** @brief Number of enumerators, used for range checks. */
    Count
};

/** @brief How the backdrop material is composited with the window content. */
enum class BackdropBlending
{
    /** @brief Composites with the desktop or other windows behind the window; suited to full-window backdrops. */
    BehindWindow,
    /** @brief Composites with content in the same window that lies below the effect view. */
    WithinWindow,
    /** @brief Number of enumerators, used for range checks. */
    Count
};

/** @brief Activation state of the backdrop material. */
enum class BackdropState
{
    /** @brief Follows the window's active state automatically. */
    FollowsWindowActiveState,
    /** @brief Always uses the active appearance. */
    Active,
    /** @brief Always uses the inactive appearance. */
    Inactive,
    /** @brief Number of enumerators, used for range checks. */
    Count
};

/** @brief Liquid Glass style. */
enum class GlassEffectStyle
{
    /** @brief Standard glass. */
    Regular,
    /** @brief More transparent glass. */
    Clear,
    /** @brief Number of enumerators, used for range checks. */
    Count
};

/** @brief Window backdrop effect configuration. */
struct WindowBackdropOptions
{
    /** @brief Backdrop material; None disables the effect. */
    BackdropMaterial material = BackdropMaterial::None;
    /** @brief Compositing mode of the material. */
    BackdropBlending blending = BackdropBlending::BehindWindow;
    /** @brief Activation state of the material. */
    BackdropState state = BackdropState::FollowsWindowActiveState;
    /** @brief Whether to use the emphasized appearance; applies only to non-Glass materials. */
    bool emphasized = false;
    /** @brief Corner radius; zero means no masking. */
    float corner_radius = 0.0f;
    /** @brief Glass style; ignored by other materials. */
    GlassEffectStyle glass_style = GlassEffectStyle::Regular;
    /** @brief Glass tint; empty means no tint, and other materials ignore it. */
    std::optional<Color> tint = std::nullopt;
    /** @brief Glass interactive feedback; effective from macOS 27 and ignored by other materials. */
    bool interactive = false;
};

/** @brief Size, native style, and drawing configuration used when the window is first created. */
struct WindowOptions
{
    /** @brief Initial content area width; must be a positive number of logical points. */
    int width = 800;
    /** @brief Initial content area height; must be a positive number of logical points. */
    int height = 450;
    /** @brief Initial system title; must not contain NUL. */
    std::string title = "VK Window Lib";
    /** @brief Optional screen logical coordinates for the content area's top-left corner. An empty value lets the system choose the position. */
    std::optional<Point> position = std::nullopt;
    /** @brief Constraints shared by interactive resizing and programmatic content area resizing. */
    WindowSizeLimits size_limits{};
    /** @brief Whether the user may resize the content area from the window edges. */
    bool resizable = true;
    /** @brief Whether the system window button offers a full-screen action. */
    bool allow_fullscreen = true;
    /** @brief Whether pointer input within this window is passed to windows below. */
    bool mouse_passthrough = false;
    /** @brief Whether to show the window once resources and styling are ready. */
    bool visible = true;
    /** @brief Whether to activate the window when it is first shown. */
    bool focus_on_show = true;
    /** @brief Whether the window initially floats above ordinary windows. */
    bool floating = false;
    /** @brief Whether to start maximized. Requires resizable to be true. */
    bool maximized = false;
    /** @brief Whether to use the system title bar and border. */
    bool decorated = true;
    /** @brief Whether to show title text in the title bar, independent of the title value stored by the system.
     * Always hidden when transparent is true. */
    bool title_visible = true;
    /** @brief Whether to show the system window buttons (macOS traffic lights). Has no effect when decorated is false. */
    bool window_controls_visible = true;
    /** @brief Whether the content area extends into the title bar. Requires decorated to be true; enabled automatically when transparent is true. */
    bool full_size_content = false;
    /** @brief Hit region for the custom-drawn title bar, in content area logical coordinates. Disabled when width or height is not positive. */
    Rect titlebar_region{};
    /** @brief Whether the system draws an outer shadow for the window. */
    bool shadow = true;
    /** @brief Whether transparent framebuffer pixels let content below the window show through.
     * When enabled, the system title bar background and title text are hidden; enabled automatically when backdrop is not None. */
    bool transparent = false;
    /** @brief Window backdrop effect; a non-None value implies a transparent framebuffer and hides the title bar. */
    WindowBackdropOptions backdrop{};
    /** @brief Whether to wait for vertical sync. When disabled, immediate present mode is preferred, falling back to FIFO if necessary. */
    bool vsync = true;
    /** @brief Font file and caching policy used by this window. */
    FontOptions font{};
    /** @brief Shared graphics device to use; an empty handle means a shared device is acquired or created automatically. */
    GraphicsDevice device{};
    /** @brief Per-window event queue capacity; the oldest event is dropped when the limit is reached. */
    std::size_t event_queue_capacity = 4096;
};

/** @brief Manages the shared window environment's event pump and application quit state on the main thread. */
class Application
{
  public:
    /** @brief Acquires the native window environment shared by the main thread. */
    Application();
    Application(const Application&) = delete;
    /** @brief Releases the reference to the shared environment. The environment shuts down when the last window or Application is released. */
    ~Application();
    Application& operator=(const Application&) = delete;

    /** @brief Blocks waiting for native events; notifications enter each window's event queue.
     * @pre Call outside native event dispatch.
     * @note The input snapshot for this round is published only by a later PollEvents call. */
    void WaitEvents() const;
    /** @brief Waits for native events for the given time limit; notifications enter each window's event queue.
     * @param seconds Maximum wait time in seconds; must be finite and greater than zero.
     * @pre Call outside native event dispatch. */
    void WaitEvents(double seconds) const;
    /** @brief Posts a wake-up event to a still-running event loop. May be called from worker threads. */
    static void Wake() noexcept;
    /** @brief Pumps native events into each window's queue, then publishes the input snapshot and synchronizes drawing sizes.
     * @return false when the application has received a quit request.
     * @exception UsageError Polling again from inside native event dispatch.
     * @note Exceptions captured in native callbacks are rethrown after the snapshot is published. */
    bool PollEvents();
    /** @brief Reads the application-level quit flag. A single window's close request is read through its event queue. */
    bool IsQuitRequested() const;

    /** @brief Reads the shared window environment's GLFW clock. @return Seconds for measuring intervals. */
    static double Now();

    /** @brief Queries the logical rectangle of the primary screen's usable work area on screen.
     * @exception Error A valid work area cannot be obtained. */
    static Rect GetPrimaryWorkArea();

    /** @brief Queries the refresh rate of the primary screen's current display mode.
     * @return Integer hertz, or empty when the mode cannot be obtained. */
    static std::optional<int> GetPrimaryRefreshRate();

  private:
    struct Impl;

    std::unique_ptr<Impl> impl_;
};

/** @brief Object that owns a native window, input, and drawing resources on the main thread. */
class Window
{
  public:
    /** @brief Validates the options and creates the native window and drawing resources.
     * @param options Initial window style, size, and font configuration.
     * @exception UsageError The window options violate the interface contract. */
    explicit Window(const WindowOptions& options = {});
    Window(const Window&) = delete;
    /// @brief Releases drawing resources and then the native window.
    /// @pre Destroy after the outer call that triggered native event dispatch returns.
    /// Destroying during dispatch prints diagnostics and terminates the process.
    /// @note After CloseRequested is received, the main loop decides whether to destroy or hide the window.
    ~Window();
    Window& operator=(const Window&) = delete;

    /** @brief Submits the active frame. Recording ends whether this returns or throws. @pre Redraw or RedrawRegion returned true. */
    void Present();
    /** @brief Aborts unsubmitted drawing. Can be called directly when no frame is active. */
    void CancelDrawing() noexcept;
    /** @brief Reads the shared graphics device handle used by this window. */
    GraphicsDevice GetGraphicsDevice() const;
    /// @brief Creates, outside a frame, a texture shared by windows on the same Vulkan device.
    /// @param size Texture pixel size; both components must be positive.
    /// @param rgba8 Tightly packed RGBA8 pixels with the origin at the top-left; RGB is sRGB-encoded and alpha is a passthrough value.
    /// @param options Selects whether to generate the mip chain.
    /// @exception UsageError The size is invalid, the pixel count does not match, or the window is currently drawing.
    /// @exception Error Image creation or upload failed.
    Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
    /// @brief Reads an image from a file outside a frame and creates a shared texture, supporting formats ImageIO can decode.
    /// @note EXIF orientation is applied automatically; the returned size and pixels are in display orientation.
    /// @exception Error The file cannot be read or decoded, or texture creation failed.
    Texture LoadTexture(std::string_view path, TextureOptions options = {});
    /// @brief Decodes an image in the background, then uploads it as a texture on the calling thread.
    TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {});
    /// @brief Prepares, outside a frame, the code points, layout glyphs, and horizontal subpixel phase for a whole UTF-8 text run.
    /// @param text The complete text that will be drawn.
    /// @param font_size Logical font size, converted to an integer pixel font size using the current display scale.
    /// @exception FontUsageError The pixel font size is outside the allowed range, or the font lacks required glyphs.
    void CacheText(std::string_view text, float font_size);
    /** @brief Removes the cache for the given logical font size by code point, outside a frame.
     * Other text sharing those code points is affected too. */
    void RemoveTextCache(std::string_view text, float font_size);

    /** @brief Draws a rectangle with an optional border in the active frame's logical coordinates.
     * @param thickness Inward border width in logical points. Zero means no border. */
    void DrawRect(Rect rect, Color fill, Color border = {}, float thickness = 0);
    /** @brief Draws the rectangle's four corners with the same radius. Radius and border width are measured in logical points. */
    void DrawRoundedRect(Rect rect, float radius, Color fill, Color border = {}, float thickness = 0);
    /** @brief Draws a rectangle with individually specified corner radii, including an optional inward border. */
    void DrawRoundedRect(Rect rect, CornerRadii radii, Color fill, Color border = {}, float thickness = 0);
    /** @brief Draws the rectangle's inner outline with the same corner radius. */
    void DrawRoundedOutline(Rect rect, float radius, Color color, float thickness = 1);
    /** @brief Draws the rectangle's inner outline with four independent corner radii. */
    void DrawRoundedOutline(Rect rect, CornerRadii radii, Color color, float thickness = 1);
    /** @brief Draws a fading shadow outside a rectangle with uniform corner radii.
     * @param spread Logical distance the shadow spreads beyond the body bounds. */
    void DrawShadow(Rect rect, float radius, Color color, float spread);
    /** @brief Draws a fading shadow outside a rectangle with individually specified corner radii.
     * @param spread Logical distance the shadow spreads beyond the body bounds. */
    void DrawShadow(Rect rect, CornerRadii radii, Color color, float spread);
    /** @brief Draws a filled circle in the active frame. Center and radius retain logical subpixel precision.
     * @exception UsageError The radius is negative or cannot participate in effective drawing. */
    void DrawCircle(Point center, float radius, Color color);
    /** @brief Strokes inward along the circumference. Zero thickness skips drawing, and a thickness reaching the radius fills the whole circle. */
    void DrawCircleOutline(Point center, float radius, Color color, float thickness = 1);
    /** @brief Draws an antialiased triangle based on destination pixel area coverage. Collinear vertices produce no shape. */
    void DrawTriangle(Point a, Point b, Point c, Color color);
    /** @brief Draws a round-capped line segment in logical points. Identical endpoints produce a round dot.
     * @param thickness Full width between both sides of the segment. */
    void DrawLine(Point from, Point to, Color color, float thickness = 1);
    /// @brief Draws UTF-8 text using pre-cached glyphs, splitting lines on newline characters.
    /// @param rect x and w define the horizontal alignment span of each line, y is the layout top of the first line,
    /// and h does not participate in layout.
    /// @param font_size Must correspond to the logical font size used when the glyphs were prepared.
    /// @param align Horizontal alignment of each line.
    /// @param line_spacing Positive ratio of adjacent baseline spacing to the line height.
    /// @exception FontUsageError Thrown before any text command is recorded when the whole text run has missing glyphs.
    void DrawText(Rect rect, std::string_view text, Color color, float font_size, TextAlign align = TextAlign::Left, float line_spacing = 1);
    /// @brief Draws the entire texture into a logical rectangle, rotated clockwise about its center.
    /// @param nearest Uses nearest-neighbor sampling when true, linear sampling otherwise.
    /// @param tint sRGB tint multiplied with the texture's passthrough color; alpha also scales opacity.
    /// @exception UsageError The texture is invalid, does not belong to this window's device, or the transformed coordinates are not representable.
    void DrawTexture(Rect destination, const Texture& texture, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
    /// @brief Draws a source pixel rectangle of the texture into a logical rectangle, rotated clockwise about its center.
    /// @param source Source rectangle in texture pixel coordinates, which must lie entirely inside the texture.
    /// @exception UsageError The texture or source rectangle is invalid, does not belong to this window's device,
    /// or the transformed coordinates are not representable.
    void DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});

    /** @brief Right-multiplies a local transform onto the current matrix in the active frame. Translation components are in logical points. */
    void PushTransform(const Transform2D& transform);
    /** @brief Restores the transform from before the push. @exception UsageError The transform stack is empty. */
    void PopTransform();
    /** @brief Clears the transform stack and restores the identity matrix. */
    void ResetTransform();
    /** @brief Replaces the current clipping region using drawing target logical coordinates. An empty region clips out all drawing. */
    void SetScissor(Rect rect);
    /** @brief Saves the current clipping region and intersects it with the given drawing target logical rectangle. */
    void PushScissor(Rect rect);
    /** @brief Restores the clipping region from before the push. @exception UsageError The clipping stack is empty. */
    void PopScissor();
    /** @brief Restores the current clipping region to this frame's redraw region; pushed regions can still be restored. */
    void ClearScissor();
    /** @brief Clears the intersection of the given logical region and this frame's redraw region to transparent black,
     * ignoring the current transform and user clipping. */
    void ClearRect(Rect rect);

    /** @brief Enqueues a CloseRequested event in this window's event queue. @exception UsageError Called from another thread. */
    void RequestClose();
    /// @brief Retrieves the next event from this window's event queue.
    /// @return true when the queue is not empty, writing the event to the parameter; false when the queue is empty.
    /// @exception UsageError Called from another thread.
    /// @note Events are collected in native callbacks by Application::PollEvents, WaitEvents, or window operations.
    bool PollEvent(WindowEvent& event);
    /// @brief Retrieves the next event from this window's event queue.
    /// @return The event when the queue is not empty, otherwise an empty value.
    /// @exception UsageError Called from another thread.
    std::optional<WindowEvent> PollEvent();
    /// @brief Sets a callback for AppKit interactive resizing; the callback runs synchronously inside the native size-change callback.
    /// @note The callback may call Redraw, Draw*, and Present directly; exceptions are reported later at the next Application::PollEvents.
    /// @note Replacing or clearing a running callback takes effect for subsequent resize events.
    void SetLiveResizeCallback(std::function<void()> callback);
    /** @brief Shows the native window. @param activate Whether to activate the window when showing it. */
    void Show(bool activate = true);
    /** @brief Hides the window from the screen. */
    void Hide();
    /** @brief Activates a window that is already shown. @exception UsageError The window has not been shown yet. */
    void Focus();
    /** @brief Requests a one-time attention prompt from the system. */
    void RequestAttention();
    /** @brief Puts the window into the minimized state. */
    void Minimize();
    /** @brief Maximizes a window that is in windowed mode and allows resizing. */
    void Maximize();
    /** @brief Restores a minimized or maximized window to its normal state. */
    void Restore();
    /** @brief Switches between the normal and floating native window levels. */
    void SetFloating(bool enabled);
    /** @brief Changes the user's permission to resize from the edges. A maximized window is restored before disabling.
     * @pre The window is not in full-screen mode. */
    void SetResizable(bool enabled);
    /** @brief Sets whether this window passes pointer input to windows below. */
    void SetMousePassthrough(bool enabled);
    /** @brief Moves the content area's top-left corner to the given screen logical coordinates. @pre The window is not in full-screen mode. */
    void Move(int x, int y);
    /** @brief Adjusts the content area's logical width and height.
     * @pre The window is not in full-screen mode, and the width and height are positive and satisfy the current limits. */
    void Resize(int width, int height);
    /** @brief Sets logical size limits for the content area. In windowed mode the current size is clamped as well. */
    void SetSizeLimits(const WindowSizeLimits& limits);
    /** @brief Copies the title text and hands it to the window system. @exception UsageError The text contains NUL. */
    void SetTitle(std::string_view title);
    /// @brief Sets the hit region of the custom-drawn title bar, in content area logical coordinates.
    /// @param region Disabled when width or height is not positive; the caller updates it after the window is resized.
    /// @exception UsageError A component is not a finite number.
    void SetTitlebarRegion(Rect region);
    /// @brief Sets the window backdrop effect.
    /// @param options Material, compositing mode, activation state, corner radius, and Glass parameters.
    /// @exception UsageError An enumerator, corner radius, or tint is invalid, or a non-None material is requested
    /// while the window was created without a transparent framebuffer.
    /// @exception Error The replacement native view could not be created. The previous effect is kept.
    void SetBackdrop(const WindowBackdropOptions& options);
    /** @brief Attempts to begin a full-frame draw, resetting transform and clipping and compositing the background.
     * @return true on success, after which Present or CancelDrawing must be called; false when drawing is temporarily unavailable. */
    bool Redraw(Color background = {});
    /// @brief Redraws one rectangle in window logical coordinates, filling the background and preserving
    /// previously presented pixels outside the region.
    /// @return true on success, after which Present or CancelDrawing must be called; false when there is no valid full frame,
    /// the region is empty after clipping, or drawing is temporarily unavailable.
    bool RedrawRegion(Rect region, Color background = {});
    /** @brief Queries whether presentation should be retried, letting the caller schedule the next Redraw. */
    bool NeedsPresentationRetry() const;
    /** @brief Queries the health of the Vulkan drawing backend and its resources. */
    bool IsDrawingUsable() const noexcept;
    /** @brief Queries whether the window is shown. */
    bool IsVisible() const;
    /** @brief Queries whether the window is visible and not minimized.
     * Whether a drawing target is actually acquired is determined by Redraw's return value. */
    bool IsPresentable() const;
    /** @brief Queries whether the pointer is currently over the window's content area. */
    bool IsHovered() const;
    /** @brief Queries whether the native window is minimized. */
    bool IsMinimized() const;
    /** @brief Queries whether the native window is maximized. */
    bool IsMaximized() const;
    /** @brief Queries whether this window is in system full-screen mode. */
    bool IsFullscreen() const;
    /** @brief Queries whether the window is at the floating native level. */
    bool IsFloating() const;
    /** @brief Queries whether the user can resize the window by dragging its edges. */
    bool IsResizable() const;
    /** @brief Queries whether the window's pointer input is passed to windows below. */
    bool IsMousePassthrough() const;
    /** @brief Queries whether the window currently has keyboard focus. */
    bool IsFocused() const;
    /** @brief Reads the key hold state published by the last PollEvents. @exception UsageError key is not a queryable key. */
    bool IsKeyDown(Key key) const;
    /** @brief Reads the press edge from the most recent PollEvents round. System auto-repeat does not add edges. */
    bool IsKeyPressed(Key key) const;
    /** @brief Reads the release edge from the most recent PollEvents round. */
    bool IsKeyReleased(Key key) const;
    /** @brief Reads the mouse button hold state published by the last PollEvents. */
    bool IsMouseButtonDown(MouseButton button) const;
    /** @brief Reads the mouse press edge from the most recent PollEvents round. */
    bool IsMouseButtonPressed(MouseButton button) const;
    /** @brief Reads the mouse release edge from the most recent PollEvents round. */
    bool IsMouseButtonReleased(MouseButton button) const;
    /** @brief Checks, outside a frame, the code points and layout glyphs required by the whole text.
     * @return true when the cache is complete. Empty text is also true when the font size is valid. */
    bool IsFontCached(std::string_view text, float font_size);

    /** @brief Reads the native window's current logical-point-to-pixel display scale. */
    float GetDisplayScale() const;
    /** @brief Reads the hit region of the custom-drawn title bar. */
    Rect GetTitlebarRegion() const;
    /** @brief Reads the window backdrop effect configuration. */
    WindowBackdropOptions GetBackdrop() const;
    /** @brief Queries the logical layout width of a single line outside a frame, including the advance of whitespace characters. */
    float GetTextWidth(std::string_view text, float font_size);
    /** @brief Queries the single-line height outside a frame; the value is the sum of ascent, descent, and extra line gap. */
    float GetLineHeight(float font_size);
    /** @brief Reads the most recently published committed Unicode code points, including repeated input.
     * @return Borrows the window's text buffer, valid until the next global PollEvents or until the window is destroyed. */
    std::u32string_view GetTextInput() const;

    /** @brief Reads the primary font's ascent, descent, and extra line gap outside a frame, in logical points. */
    LineMetrics GetLineMetrics(float font_size);
    /** @brief Reads the framebuffer's current physical pixel size. */
    PixelSize GetPixelSize() const;
    /** @brief Reads the content area's top-left corner in screen logical coordinates; coordinates may be negative. */
    Point GetPosition() const;
    /** @brief Reads the pointer position in logical coordinates relative to the content area's top-left corner, possibly outside the content area. */
    Point GetMousePosition() const;
    /** @brief Converts the current mouse position using the actual per-axis framebuffer-to-content-area ratios,
     * preserving floating-point precision. */
    Point GetMousePixelPosition() const;
    /** @brief Reads the cumulative scroll delta published by the last poll.
     * Units depend on the native scroll type and can be distinguished from individual Scroll events. */
    Point GetScrollDelta() const;
    /** @brief Reads cumulative drawing and presentation statistics for this window and upload statistics for its shared device. */
    RenderStats GetRenderStats() const;
    /// @brief Reads back a canvas region outside a frame as top-left-origin passthrough sRGB RGBA8.
    /// @param region Canvas physical pixel region, which must lie entirely inside the current canvas.
    /// @exception UsageError The window is drawing, no frame has been presented yet, or the region is out of bounds.
    std::vector<std::uint8_t> ReadPixels(PixelRegion region) const;
    /** @brief Reads the number of events dropped by this window because of the event queue capacity limit. @pre Call on the main thread. */
    std::size_t GetDroppedEventCount() const noexcept;
    /** @brief Reads the logical size of the window's content area. */
    Size GetSize() const;
    /** @brief Measures, outside a frame, the vertical extent of visible ink for a cached single line of text.
     * The origin is the baseline, positive is downward, and units are logical points. */
    TextInkBounds GetTextInkBounds(std::string_view text, float font_size);
    /** @brief Reads the active frame's current affine transform, with translation expressed in logical points. */
    Transform2D GetTransform() const;
    /** @brief Reads the content area's current logical width and height limits. */
    WindowSizeLimits GetSizeLimits() const;

    /** @brief Returns a borrowed NSWindow pointer for native integration.
     * @return Handle represented as void*, valid until the Window is destroyed. */
    void* GetNativeHandle() const;

  private:
    struct Impl;

    std::unique_ptr<Impl> impl_;
};

}
