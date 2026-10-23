// platform.hpp - 平台层声明：GLFW 窗口生命周期与输入状态。
// Platform layer declarations: GLFW window lifecycle and input state.

#pragma once

#include "core.hpp"

#include <memory>
#include <string>


// ============================================================================
// 输入 / Input
// ============================================================================

struct GLFWwindow;

namespace input
{

// 一帧内的键盘事件，供自绘文本框消费（ConsumeFrame 后清空）。
// 这里只报告"发生了什么"：文本与光标位置由控件自己持有。
// Keyboard events of one frame, consumed by the self-drawn text field; the state of
// the text/caret lives in the widget, not here.
struct KeyEvents
{
    std::string typed;       // 本帧输入的文本（UTF-8；输入法组词完成后给出结果）
    int backspace = 0;       // 退格次数
    int del = 0;             // 前向删除（Delete）次数
    int left = 0, right = 0; // 光标左/右移动次数
    bool home = false;       // 移到行首（Home / Cmd+←）
    bool end = false;        // 移到行尾（End / Cmd+→）
    bool escape = false;     // Esc
    bool enter = false;      // 回车（含小键盘）

    bool Any() const
    {
        return !typed.empty() || backspace || del || left || right || home || end || escape || enter;
    }
};

class InputState
{
  public:
    void Attach(GLFWwindow* window);
    void UpdateMouseState(GLFWwindow* window);
    void ConsumeFrame();

    // 键盘：由 GLFW 回调转发，只翻译成事件（含 Cmd+V 读剪贴板）
    // Keyboard: forwarded from the GLFW callbacks, Translated into events only
    void OnChar(unsigned int codepoint);
    void OnKey(GLFWwindow* window, int key, int action, int mods);

    void AddScroll(double yoffset);
    void MarkMouseMoved();

    double ScrollDelta() const;
    double MouseX() const;
    double MouseY() const;
    bool MouseDown() const;
    bool MousePressed() const;
    bool MouseMoved() const;
    const KeyEvents& Keys() const
    {
        return keys_;
    }

  private:
    double scroll_accum_ = 0.0;
    double mouse_x_ = 0.0;
    double mouse_y_ = 0.0;
    bool mouse_down_ = false;
    bool mouse_pressed_ = false;
    bool mouse_moved_ = false;
    bool prev_mouse_down_ = false;
    KeyEvents keys_;
};

} // namespace input

// ============================================================================
// 窗口 / Window
// ============================================================================

struct GLFWwindow;

namespace platform
{
class CocoaWindow;

// 应用主窗口：构造建出 GLFW 窗口与 macOS 原生窗口细节，析构按依赖逆序释放。
// 窗口对象独占 GLFW 生命周期，所以进程里只应该有一个；不再有全局 current_window。
// The application window owns the GLFW lifecycle and the Cocoa window chrome; there is
// no global "current window" any more.
class Window
{
  public:
    explicit Window(const char* title);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // 原生 GLFW 窗口（输入回调与事件轮询用）
    // The native GLFW window used by input callbacks and event polling
    GLFWwindow* Get() const
    {
        return window_;
    }

    // NSWindow 句柄（visual_ui 挂 CAMetalLayer 用）
    // The NSWindow handle visual_ui attaches its CAMetalLayer to
    void* NativeHandle() const;

    bool ShouldClose() const;
    void PollEvents();
    void WaitEventsTimeout(double seconds);
    void Show();
    void GetSize(int& width, int& height) const;
    void GetFramebufferSize(int& width, int& height) const;

    // 平台原生行为：无标题栏拖动与输入法候选框定位
    // Native behaviour: borderless window drag and IME candidate placement
    void Drag(float x, float y);
    void SetImeRect(float x, float y, float width, float height);

  private:
    GLFWwindow* window_ = nullptr;
    std::unique_ptr<CocoaWindow> cocoa_window_;
};

// 主显示器工作区（点）
// Primary monitor work area in points
Rect WorkArea();
// 用系统默认浏览器打开链接
// Open a URL in the system default browser
void OpenUrl(const char* url);
// 打印错误（应用层需要原生弹窗时自己实现）
// Print an error; an application that needs a native alert writes its own
void ShowError(const char* title, const char* message);
} // namespace platform
