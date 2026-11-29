#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <array>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include "window.hpp"

namespace vk_window_lib
{
static LogicalPoint ToLogicalCursorPosition(double x, double y)
{
    return LogicalPoint{{static_cast<float>(x), static_cast<float>(y)}};
}

/** @brief Explicitly maps logical keys to GLFW, allowing the public enum order to change. */
constexpr std::array kKeyBindings{std::pair{Key::Escape, GLFW_KEY_ESCAPE},
                                  std::pair{Key::Space, GLFW_KEY_SPACE},
                                  std::pair{Key::Enter, GLFW_KEY_ENTER},
                                  std::pair{Key::Left, GLFW_KEY_LEFT},
                                  std::pair{Key::Right, GLFW_KEY_RIGHT},
                                  std::pair{Key::Up, GLFW_KEY_UP},
                                  std::pair{Key::Down, GLFW_KEY_DOWN},
                                  std::pair{Key::A, GLFW_KEY_A},
                                  std::pair{Key::D, GLFW_KEY_D},
                                  std::pair{Key::S, GLFW_KEY_S},
                                  std::pair{Key::W, GLFW_KEY_W},
                                  std::pair{Key::B, GLFW_KEY_B},
                                  std::pair{Key::C, GLFW_KEY_C},
                                  std::pair{Key::E, GLFW_KEY_E},
                                  std::pair{Key::F, GLFW_KEY_F},
                                  std::pair{Key::G, GLFW_KEY_G},
                                  std::pair{Key::H, GLFW_KEY_H},
                                  std::pair{Key::I, GLFW_KEY_I},
                                  std::pair{Key::J, GLFW_KEY_J},
                                  std::pair{Key::K, GLFW_KEY_K},
                                  std::pair{Key::L, GLFW_KEY_L},
                                  std::pair{Key::M, GLFW_KEY_M},
                                  std::pair{Key::N, GLFW_KEY_N},
                                  std::pair{Key::O, GLFW_KEY_O},
                                  std::pair{Key::P, GLFW_KEY_P},
                                  std::pair{Key::Q, GLFW_KEY_Q},
                                  std::pair{Key::R, GLFW_KEY_R},
                                  std::pair{Key::T, GLFW_KEY_T},
                                  std::pair{Key::U, GLFW_KEY_U},
                                  std::pair{Key::V, GLFW_KEY_V},
                                  std::pair{Key::X, GLFW_KEY_X},
                                  std::pair{Key::Y, GLFW_KEY_Y},
                                  std::pair{Key::Z, GLFW_KEY_Z},
                                  std::pair{Key::Zero, GLFW_KEY_0},
                                  std::pair{Key::One, GLFW_KEY_1},
                                  std::pair{Key::Two, GLFW_KEY_2},
                                  std::pair{Key::Three, GLFW_KEY_3},
                                  std::pair{Key::Four, GLFW_KEY_4},
                                  std::pair{Key::Five, GLFW_KEY_5},
                                  std::pair{Key::Six, GLFW_KEY_6},
                                  std::pair{Key::Seven, GLFW_KEY_7},
                                  std::pair{Key::Eight, GLFW_KEY_8},
                                  std::pair{Key::Nine, GLFW_KEY_9},
                                  std::pair{Key::Tab, GLFW_KEY_TAB},
                                  std::pair{Key::Backspace, GLFW_KEY_BACKSPACE},
                                  std::pair{Key::Insert, GLFW_KEY_INSERT},
                                  std::pair{Key::Delete, GLFW_KEY_DELETE},
                                  std::pair{Key::Home, GLFW_KEY_HOME},
                                  std::pair{Key::End, GLFW_KEY_END},
                                  std::pair{Key::PageUp, GLFW_KEY_PAGE_UP},
                                  std::pair{Key::PageDown, GLFW_KEY_PAGE_DOWN},
                                  std::pair{Key::LeftShift, GLFW_KEY_LEFT_SHIFT},
                                  std::pair{Key::RightShift, GLFW_KEY_RIGHT_SHIFT},
                                  std::pair{Key::LeftControl, GLFW_KEY_LEFT_CONTROL},
                                  std::pair{Key::RightControl, GLFW_KEY_RIGHT_CONTROL},
                                  std::pair{Key::LeftAlt, GLFW_KEY_LEFT_ALT},
                                  std::pair{Key::RightAlt, GLFW_KEY_RIGHT_ALT},
                                  std::pair{Key::LeftSuper, GLFW_KEY_LEFT_SUPER},
                                  std::pair{Key::RightSuper, GLFW_KEY_RIGHT_SUPER},
                                  std::pair{Key::F1, GLFW_KEY_F1},
                                  std::pair{Key::F2, GLFW_KEY_F2},
                                  std::pair{Key::F3, GLFW_KEY_F3},
                                  std::pair{Key::F4, GLFW_KEY_F4},
                                  std::pair{Key::F5, GLFW_KEY_F5},
                                  std::pair{Key::F6, GLFW_KEY_F6},
                                  std::pair{Key::F7, GLFW_KEY_F7},
                                  std::pair{Key::F8, GLFW_KEY_F8},
                                  std::pair{Key::F9, GLFW_KEY_F9},
                                  std::pair{Key::F10, GLFW_KEY_F10},
                                  std::pair{Key::F11, GLFW_KEY_F11},
                                  std::pair{Key::F12, GLFW_KEY_F12},
                                  std::pair{Key::Apostrophe, GLFW_KEY_APOSTROPHE},
                                  std::pair{Key::Comma, GLFW_KEY_COMMA},
                                  std::pair{Key::Minus, GLFW_KEY_MINUS},
                                  std::pair{Key::Period, GLFW_KEY_PERIOD},
                                  std::pair{Key::Slash, GLFW_KEY_SLASH},
                                  std::pair{Key::Semicolon, GLFW_KEY_SEMICOLON},
                                  std::pair{Key::Equal, GLFW_KEY_EQUAL},
                                  std::pair{Key::LeftBracket, GLFW_KEY_LEFT_BRACKET},
                                  std::pair{Key::Backslash, GLFW_KEY_BACKSLASH},
                                  std::pair{Key::RightBracket, GLFW_KEY_RIGHT_BRACKET},
                                  std::pair{Key::Grave, GLFW_KEY_GRAVE_ACCENT}};
constexpr std::array kButtonBindings{std::pair{MouseButton::Left, GLFW_MOUSE_BUTTON_LEFT}, std::pair{MouseButton::Right, GLFW_MOUSE_BUTTON_RIGHT},
                                     std::pair{MouseButton::Middle, GLFW_MOUSE_BUTTON_MIDDLE}};

/** @brief Checks at compile time that the mapping covers every public enum value and that logical entries and native codes are each unique. */
template <class Enum, size_t N> constexpr bool HasCompleteInputBindings(const std::array<std::pair<Enum, int>, N>& bindings)
{
    if (N != static_cast<size_t>(Enum::Count)) return false;

    std::array<bool, static_cast<size_t>(Enum::Count)> seen{};
    for (size_t i = 0; i < N; ++i)
    {
        const auto index = static_cast<size_t>(bindings[i].first);

        if (index >= seen.size() || seen[index]) return false;

        seen[index] = true;
        for (size_t j = 0; j < i; ++j)
        {
            if (bindings[j].second == bindings[i].second) return false;
        }
    }
    return true;
}
static_assert(HasCompleteInputBindings(kKeyBindings));
static_assert(HasCompleteInputBindings(kButtonBindings));

void WindowEvents::BindNativeCallbacks()
{
    CallWindowApi("glfwSetWindowUserPointer", &glfwSetWindowUserPointer, window_, this);
    CallWindowApi("glfwSetKeyCallback", &glfwSetKeyCallback, window_, DispatchNativeCallback<&WindowEvents::OnKey, int, int, int, int>);
    CallWindowApi("glfwSetMouseButtonCallback", &glfwSetMouseButtonCallback, window_,
                  DispatchNativeCallback<&WindowEvents::OnMouseButton, int, int, int>);
    CallWindowApi("glfwSetCharCallback", &glfwSetCharCallback, window_, DispatchNativeCallback<&WindowEvents::OnCharacter, unsigned int>);
    CallWindowApi("glfwSetScrollCallback", &glfwSetScrollCallback, window_, DispatchNativeCallback<&WindowEvents::OnScroll, double, double>);
    CallWindowApi("glfwSetCursorEnterCallback", &glfwSetCursorEnterCallback, window_, DispatchNativeCallback<&WindowEvents::OnCursorEnter, int>);
    CallWindowApi("glfwSetWindowCloseCallback", &glfwSetWindowCloseCallback, window_, DispatchNativeCallback<&WindowEvents::OnClose>);
    CallWindowApi("glfwSetWindowPosCallback", &glfwSetWindowPosCallback, window_, DispatchNativeCallback<&WindowEvents::OnMove, int, int>);
    CallWindowApi("glfwSetWindowSizeCallback", &glfwSetWindowSizeCallback, window_, DispatchNativeCallback<&WindowEvents::OnResize, int, int>);
    CallWindowApi("glfwSetWindowMaximizeCallback", &glfwSetWindowMaximizeCallback, window_, DispatchNativeCallback<&WindowEvents::OnMaximize, int>);
    CallWindowApi("glfwSetWindowFocusCallback", &glfwSetWindowFocusCallback, window_, DispatchNativeCallback<&WindowEvents::OnFocus, int>);
    CallWindowApi("glfwSetCursorPosCallback", &glfwSetCursorPosCallback, window_, DispatchNativeCallback<&WindowEvents::OnCursor, double, double>);
    CallWindowApi("glfwSetWindowRefreshCallback", &glfwSetWindowRefreshCallback, window_, DispatchNativeCallback<&WindowEvents::OnRefresh>);
    CallWindowApi("glfwSetFramebufferSizeCallback", &glfwSetFramebufferSizeCallback, window_,
                  DispatchNativeCallback<&WindowEvents::OnFramebufferSize, int, int>);
    CallWindowApi("glfwSetWindowIconifyCallback", &glfwSetWindowIconifyCallback, window_, DispatchNativeCallback<&WindowEvents::OnIconify, int>);
    CallWindowApi("glfwSetWindowContentScaleCallback", &glfwSetWindowContentScaleCallback, window_,
                  DispatchNativeCallback<&WindowEvents::OnContentScale, float, float>);
}

WindowEvents::WindowEvents(Window& owner, GLFWwindow* window, Renderer& renderer, std::size_t event_queue_capacity)
    : owner_(owner), window_(window), renderer_(renderer), events_(event_queue_capacity)
{
}

WindowEvents::~WindowEvents()
{
    UnbindNativeCallbacks();
}

void WindowEvents::UnbindNativeCallbacks() noexcept
{
    if (!window_) return;

    glfwSetKeyCallback(window_, nullptr);
    glfwSetMouseButtonCallback(window_, nullptr);
    glfwSetCharCallback(window_, nullptr);
    glfwSetScrollCallback(window_, nullptr);
    glfwSetCursorEnterCallback(window_, nullptr);
    glfwSetWindowCloseCallback(window_, nullptr);
    glfwSetWindowPosCallback(window_, nullptr);
    glfwSetWindowSizeCallback(window_, nullptr);
    glfwSetWindowMaximizeCallback(window_, nullptr);
    glfwSetWindowFocusCallback(window_, nullptr);
    glfwSetCursorPosCallback(window_, nullptr);
    glfwSetWindowRefreshCallback(window_, nullptr);
    glfwSetFramebufferSizeCallback(window_, nullptr);
    glfwSetWindowIconifyCallback(window_, nullptr);
    glfwSetWindowContentScaleCallback(window_, nullptr);
    glfwSetWindowUserPointer(window_, nullptr);
}

void WindowEvents::OnKey(int key, int, int action, int mods)
{
    for (const auto& [identifier, native_code] : kKeyBindings)
    {
        if (native_code != key) continue;

        input_.RecordKey(identifier, action == GLFW_PRESS, action == GLFW_RELEASE);

        WindowEventType type = WindowEventType::KeyPress;

        if (action == GLFW_RELEASE) type = WindowEventType::KeyRelease;

        EnqueueEvent(
            {.type = type,
             .position = GetEventPosition(),
             .key = identifier,
             .modifiers = {(mods & GLFW_MOD_SHIFT) != 0, (mods & GLFW_MOD_CONTROL) != 0, (mods & GLFW_MOD_ALT) != 0, (mods & GLFW_MOD_SUPER) != 0},
             .repeat = action == GLFW_REPEAT});
        return;
    }
}

void WindowEvents::OnMouseButton(int button, int action, int)
{
    for (const auto& [identifier, native_code] : kButtonBindings)
    {
        if (native_code != button) continue;

        input_.RecordMouseButton(identifier, action == GLFW_PRESS, action == GLFW_RELEASE);

        WindowEventType type = WindowEventType::MouseRelease;

        if (action == GLFW_PRESS) type = WindowEventType::MousePress;

        const Point position = GetEventPosition();
        EnqueueEvent({.type = type, .position = position, .button = identifier});

        if (action == GLFW_PRESS && identifier == MouseButton::Left) BeginTitlebarInteraction(position);

        return;
    }
}

void WindowEvents::OnCharacter(unsigned int codepoint)
{
    const auto character = static_cast<char32_t>(codepoint);
    input_.RecordText(character);
    EnqueueEvent({.type = WindowEventType::TextInput, .codepoint = character});
}

void WindowEvents::OnScroll(double x, double y)
{
    const bool precise = IsPreciseScrollEvent();

    // GLFW's Cocoa backend scales precise scroll deltas by 0.1 first; this restores the native logical points.
    float scale = 1.0f;

    if (precise) scale = 10.0f;

    const Point scroll{static_cast<float>(x) * scale, static_cast<float>(y) * scale};
    input_.RecordScroll(scroll);
    EnqueueEvent({.type = WindowEventType::Scroll, .position = GetEventPosition(), .scroll = scroll, .precise = precise});
}

void WindowEvents::OnFocus(int focused)
{
    if (!focused) input_.ClearPendingInput();

    WindowEventType type = WindowEventType::FocusLost;

    if (focused) type = WindowEventType::FocusGained;

    EnqueueEvent({.type = type});
}

void WindowEvents::OnCursor(double x, double y)
{
    EnqueueEvent({.type = WindowEventType::PointerMove, .position = ToLogicalCursorPosition(x, y).value});
}

void WindowEvents::OnContentScale(float x, float y)
{
    EnqueueEvent({.type = WindowEventType::ContentScaleChanged, .content_scale = {x, y}});
    EnqueueEvent({.type = WindowEventType::Refresh});
}

void WindowEvents::SetLiveResizeCallback(std::function<void()> callback)
{
    live_resize_callback_ = std::move(callback);
}

void WindowEvents::MaybeInvokeLiveResizeCallback()
{
    if (event_error_ || !live_resize_callback_ || invoking_live_resize_ || !IsNativeWindowLiveResizing(owner_.GetNativeHandle())) return;

    invoking_live_resize_ = true;
    try
    {
        live_resize_callback_();
    }
    catch (...)
    {
        DeferError(std::current_exception());
    }
    invoking_live_resize_ = false;
}

void WindowEvents::OnFramebufferSize(int width, int height)
{
    EnqueueEvent({.type = WindowEventType::FramebufferResized, .pixel_size = {width, height}});
    MaybeInvokeLiveResizeCallback();
}

void WindowEvents::OnRefresh()
{
    EnqueueEvent({.type = WindowEventType::Refresh});
}

void WindowEvents::OnCursorEnter(int entered)
{
    WindowEventType type = WindowEventType::PointerLeave;
    if (entered) type = WindowEventType::PointerEnter;

    EnqueueEvent({.type = type});
}

void WindowEvents::OnClose()
{
    EnqueueEvent({.type = WindowEventType::CloseRequested});
}

void WindowEvents::OnMove(int x, int y)
{
    EnqueueEvent({.type = WindowEventType::Moved, .window_position = {static_cast<float>(x), static_cast<float>(y)}});
}

void WindowEvents::OnResize(int width, int height)
{
    EnqueueEvent({.type = WindowEventType::Resized, .size = ToLogicalSize(width, height)});
}

void WindowEvents::OnMaximize(int maximized)
{
    WindowEventType type = WindowEventType::Unmaximized;
    if (maximized) type = WindowEventType::Maximized;

    EnqueueEvent({.type = type});
}

void WindowEvents::OnIconify(int iconified)
{
    WindowEventType type = WindowEventType::Restored;

    if (iconified) type = WindowEventType::Minimized;

    EnqueueEvent({.type = type});
}

Point WindowEvents::GetEventPosition() const
{
    double x = 0, y = 0;
    const auto native_window = CallWindowApi("glfwGetCocoaWindow", &glfwGetCocoaWindow, window_);

    if (!TryGetPointerEventPosition(native_window, x, y)) return GetLogicalCursorPosition().value;

    return ToLogicalCursorPosition(x, y).value;
}

LogicalPoint WindowEvents::GetLogicalCursorPosition() const
{
    double x = 0, y = 0;
    CallWindowApi("glfwGetCursorPos", &glfwGetCursorPos, window_, &x, &y);
    return ToLogicalCursorPosition(x, y);
}

void WindowEvents::PublishInputSnapshot() noexcept
{
    input_.PublishSnapshot();
}

bool WindowEvents::PollEvent(WindowEvent& event)
{
    return events_.Pop(event);
}

std::optional<WindowEvent> WindowEvents::PollEvent()
{
    WindowEvent event;

    if (!events_.Pop(event)) return std::nullopt;

    return event;
}

void WindowEvents::RequestClose()
{
    EnqueueEvent({.type = WindowEventType::CloseRequested});
}

std::size_t WindowEvents::GetDroppedEventCount() const noexcept
{
    return events_.DroppedCount();
}

void WindowEvents::SetTitlebarRegion(Rect region) noexcept
{
    titlebar_region_ = region;
}

Rect WindowEvents::GetTitlebarRegion() const noexcept
{
    return titlebar_region_;
}

void WindowEvents::SynchronizeDrawableSize()
{
    renderer_.SetDrawableSize(GetWindowFramebufferSize(window_));
}

void WindowEvents::EnqueueEvent(const WindowEvent& event)
{
    if (event_error_) return;

    events_.Push(event);
}

void WindowEvents::BeginTitlebarInteraction(Point position)
{
    if (event_error_ || !titlebar_region_.Contains(position.x, position.y)) return;

    // The custom title bar reuses AppKit window dragging and system double-click behavior, which must start inside a native event context.
    void* native_window = owner_.GetNativeHandle();

    // A double click performs the system title bar action; dragging is taken over by AppKit and may swallow mouseUp.
    // The release state is filled in afterwards.
    if (IsCurrentEventDoubleClick(native_window)) PerformNativeTitlebarDoubleClick(native_window);

    else if (BeginNativeWindowDrag(native_window)) input_.RecordMouseButton(MouseButton::Left, false, true);
}

void WindowEvents::DeferError(std::exception_ptr error) noexcept
{
    if (!event_error_) event_error_ = std::move(error);
}

std::exception_ptr WindowEvents::TakeEventError() noexcept
{
    return std::exchange(event_error_, {});
}

std::u32string_view WindowEvents::GetTextInput() const
{
    return input_.GetTextInput();
}

Point WindowEvents::GetCursorPosition() const
{
    return GetLogicalCursorPosition().value;
}

Point WindowEvents::GetScrollDelta() const
{
    return input_.GetScrollDelta();
}

const ButtonState& WindowEvents::GetKeyState(Key key) const
{
    return input_.GetKeyState(key);
}

const ButtonState& WindowEvents::GetMouseButtonState(MouseButton button) const
{
    return input_.GetMouseButtonState(button);
}

}
