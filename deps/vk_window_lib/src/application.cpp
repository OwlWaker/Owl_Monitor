#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <string>
#include <thread>
#include <vector>

#include <vk_window_lib/application.hpp>

#include "platform.hpp"
#include "window.hpp"

namespace vk_window_lib
{
WindowError::WindowError(const std::string& message, int code) : Error(message), code_(code) {}

int WindowError::GetCode() const noexcept
{
    return code_;
}

void CheckWindowApi(const char* operation)
{
    const char* description = nullptr;
    const int code = glfwGetError(&description);
    if (code != GLFW_NO_ERROR)
    {
        const char* message = description;

        if (!message) message = "Unknown window error";

        throw WindowError(std::string(operation) + ": " + message + " (GLFW " + std::to_string(code) + ")", code);
    }
}

static bool dispatching_events = false;

EventDispatchScope::EventDispatchScope() noexcept : was_dispatching_(std::exchange(dispatching_events, true)) {}

EventDispatchScope::~EventDispatchScope()
{
    dispatching_events = was_dispatching_;
}

void EventDispatchScope::RequireWindowDestructionAllowed() noexcept
{
    if (!dispatching_events) return;

    std::fputs("vk_window_lib: Destroy Window after native event dispatch. Handle CloseRequested in the main loop.\n", stderr);
    std::terminate();
}

static void RequireIdleEventLoop()
{
    if (dispatching_events) throw UsageError("Cannot poll or wait for events during event dispatch");
}

struct Runtime::State
{
    State()
    {
        if (!glfwInit())
        {
            CheckWindowApi("glfwInit");
            throw Error("Cannot initialize GLFW");
        }
        try
        {
            CheckWindowApi("glfwInit");
            observer.reset(CreateApplicationObserver(Application::Wake));
        }
        catch (...)
        {
            glfwTerminate();
            throw;
        }
    }
    ~State()
    {
        // Restore the GLFW application delegate before terminating the GLFW runtime.
        observer.reset();
        glfwTerminate();
    }

    std::unique_ptr<void, decltype(&DestroyApplicationObserver)> observer{nullptr, DestroyApplicationObserver};
    std::vector<WindowEvents*> windows;
    const std::thread::id owner_thread = std::this_thread::get_id();
};

Runtime::Runtime()
{
    // The global entry point looks up the runtime through a weak reference; the windows and Application determine its actual lifetime.
    static std::weak_ptr<State> current;
    state_ = current.lock();
    if (!state_)
    {
        state_ = std::make_shared<State>();
        current = state_;
    }
}

bool Runtime::IsQuitRequested() const
{
    return IsApplicationQuitRequested(state_->observer.get());
}

void Runtime::RegisterWindow(WindowEvents& window)
{
    RequireMainThread();
    state_->windows.push_back(&window);
}

void Runtime::RequireMainThread() const
{
    if (std::this_thread::get_id() != state_->owner_thread) throw UsageError("Window events must be used on the main thread");
}

void Runtime::UnregisterWindow(WindowEvents& window) noexcept
{
    const auto entry = std::ranges::find(state_->windows, &window);

    if (entry != state_->windows.end()) state_->windows.erase(entry);
}

void Runtime::WaitEvents(std::optional<double> timeout) const
{
    RequireMainThread();
    RequireIdleEventLoop();
    const EventDispatchScope dispatch;

    if (!timeout) CallWindowApi("glfwWaitEvents", &glfwWaitEvents);

    else CallWindowApi("glfwWaitEventsTimeout", &glfwWaitEventsTimeout, *timeout);
}

void Runtime::PollEventsAndPublishInput() const
{
    RequireMainThread();
    RequireIdleEventLoop();
    const EventDispatchScope dispatch;
    std::exception_ptr first_error;
    try
    {
        CallWindowApi("glfwPollEvents", &glfwPollEvents);
    }
    catch (...)
    {
        first_error = std::current_exception();
    }
    // Publish all snapshots first so a size synchronization or callback failure in one window cannot block input for the others.
    for (auto* window : state_->windows)
    {
        window->PublishInputSnapshot();
    }
    for (auto* window : state_->windows)
    {
        try
        {
            window->SynchronizeDrawableSize();

            // When an exception is already pending this round, keep other windows' deferred errors for a later poll.
            if (!first_error) first_error = window->TakeEventError();
        }
        catch (...)
        {
            if (!first_error) first_error = std::current_exception();
        }
    }

    if (first_error) std::rethrow_exception(first_error);
}

struct Application::Impl
{
    Runtime runtime;
};
Application::Application() : impl_(std::make_unique<Impl>()) {}
Application::~Application() = default;
bool Application::PollEvents()
{
    impl_->runtime.PollEventsAndPublishInput();
    return !IsQuitRequested();
}
bool Application::IsQuitRequested() const
{
    return impl_->runtime.IsQuitRequested();
}
void Application::WaitEvents() const
{
    impl_->runtime.WaitEvents(std::nullopt);
}
void Application::WaitEvents(double seconds) const
{
    if (!std::isfinite(seconds) || seconds <= 0) throw UsageError("Event wait duration must be finite and positive");

    impl_->runtime.WaitEvents(seconds);
}
void Application::Wake() noexcept
{
    glfwPostEmptyEvent();
    (void)glfwGetError(nullptr);
}
double Application::Now()
{
    return CallWindowApi("glfwGetTime", &glfwGetTime);
}
std::optional<int> Application::GetPrimaryRefreshRate()
{
    auto* monitor = CallWindowApi("glfwGetPrimaryMonitor", &glfwGetPrimaryMonitor);

    if (!monitor) return std::nullopt;

    const auto* mode = CallWindowApi("glfwGetVideoMode", &glfwGetVideoMode, monitor);

    if (!mode) return std::nullopt;

    return mode->refreshRate;
}
Rect Application::GetPrimaryWorkArea()
{
    auto* monitor = CallWindowApi("glfwGetPrimaryMonitor", &glfwGetPrimaryMonitor);

    if (!monitor) throw Error("Cannot query the primary monitor");

    int x = 0, y = 0, width = 0, height = 0;
    CallWindowApi("glfwGetMonitorWorkarea", &glfwGetMonitorWorkarea, monitor, &x, &y, &width, &height);

    if (width <= 0 || height <= 0) throw Error("Invalid primary monitor work area");

    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height)};
}
}
