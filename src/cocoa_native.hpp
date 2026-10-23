// cocoa_native.hpp - 原生窗口与确认 sheet 的声明；不引入 core.hpp，避免与 AppKit 的
// 全局 Point/Rect 冲突。
// Native window and confirmation sheet declarations; no core.hpp, so
// AppKit's global Point/Rect cannot clash.

#pragma once

#include <memory>


// ============================================================================
// 原生窗口 / Native window
// ============================================================================

struct GLFWwindow;

namespace platform
{
// macOS 原生窗口层：透明标题栏、保留红绿灯、窗口拖动与输入法候选框锚点。
// 不可见的 IME 视图归本类所有，析构时从 contentView 移除并释放；没有全局视图。
// The macOS window chrome. The invisible IME view belongs to this object and is
// removed/released in its destructor; there is no global view.
class CocoaWindow
{
  public:
    explicit CocoaWindow(GLFWwindow* window);
    ~CocoaWindow();

    CocoaWindow(const CocoaWindow&) = delete;
    CocoaWindow& operator=(const CocoaWindow&) = delete;

    // 底层 NSWindow（visual_ui 挂图层用；GLFW 拥有它，本类只借用）
    // The underlying NSWindow; GLFW owns it, this class only borrows it
    void* NativeWindow() const;

    // 在当前窗口上执行一次系统拖动（无标题栏时调用），x/y 为窗口内点坐标
    // Start a system window drag in window points
    void Drag(float x, float y);
    // 上报输入法候选框锚点（窗口内点坐标，GLFW y 向下）
    // Report the IME candidate-box anchor in window points (GLFW y down)
    void SetImeRect(float x, float y, float width, float height);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace platform

// ============================================================================
// 确认 sheet / Confirmation sheet
// ============================================================================

namespace platform
{
// 以原生 sheet 询问一次，异步回调 choice（1 = 确认，0 = 取消）。
// native_window 是 platform::Window::NativeHandle() 返回的 NSWindow 句柄；为空时直接回调取消。
// Ask once through a native sheet and report the choice asynchronously; a null window
// reports cancel immediately.
void ConfirmSheet(void* native_window, const char* title, const char* message, const char* ok_label,
                  const char* cancel_label, void (*on_done)(int choice, void* user), void* user);
} // namespace platform
