// window.cpp - 窗口（仿 visual_ui 的一职责一文件）

#include "cocoa_native.hpp"
#include "platform.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace platform
{
namespace
{
// 窗口尺寸：工作区四周留边并设上限，避免超出屏幕
// Window size: margins around the work area with an upper cap
constexpr float kMarginX = 80.0f;
constexpr float kMarginY = 120.0f;
constexpr int kMaxWindowWidth = 1280;
constexpr int kMaxWindowHeight = 800;
} // namespace

Window::Window(const char* title)
{
    if (!glfwInit())
        throw std::runtime_error("Cannot initialize GLFW");

    const Rect area = WorkArea();
    const int width = (int)std::min(area.w - kMarginX, (float)kMaxWindowWidth);
    const int height = (int)std::min(area.h - kMarginY, (float)kMaxWindowHeight);

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    // 保留 Retina framebuffer：drawable 按物理像素创建，避免整体画面被非整数倍放大而发虚
    // Keep the Retina framebuffer so the drawable matches physical pixels
    glfwWindowHint(GLFW_DECORATED, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_FLOATING, GLFW_FALSE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    window_ = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!window_)
    {
        glfwTerminate();
        throw std::runtime_error("Cannot create the window");
    }

    glfwSetWindowPos(window_, (int)(area.x + (area.w - (float)width) * 0.5f),
                     (int)(area.y + (area.h - (float)height) * 0.5f));

    // 原生细节（透明标题栏、红绿灯、输入法锚点）由 CocoaWindow 拥有。
    // 构造中途失败时析构函数不会运行，所以这里先手工回滚已获取的 GLFW 资源。
    // Native chrome belongs to CocoaWindow. A failed constructor does not run the
    // destructor, so roll back the GLFW resources by hand.
    try
    {
        cocoa_window_ = std::make_unique<CocoaWindow>(window_);
    }
    catch (...)
    {
        glfwDestroyWindow(window_);
        window_ = nullptr;
        glfwTerminate();
        throw;
    }
}

Window::~Window()
{
    // 先拆原生视图，再销毁 GLFW 窗口，最后终止 GLFW
    // Tear down the native view first, then the GLFW window, then GLFW itself
    cocoa_window_.reset();
    if (window_)
        glfwDestroyWindow(window_);
    glfwTerminate();
}

void* Window::NativeHandle() const
{
    return cocoa_window_ ? cocoa_window_->NativeWindow() : nullptr;
}

bool Window::ShouldClose() const
{
    return window_ != nullptr && glfwWindowShouldClose(window_);
}

void Window::PollEvents()
{
    glfwPollEvents();
}
void Window::WaitEventsTimeout(double seconds)
{
    glfwWaitEventsTimeout(seconds);
}
void Window::Show()
{
    glfwShowWindow(window_);
}

void Window::GetSize(int& width, int& height) const
{
    glfwGetWindowSize(window_, &width, &height);
}

void Window::GetFramebufferSize(int& width, int& height) const
{
    glfwGetFramebufferSize(window_, &width, &height);
}

void Window::Drag(float x, float y)
{
    if (cocoa_window_)
        cocoa_window_->Drag(x, y);
}

void Window::SetImeRect(float x, float y, float width, float height)
{
    if (cocoa_window_)
        cocoa_window_->SetImeRect(x, y, width, height);
}

Rect WorkArea()
{
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (!mode)
        return {0.0f, 0.0f, 1280.0f, 720.0f};

    int x = 0;
    int y = 0;
    glfwGetMonitorPos(monitor, &x, &y);
    return {(float)x, (float)y, (float)mode->width, (float)mode->height};
}

void OpenUrl(const char* url)
{
    if (!url || !*url)
        return;
#if defined(__APPLE__)
    const std::string command = std::string("open \"") + url + "\"";
#else
    const std::string command = std::string("xdg-open \"") + url + "\"";
#endif
    std::system(command.c_str());
}

void ShowError(const char* title, const char* message)
{
    std::fprintf(stderr, "[ERROR] %s: %s\n", title, message);
}
} // namespace platform
