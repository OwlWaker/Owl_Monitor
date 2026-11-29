#pragma once

#define GLFW_INCLUDE_NONE
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <GLFW/glfw3.h>

#include <vk_window_lib/application.hpp>

#include "event_queue.hpp"
#include "input.hpp"
#include "platform.hpp"
#include "renderer.hpp"

namespace vk_window_lib
{
/** @brief Reads and clears the current thread's GLFW error immediately.
 * @exception WindowError GLFW reported an error. The exception contains the call name and original error code. */
void CheckWindowApi(const char* operation);

/** @brief Calls a GLFW function and checks its thread error immediately, preserving the original return value. */
template <class Function, class... Args> auto CallWindowApi(const char* operation, Function function, Args&&... args)
{
    if constexpr (std::is_void_v<std::invoke_result_t<Function, Args...>>)
    {
        std::invoke(function, std::forward<Args>(args)...);
        /** @brief Reads and clears the current thread's GLFW error immediately.
         * @exception WindowError GLFW reported an error. The exception contains the call name and original error code. */
        CheckWindowApi(operation);
    }
    else
    {
        auto result = std::invoke(function, std::forward<Args>(args)...);
        /** @brief Reads and clears the current thread's GLFW error immediately.
         * @exception WindowError GLFW reported an error. The exception contains the call name and original error code. */
        CheckWindowApi(operation);
        return result;
    }
}

/** @brief Records and restores the native event dispatch context, preventing event loop reentry or window destruction during dispatch. */
class EventDispatchScope
{
  public:
    /** @brief Records and restores the native event dispatch context. */
    EventDispatchScope() noexcept;
    EventDispatchScope(const EventDispatchScope&) = delete;
    /** @brief Restores the outer dispatch flag. */
    ~EventDispatchScope();
    EventDispatchScope& operator=(const EventDispatchScope&) = delete;

    /** @brief If window destruction starts during native event dispatch, prints a diagnostic and terminates the process. */
    static void RequireWindowDestructionAllowed() noexcept;

  private:
    bool was_dispatching_;
};

class WindowEvents;

/** @brief Owns the GLFW runtime shared by all Application and Window instances. */
class Runtime
{
  public:
    /** @brief Owns the GLFW runtime shared by all Application and Window instances. */
    Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    /** @brief Adds an initialized window to the global snapshot publication list. */
    void RegisterWindow(WindowEvents& window);
    /** @brief Removes a window being destroyed so later polls no longer access it. */
    void UnregisterWindow(WindowEvents& window) noexcept;
    /** @brief Pumps GLFW events, publishes input for all windows and finally reports the first pending exception. */
    void PollEventsAndPublishInput() const;
    /** @brief Waits for GLFW events; an empty timeout means no time limit. Waiting never publishes snapshots. */
    void WaitEvents(std::optional<double> timeout) const;
    /** @brief Rejects event loop calls from threads other than the creator. @exception UsageError The current thread did not create the runtime. */
    void RequireMainThread() const;

    /** @brief Reads the quit flag recorded by the native application observer. */
    bool IsQuitRequested() const;

  private:
    struct State;

    std::shared_ptr<State> state_;
};

/** @brief Deleter that releases a GLFW window on its owning main thread. */
struct DestroyWindow
{
    void operator()(GLFWwindow* window) const noexcept;
};

/** @brief Returns the current framebuffer size in integer pixels. */
PixelSize GetWindowFramebufferSize(GLFWwindow* window);
/** @brief Converts GLFW's integer content-area size to a public floating-point logical size. */
Size ToLogicalSize(int width, int height);

/** @brief Connects one window's GLFW callbacks, event queue and input snapshots. */
class WindowEvents
{
  public:
    /** @brief Stores the owning window, native handle and renderer. Native callbacks are installed by BindNativeCallbacks. */
    WindowEvents(Window& owner, GLFWwindow* window, Renderer& renderer, std::size_t event_queue_capacity = 4096);
    WindowEvents(const WindowEvents&) = delete;
    /** @brief Unregisters the GLFW callbacks before releasing the state and native window. */
    ~WindowEvents();
    WindowEvents& operator=(const WindowEvents&) = delete;

    /** @brief Installs the GLFW callbacks and binds this object as the user pointer. */
    void BindNativeCallbacks();
    /** @brief Exposes pending keyboard, mouse, scroll and text input to this round's queries at once. */
    void PublishInputSnapshot() noexcept;
    /** @brief Synchronizes the current GLFW framebuffer pixel size to the Vulkan drawing target. */
    void SynchronizeDrawableSize();
    /** @brief Removes the front event; returns false when the queue is empty. */
    bool PollEvent(WindowEvent& event);
    /** @brief Removes the front event; returns an empty value when the queue is empty. */
    std::optional<WindowEvent> PollEvent();
    /** @brief Queues a close request in this window's event queue. */
    void RequestClose();
    /** @brief Returns the number of dropped events in the event queue. */
    std::size_t GetDroppedEventCount() const noexcept;
    /** @brief Sets or clears the native live-resize callback. */
    void SetLiveResizeCallback(std::function<void()> callback);

    /// @brief Maps a GLFW key to a logical key, updates pending state and dispatches KeyPress or KeyRelease.
    /// @param key GLFW key code.
    /// @param scancode GLFW scancode, unused by this implementation.
    /// @param action Press, release or system auto-repeat. Repeats only dispatch events.
    /// @param mods GLFW modifier key bit mask.
    void OnKey(int key, int scancode, int action, int mods);
    /** @brief Records a supported mouse button press or release and dispatches the matching event with the event position.
     * @param button GLFW mouse button code.
     * @param action Press or release.
     * @param mods GLFW modifier key bit mask; this callback does not place it in the event payload. */
    void OnMouseButton(int button, int action, int mods);
    /** @brief Writes the Unicode codepoint submitted by GLFW to the input buffer and dispatches TextInput. */
    void OnCharacter(unsigned int codepoint);
    /** @brief Dispatches Scroll and accumulates the delta. Cocoa precise scrolling is restored to logical points, wheel steps are kept. */
    void OnScroll(double x, double y);
    /** @brief Dispatches focus gain or loss. Pending input is cleared when focus is lost. */
    void OnFocus(int focused);
    /** @brief Dispatches PointerMove with the in-window logical coordinates provided by GLFW. */
    void OnCursor(double x, double y);
    /** @brief Dispatches ContentScaleChanged, then queues one Refresh. */
    void OnContentScale(float x_scale, float y_scale);
    /** @brief Queues FramebufferResized carrying the physical pixel size. */
    void OnFramebufferSize(int width, int height);
    /** @brief Dispatches PointerEnter or PointerLeave depending on whether the pointer entered the content area. */
    void OnCursorEnter(int entered);
    /** @brief Queues Refresh when the native window needs redrawing. */
    void OnRefresh();
    /** @brief Queues CloseRequested. */
    void OnClose();
    /** @brief Dispatches Moved with the screen logical coordinates of the content area's top-left corner. */
    void OnMove(int x, int y);
    /** @brief Dispatches Resized with the new content-area logical width and height. */
    void OnResize(int width, int height);
    /** @brief Dispatches Maximized or Unmaximized from the current maximized flag. */
    void OnMaximize(int maximized);
    /** @brief Dispatches Minimized or Restored from the current minimized flag. */
    void OnIconify(int iconified);

    /** @brief Replaces the custom title bar's hit region. */
    void SetTitlebarRegion(Rect region) noexcept;
    /** @brief Returns the custom title bar's hit region. */
    Rect GetTitlebarRegion() const noexcept;

    /** @brief Borrows the most recently published Unicode input buffer. */
    std::u32string_view GetTextInput() const;

    /** @brief Returns the current pointer position relative to the content area in logical points. */
    Point GetCursorPosition() const;
    /** @brief Returns the total scroll delta from the most recently published round. */
    Point GetScrollDelta() const;
    /** @brief Takes and clears the first exception deferred across a GLFW callback boundary. */
    std::exception_ptr TakeEventError() noexcept;

    /** @brief Returns the most recently published logical key snapshot. */
    const ButtonState& GetKeyState(Key key) const;
    /** @brief Returns the most recently published mouse button snapshot. */
    const ButtonState& GetMouseButtonState(MouseButton button) const;

  private:
    /** @brief Finds the instance from the GLFW user pointer and invokes the member handler.
     * C callbacks cannot propagate exceptions, so the exception is saved for the global poll to rethrow. */
    template <auto Handler, class... Args> static void DispatchNativeCallback(GLFWwindow* handle, Args... args) noexcept
    {
        auto* events = static_cast<WindowEvents*>(glfwGetWindowUserPointer(handle));

        if (!events) return;

        const EventDispatchScope dispatch;
        try
        {
            (events->*Handler)(args...);
        }
        catch (...)
        {
            events->DeferError(std::current_exception());
        }
    }

    /** @brief Clears the GLFW callbacks and user pointer so a destructing instance is no longer accessed. */
    void UnbindNativeCallbacks() noexcept;
    /** @brief Appends an event, coalescing consecutive pointer moves, repeated refreshes and close requests. */
    void EnqueueEvent(const WindowEvent& event);
    /** @brief Starts custom title bar dragging or double-click behavior from the native mouse-down callback. */
    void BeginTitlebarInteraction(Point position);
    /** @brief Invokes the user draw callback synchronously from AppKit's live-resize size callback. */
    void MaybeInvokeLiveResizeCallback();
    /** @brief Stores the first pending exception for the event loop to report after publishing input snapshots. */
    void DeferError(std::exception_ptr error) noexcept;

    /** @brief Prefers the current AppKit event's logical position and falls back to GLFW's cursor position when needed. */
    Point GetEventPosition() const;
    /** @brief Reads GLFW's current cursor position in logical points. */
    LogicalPoint GetLogicalCursorPosition() const;

    Window& owner_;
    GLFWwindow* window_;
    Renderer& renderer_;
    InputState input_;
    EventQueue events_;
    std::function<void()> live_resize_callback_;
    bool invoking_live_resize_ = false;
    Rect titlebar_region_{};
    std::exception_ptr event_error_;
};

/** @brief Stores the runtime, GLFW window, renderer and event context in dependency order, releasing them in reverse order on destruction. */
struct Window::Impl
{
    Runtime runtime;
    std::unique_ptr<GLFWwindow, DestroyWindow> window;
    Renderer renderer;
    WindowEvents events;
    WindowSizeLimits size_limits_;
    Window& owner_;
    bool transparent_framebuffer_;
    std::unique_ptr<void, BackdropRelease> backdrop_;
    WindowBackdropOptions backdrop_options_{};

    Impl(Window& owner, const WindowOptions& options);

    /** @brief Binds native callbacks and applies initial window options after Window owns the implementation object. */
    void ConfigureNativeWindow(const WindowOptions& options);

    /** @brief Checks that the window is outside a frame, then synchronizes the current display scale to the renderer. */
    Renderer& SynchronizeScale(std::string_view operation);

    /** @brief Synchronizes the display scale and drawable size, then asks the renderer to begin a frame. */
    bool Redraw(Color background, std::optional<LogicalRect> region = std::nullopt);

    /** @brief Applies logical size limits to GLFW. A zero upper bound maps to GLFW_DONT_CARE. */
    void SetNativeSizeLimits(const WindowSizeLimits& limits);
    /** @brief Updates the native and library size limits and clamps the current size in windowed mode. */
    void ApplySizeLimits(const WindowSizeLimits& limits);
    /** @brief Shows the window and applies the requested activation policy. */
    void Show(bool activate);
    /** @brief Rejects operations only allowed in normal windowed mode. @exception UsageError The window is fullscreen. */
    void RequireWindowed() const;

    /** @brief Reads the NSWindow's system fullscreen state. */
    bool IsFullscreen() const;
    /** @brief Reads GLFW's window edge resize flag. */
    bool IsResizable() const;
    /** @brief Replaces and rebuilds the window backdrop; removes the existing view when options.material is None. */
    void ApplyBackdrop(const WindowBackdropOptions& options);

    /** @brief Gets the NSWindow pointer borrowed from GLFW. */
    void* GetNativeWindow() const;
    /** @brief Gets the NSWindow pointer borrowed from GLFW and checks for native call errors. */
    void* GetCheckedNativeWindow() const;
};

}
