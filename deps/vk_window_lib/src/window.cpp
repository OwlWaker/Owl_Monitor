#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include "image.hpp"
#include "window.hpp"

namespace vk_window_lib
{
static int ToGlfwBool(bool value)
{
    if (value) return GLFW_TRUE;

    return GLFW_FALSE;
}

void Window::RequestClose()
{
    impl_->events.RequestClose();
}
bool Window::PollEvent(WindowEvent& event)
{
    return impl_->events.PollEvent(event);
}

std::optional<WindowEvent> Window::PollEvent()
{
    return impl_->events.PollEvent();
}

std::u32string_view Window::GetTextInput() const
{
    return impl_->events.GetTextInput();
}

Point Window::GetMousePosition() const
{
    return impl_->events.GetCursorPosition();
}
Point Window::GetMousePixelPosition() const
{
    const auto point = LogicalPoint{impl_->events.GetCursorPosition()};
    const auto logical = GetSize();
    const auto pixels = GetPixelSize();
    return ToFramebufferCursor(point, logical, pixels).value;
}
Point Window::GetScrollDelta() const
{
    return impl_->events.GetScrollDelta();
}
bool Window::IsKeyDown(Key key) const
{
    return impl_->events.GetKeyState(key).down;
}
bool Window::IsKeyPressed(Key key) const
{
    return impl_->events.GetKeyState(key).pressed;
}
bool Window::IsKeyReleased(Key key) const
{
    return impl_->events.GetKeyState(key).released;
}
bool Window::IsMouseButtonDown(MouseButton button) const
{
    return impl_->events.GetMouseButtonState(button).down;
}
bool Window::IsMouseButtonPressed(MouseButton button) const
{
    return impl_->events.GetMouseButtonState(button).pressed;
}
bool Window::IsMouseButtonReleased(MouseButton button) const
{
    return impl_->events.GetMouseButtonState(button).released;
}

static void SetWindowContentSize(GLFWwindow* window, int width, int height)
{
    CallWindowApi("glfwSetWindowSize", &glfwSetWindowSize, window, width, height);
}

static void GetWindowContentSize(GLFWwindow* window, int& width, int& height)
{
    CallWindowApi("glfwGetWindowSize", &glfwGetWindowSize, window, &width, &height);
}

Size ToLogicalSize(int width, int height)
{
    return {static_cast<float>(width), static_cast<float>(height)};
}

static void ValidateWindowLimits(const WindowSizeLimits& limits)
{
    if (limits.min_width <= 0 || limits.min_height <= 0 || limits.max_width < 0 || limits.max_height < 0 ||
        (limits.max_width && limits.max_width < limits.min_width) || (limits.max_height && limits.max_height < limits.min_height))
    {
        throw UsageError("Window size limits must be positive and ordered; zero maximum means unlimited");
    }
}

static int ClampWindowDimension(int value, int minimum, int maximum)
{
    int upper = maximum;

    if (!upper) upper = std::numeric_limits<int>::max();

    return std::clamp(value, minimum, upper);
}

static bool IsWindowSizeAllowed(int width, int height, const WindowSizeLimits& limits)
{
    return width == ClampWindowDimension(width, limits.min_width, limits.max_width) &&
           height == ClampWindowDimension(height, limits.min_height, limits.max_height);
}

static void ValidateTitlebarRegion(const Rect& region)
{
    if (!std::isfinite(region.x) || !std::isfinite(region.y) || !std::isfinite(region.w) || !std::isfinite(region.h))
    {
        throw UsageError("Title bar region must be finite");
    }
}

static void ValidateBackdropOptions(const WindowBackdropOptions& options)
{
    if (options.material < BackdropMaterial::None || options.material >= BackdropMaterial::Count ||
        options.blending < BackdropBlending::BehindWindow || options.blending >= BackdropBlending::Count ||
        options.state < BackdropState::FollowsWindowActiveState || options.state >= BackdropState::Count ||
        options.glass_style < GlassEffectStyle::Regular || options.glass_style >= GlassEffectStyle::Count)
    {
        throw UsageError("Backdrop options contain an invalid enum value");
    }
    if (!std::isfinite(options.corner_radius) || options.corner_radius < 0)
    {
        throw UsageError("Backdrop corner radius must be finite and non-negative");
    }
    if (options.tint &&
        (!std::isfinite(options.tint->r) || !std::isfinite(options.tint->g) || !std::isfinite(options.tint->b) || !std::isfinite(options.tint->a)))
    {
        throw UsageError("Backdrop tint must be finite");
    }
}

static bool UsesTransparentFramebuffer(const WindowOptions& options)
{
    return options.transparent || options.backdrop.material != BackdropMaterial::None;
}

void Window::Impl::SetNativeSizeLimits(const WindowSizeLimits& limits)
{
    int max_width = limits.max_width;
    int max_height = limits.max_height;

    if (!max_width) max_width = GLFW_DONT_CARE;

    if (!max_height) max_height = GLFW_DONT_CARE;

    CallWindowApi("glfwSetWindowSizeLimits", &glfwSetWindowSizeLimits, window.get(), limits.min_width, limits.min_height, max_width, max_height);
}

void Window::Impl::ApplySizeLimits(const WindowSizeLimits& limits)
{
    SetNativeSizeLimits(limits);
    size_limits_ = limits;
    if (!IsFullscreen())
    {
        int width = 0, height = 0;
        GetWindowContentSize(window.get(), width, height);
        const int next_width = ClampWindowDimension(width, limits.min_width, limits.max_width);
        const int next_height = ClampWindowDimension(height, limits.min_height, limits.max_height);

        if (width != next_width || height != next_height) SetWindowContentSize(window.get(), next_width, next_height);
    }
}

void Window::Impl::Show(bool activate)
{
    if (activate && CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, window.get(), GLFW_ICONIFIED))
    {
        CallWindowApi("glfwRestoreWindow", &glfwRestoreWindow, window.get());
    }
    // Temporarily override GLFW's FOCUS_ON_SHOW so Show(false) does not steal focus.
    const int previous_focus = CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, window.get(), GLFW_FOCUS_ON_SHOW);
    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, window.get(), GLFW_FOCUS_ON_SHOW, ToGlfwBool(activate));
    CallWindowApi("glfwShowWindow", &glfwShowWindow, window.get());
    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, window.get(), GLFW_FOCUS_ON_SHOW, previous_focus);

    if (activate) CallWindowApi("glfwFocusWindow", &glfwFocusWindow, window.get());
}

void Window::Impl::RequireWindowed() const
{
    if (IsFullscreen()) throw UsageError("This operation requires a windowed window");
}

bool Window::Impl::IsResizable() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, window.get(), GLFW_RESIZABLE) == GLFW_TRUE;
}

void Window::Impl::ApplyBackdrop(const WindowBackdropOptions& options)
{
    backdrop_.reset();
    backdrop_options_ = options;

    if (options.material != BackdropMaterial::None) backdrop_.reset(CreateWindowBackdrop(GetCheckedNativeWindow(), options));
}

bool Window::Impl::IsFullscreen() const
{
    return IsNativeWindowFullscreen(GetNativeWindow());
}

void Window::Show(bool activate)
{
    impl_->Show(activate);
}
void Window::Hide()
{
    CallWindowApi("glfwHideWindow", &glfwHideWindow, impl_->window.get());
}
bool Window::IsVisible() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_VISIBLE);
}
bool Window::IsPresentable() const
{
    return IsVisible() && !CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_ICONIFIED);
}
bool Window::IsHovered() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_HOVERED);
}
void Window::Focus()
{
    if (!IsVisible()) throw UsageError("Show the window before focusing it");

    CallWindowApi("glfwFocusWindow", &glfwFocusWindow, impl_->window.get());
}
void Window::RequestAttention()
{
    CallWindowApi("glfwRequestWindowAttention", &glfwRequestWindowAttention, impl_->window.get());
}
void Window::Minimize()
{
    CallWindowApi("glfwIconifyWindow", &glfwIconifyWindow, impl_->window.get());
}
void Window::Maximize()
{
    impl_->RequireWindowed();

    if (!IsResizable()) throw UsageError("Maximization requires a resizable window");

    CallWindowApi("glfwMaximizeWindow", &glfwMaximizeWindow, impl_->window.get());
    impl_->events.SynchronizeDrawableSize();
}
void Window::Restore()
{
    CallWindowApi("glfwRestoreWindow", &glfwRestoreWindow, impl_->window.get());
    impl_->events.SynchronizeDrawableSize();
}
bool Window::IsMinimized() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_ICONIFIED) == GLFW_TRUE;
}
bool Window::IsMaximized() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_MAXIMIZED) == GLFW_TRUE;
}
bool Window::IsFullscreen() const
{
    return impl_->IsFullscreen();
}
void Window::SetFloating(bool enabled)
{
    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, impl_->window.get(), GLFW_FLOATING, ToGlfwBool(enabled));
}
bool Window::IsFloating() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_FLOATING) == GLFW_TRUE;
}
void Window::SetResizable(bool enabled)
{
    impl_->RequireWindowed();

    if (!enabled && IsMaximized()) CallWindowApi("glfwRestoreWindow", &glfwRestoreWindow, impl_->window.get());

    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, impl_->window.get(), GLFW_RESIZABLE, ToGlfwBool(enabled));
    impl_->ApplySizeLimits(impl_->size_limits_);
    impl_->events.SynchronizeDrawableSize();
}
bool Window::IsResizable() const
{
    return impl_->IsResizable();
}
void Window::SetMousePassthrough(bool enabled)
{
    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, impl_->window.get(), GLFW_MOUSE_PASSTHROUGH, ToGlfwBool(enabled));
}
bool Window::IsMousePassthrough() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_MOUSE_PASSTHROUGH);
}
void Window::Move(int x, int y)
{
    impl_->RequireWindowed();
    CallWindowApi("glfwSetWindowPos", &glfwSetWindowPos, impl_->window.get(), x, y);
}
Point Window::GetPosition() const
{
    int x = 0, y = 0;
    CallWindowApi("glfwGetWindowPos", &glfwGetWindowPos, impl_->window.get(), &x, &y);
    return {static_cast<float>(x), static_cast<float>(y)};
}
void Window::Resize(int width, int height)
{
    if (width <= 0 || height <= 0) throw UsageError("Window dimensions must be positive");

    impl_->RequireWindowed();
    if (!IsWindowSizeAllowed(width, height, impl_->size_limits_))
    {
        throw UsageError("Window dimensions exceed the size limits");
    }
    SetWindowContentSize(impl_->window.get(), width, height);
    impl_->events.SynchronizeDrawableSize();
}
void Window::SetSizeLimits(const WindowSizeLimits& limits)
{
    ValidateWindowLimits(limits);
    impl_->ApplySizeLimits(limits);
    impl_->events.SynchronizeDrawableSize();
}
WindowSizeLimits Window::GetSizeLimits() const
{
    return impl_->size_limits_;
}
void Window::SetTitle(std::string_view title)
{
    if (title.find('\0') != std::string_view::npos) throw UsageError("Window title must not contain NUL");

    CallWindowApi("glfwSetWindowTitle", &glfwSetWindowTitle, impl_->window.get(), std::string(title).c_str());
}
void Window::SetTitlebarRegion(Rect region)
{
    ValidateTitlebarRegion(region);
    impl_->events.SetTitlebarRegion(region);
}

void Window::SetLiveResizeCallback(std::function<void()> callback)
{
    impl_->events.SetLiveResizeCallback(std::move(callback));
}
void Window::SetBackdrop(const WindowBackdropOptions& options)
{
    ValidateBackdropOptions(options);

    if (options.material != BackdropMaterial::None && !impl_->transparent_framebuffer_)
    {
        throw UsageError("Background effects require a window created with transparent or backdrop enabled");
    }
    impl_->ApplyBackdrop(options);
}

bool Window::IsFocused() const
{
    return CallWindowApi("glfwGetWindowAttrib", &glfwGetWindowAttrib, impl_->window.get(), GLFW_FOCUSED) == GLFW_TRUE;
}
Size Window::GetSize() const
{
    int width = 0, height = 0;
    GetWindowContentSize(impl_->window.get(), width, height);
    return ToLogicalSize(width, height);
}

void DestroyWindow::operator()(GLFWwindow* window) const noexcept
{
    glfwDestroyWindow(window);
}

static void ValidateWindowOptions(const WindowOptions& options)
{
    if (options.width <= 0 || options.height <= 0 || options.event_queue_capacity == 0 || options.title.find('\0') != std::string::npos)
    {
        throw UsageError("Window requires positive dimensions, a positive event queue capacity, and a title without NUL");
    }
    if (!options.decorated && options.full_size_content)
    {
        throw UsageError("Titlebar extensions require a decorated window");
    }
    ValidateTitlebarRegion(options.titlebar_region);
    ValidateBackdropOptions(options.backdrop);
    ValidateWindowLimits(options.size_limits);
    if (!IsWindowSizeAllowed(options.width, options.height, options.size_limits))
    {
        throw UsageError("Initial window dimensions exceed the size limits");
    }
    if (options.maximized && !options.resizable) throw UsageError("Initial maximization requires a resizable window");

    if (options.position)
    {
        for (const float value : {options.position->x, options.position->y})
        {
            if (!std::isfinite(value) || static_cast<double>(value) < std::numeric_limits<int>::min() ||
                static_cast<double>(value) > std::numeric_limits<int>::max())
            {
                throw UsageError("Window position must be finite and representable as integers");
            }
        }
    }
}

static std::unique_ptr<GLFWwindow, DestroyWindow> CreateNativeWindow(const WindowOptions& options)
{
    const bool transparent = UsesTransparentFramebuffer(options);
    CallWindowApi("glfwDefaultWindowHints", &glfwDefaultWindowHints);
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_CLIENT_API, GLFW_NO_API);
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_RESIZABLE, ToGlfwBool(options.resizable));
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_TRANSPARENT_FRAMEBUFFER, ToGlfwBool(transparent));
    // Creates the window hidden, then shows it once the native style and Vulkan resources are ready.
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_VISIBLE, GLFW_FALSE);
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_FOCUSED, GLFW_FALSE);
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_DECORATED, ToGlfwBool(options.decorated));
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_FLOATING, ToGlfwBool(options.floating));
    CallWindowApi("glfwWindowHint", &glfwWindowHint, GLFW_FOCUS_ON_SHOW, ToGlfwBool(options.focus_on_show));
    std::unique_ptr<GLFWwindow, DestroyWindow> window(glfwCreateWindow(options.width, options.height, options.title.c_str(), nullptr, nullptr));
    CheckWindowApi("glfwCreateWindow");

    if (!window) throw Error("Cannot create window");

    return window;
}

Window::Impl::Impl(Window& owner, const WindowOptions& options)
    : window(CreateNativeWindow(options)),
      renderer(GetCheckedNativeWindow(), UsesTransparentFramebuffer(options), options.vsync, options.font, options.device),
      events(owner, window.get(), renderer, options.event_queue_capacity), size_limits_(options.size_limits), owner_(owner),
      transparent_framebuffer_(UsesTransparentFramebuffer(options))
{
}

void Window::Impl::ConfigureNativeWindow(const WindowOptions& options)
{
    // Applying initial attributes may trigger callbacks synchronously; Window already owns the implementation object at this point.
    events.BindNativeCallbacks();
    ConfigureWindowStyle(GetCheckedNativeWindow(), options, transparent_framebuffer_);
    events.SetTitlebarRegion(options.titlebar_region);
    SetWindowContentSize(window.get(), options.width, options.height);
    ApplySizeLimits(options.size_limits);
    CallWindowApi("glfwSetWindowAttrib", &glfwSetWindowAttrib, window.get(), GLFW_MOUSE_PASSTHROUGH, ToGlfwBool(options.mouse_passthrough));
    if (options.position)
    {
        CallWindowApi("glfwSetWindowPos", &glfwSetWindowPos, window.get(), static_cast<int>(options.position->x),
                      static_cast<int>(options.position->y));
    }
    events.SynchronizeDrawableSize();
    ApplyBackdrop(options.backdrop);
    if (options.maximized)
    {
        CallWindowApi("glfwMaximizeWindow", &glfwMaximizeWindow, window.get());
        events.SynchronizeDrawableSize();
    }
    if (options.visible) Show(options.focus_on_show);
}

void* Window::Impl::GetNativeWindow() const
{
    return glfwGetCocoaWindow(window.get());
}

void* Window::Impl::GetCheckedNativeWindow() const
{
    return CallWindowApi("glfwGetCocoaWindow", &glfwGetCocoaWindow, window.get());
}

Window::~Window()
{
    EventDispatchScope::RequireWindowDestructionAllowed();
    impl_->runtime.UnregisterWindow(impl_->events);
}
Window::Window(const WindowOptions& options)
{
    ValidateWindowOptions(options);
    impl_ = std::make_unique<Impl>(*this, options);
    impl_->ConfigureNativeWindow(options);
    impl_->runtime.RegisterWindow(impl_->events);
}

void* Window::GetNativeHandle() const
{
    return impl_->GetCheckedNativeWindow();
}

Renderer& Window::Impl::SynchronizeScale(std::string_view operation)
{
    // Geometry and fonts in one frame share the same scale, so refreshing is only allowed outside a frame.
    renderer.RequireIdle(operation);
    renderer.SetDisplayScale(owner_.GetDisplayScale());
    return renderer;
}

bool Window::Impl::Redraw(Color background, std::optional<LogicalRect> region)
{
    std::string_view operation = "Redraw";

    if (region) operation = "RedrawRegion";

    auto& target = SynchronizeScale(operation);
    const bool can_present = owner_.IsPresentable();

    if (can_present) events.SynchronizeDrawableSize();

    return target.Redraw(background, can_present, region);
}

GraphicsDevice Window::GetGraphicsDevice() const
{
    return impl_->renderer.GetGraphicsDevice();
}

Texture Window::CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options)
{
    return impl_->renderer.CreateTexture(size, rgba8, options);
}

Texture Window::CreateTextureFromImage(CGImage* image, PixelSize size, TextureOptions options)
{
    impl_->renderer.RequireIdle("CreateTextureFromImage");
    return CreateTexture(size, DecodeNativeImage(image, size), options);
}

Texture Window::LoadTexture(std::string_view path, TextureOptions options)
{
    impl_->renderer.RequireIdle("LoadTexture");
    return GetGraphicsDevice().LoadTexture(path, options);
}

TextureLoadTask Window::LoadTextureAsync(std::string path, TextureOptions options)
{
    return GetGraphicsDevice().LoadTextureAsync(std::move(path), options);
}

bool Window::Redraw(Color background)
{
    return impl_->Redraw(background);
}

bool Window::RedrawRegion(Rect region, Color background)
{
    return impl_->Redraw(background, LogicalRect{region});
}

void Window::Present()
{
    impl_->renderer.Present();
}
void Window::CancelDrawing() noexcept
{
    impl_->renderer.Cancel();
}
void Window::CacheText(std::string_view text, float font_size)
{
    impl_->SynchronizeScale("CacheText").CacheText(text, font_size);
}
void Window::DrawRect(Rect rect, Color fill, Color border, float thickness)
{
    impl_->renderer.DrawRect(LogicalRect{rect}, fill, border, thickness);
}
void Window::DrawRoundedRect(Rect rect, float radius, Color fill, Color border, float thickness)
{
    impl_->renderer.DrawRoundedRect(LogicalRect{rect}, radius, fill, border, thickness);
}
void Window::DrawCircle(Point center, float radius, Color color)
{
    impl_->renderer.DrawCircle(LogicalPoint{center}, radius, color);
}
void Window::DrawCircleOutline(Point center, float radius, Color color, float thickness)
{
    impl_->renderer.DrawCircleOutline(LogicalPoint{center}, radius, color, thickness);
}
void Window::DrawTriangle(Point a, Point b, Point c, Color color)
{
    impl_->renderer.DrawTriangle(LogicalPoint{a}, LogicalPoint{b}, LogicalPoint{c}, color);
}
void Window::DrawLine(Point from, Point to, Color color, float thickness)
{
    impl_->renderer.DrawLine(LogicalPoint{from}, LogicalPoint{to}, color, thickness);
}
void Window::DrawText(Rect rect, std::string_view text, Color color, float font_size, TextAlign align, float line_spacing)
{
    impl_->renderer.DrawText(LogicalRect{rect}, text, color, font_size, align, line_spacing);
}
void Window::DrawTexture(Rect destination, const Texture& texture, float rotation, bool nearest, Color tint)
{
    impl_->renderer.DrawTexture(LogicalRect{destination}, texture, std::nullopt, rotation, nearest, tint);
}
void Window::DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation, bool nearest, Color tint)
{
    impl_->renderer.DrawTexture(LogicalRect{destination}, texture, source, rotation, nearest, tint);
}
void Window::PushTransform(const Transform2D& transform)
{
    impl_->renderer.PushTransform(transform);
}
void Window::PopTransform()
{
    impl_->renderer.PopTransform();
}
void Window::ResetTransform()
{
    impl_->renderer.ResetTransform();
}
Transform2D Window::GetTransform() const
{
    return impl_->renderer.GetTransform();
}
void Window::SetScissor(Rect rect)
{
    impl_->renderer.SetScissor(LogicalRect{rect});
}
void Window::PushScissor(Rect rect)
{
    impl_->renderer.PushScissor(LogicalRect{rect});
}
void Window::PopScissor()
{
    impl_->renderer.PopScissor();
}
void Window::ClearScissor()
{
    impl_->renderer.ClearScissor();
}
void Window::ClearRect(Rect rect)
{
    impl_->renderer.ClearRect(LogicalRect{rect});
}
void Window::DrawRoundedRect(Rect rect, CornerRadii radii, Color fill, Color border, float thickness)
{
    impl_->renderer.DrawRoundedRect(LogicalRect{rect}, radii, fill, border, thickness);
}
void Window::DrawRoundedOutline(Rect rect, float radius, Color color, float thickness)
{
    impl_->renderer.DrawRoundedOutline(LogicalRect{rect}, radius, color, thickness);
}
void Window::DrawRoundedOutline(Rect rect, CornerRadii radii, Color color, float thickness)
{
    impl_->renderer.DrawRoundedOutline(LogicalRect{rect}, radii, color, thickness);
}
void Window::DrawShadow(Rect rect, float radius, Color color, float spread)
{
    impl_->renderer.DrawShadow(LogicalRect{rect}, radius, color, spread);
}
void Window::DrawShadow(Rect rect, CornerRadii radii, Color color, float spread)
{
    impl_->renderer.DrawShadow(LogicalRect{rect}, radii, color, spread);
}
void Window::RemoveTextCache(std::string_view text, float font_size)
{
    impl_->SynchronizeScale("RemoveTextCache").RemoveTextCache(text, font_size);
}
bool Window::IsFontCached(std::string_view text, float font_size)
{
    return impl_->SynchronizeScale("IsFontCached").IsFontCached(text, font_size);
}
float Window::GetTextWidth(std::string_view text, float font_size)
{
    return impl_->SynchronizeScale("GetTextWidth").GetTextWidth(text, font_size);
}
float Window::GetLineHeight(float font_size)
{
    return impl_->SynchronizeScale("GetLineHeight").GetLineHeight(font_size);
}
LineMetrics Window::GetLineMetrics(float font_size)
{
    return impl_->SynchronizeScale("GetLineMetrics").GetLineMetrics(font_size);
}
TextInkBounds Window::GetTextInkBounds(std::string_view text, float font_size)
{
    return impl_->SynchronizeScale("GetTextInkBounds").GetTextInkBounds(text, font_size);
}
float Window::GetDisplayScale() const
{
    return GetNativeDisplayScale(GetNativeHandle());
}
Rect Window::GetTitlebarRegion() const
{
    return impl_->events.GetTitlebarRegion();
}
WindowBackdropOptions Window::GetBackdrop() const
{
    return impl_->backdrop_options_;
}

RenderStats Window::GetRenderStats() const
{
    return impl_->renderer.GetRenderStats();
}

std::vector<std::uint8_t> Window::ReadPixels(PixelRegion region) const
{
    return impl_->renderer.ReadPixels(region);
}

std::size_t Window::GetDroppedEventCount() const noexcept
{
    return impl_->events.GetDroppedEventCount();
}

bool Window::IsDrawingUsable() const noexcept
{
    return impl_->renderer.IsUsable();
}

bool Window::NeedsPresentationRetry() const
{
    return impl_->renderer.NeedsPresentationRetry();
}

PixelSize Window::GetPixelSize() const
{
    return GetWindowFramebufferSize(impl_->window.get());
}

PixelSize GetWindowFramebufferSize(GLFWwindow* window)
{
    PixelSize size;
    CallWindowApi("glfwGetFramebufferSize", &glfwGetFramebufferSize, window, &size.width, &size.height);
    return size;
}
}
