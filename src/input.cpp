// input.cpp - 输入（仿 visual_ui 的一职责一文件）

#define GLFW_INCLUDE_NONE
#include "platform.hpp"

#include <GLFW/glfw3.h>

// 窗口与输入事件来自 GLFW；不需要 GLFW 代为包含任何图形 API 头
// GLFW provides window/input events only; no graphics API headers are needed

namespace input
{
namespace
{
// UTF-8 编码一个码点（GLFW 的 char 回调按码点给出字符）
// Encode one codepoint as UTF-8; GLFW's char callback reports codepoints
void append_utf8(std::string& out, unsigned int codepoint)
{
    if (codepoint < 0x80)
    {
        out += static_cast<char>(codepoint);
    }
    else if (codepoint < 0x800)
    {
        out += static_cast<char>(0xC0 | (codepoint >> 6));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint < 0x10000)
    {
        out += static_cast<char>(0xE0 | (codepoint >> 12));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (codepoint >> 18));
        out += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
}

void CharCallback(GLFWwindow* window, unsigned int codepoint)
{
    auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (state)
        state->OnChar(codepoint);
}

void KeyCallback(GLFWwindow* window, int key, int, int action, int mods)
{
    auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (state)
        state->OnKey(window, key, action, mods);
}

void ScrollCallback(GLFWwindow* window, double, double yoffset)
{
    auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (state)
    {
        state->AddScroll(yoffset);
    }
}

// 指针移动 / 重新进入窗口：只置一个标志，让主循环在下次判断时补画一帧。
// 悬停高亮靠它才能跟着鼠标走（画帧时才会重新判定 hover_id）。
// Pointer motion / re-entry: flag it so the main loop draws one more frame.
void CursorPosCallback(GLFWwindow* window, double, double)
{
    auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (state)
        state->MarkMouseMoved();
}

void CursorEnterCallback(GLFWwindow* window, int entered)
{
    if (!entered)
        return;
    auto* state = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (state)
        state->MarkMouseMoved();
}
} // namespace

void InputState::Attach(GLFWwindow* window)
{
    glfwSetWindowUserPointer(window, this);
    glfwSetCharCallback(window, CharCallback);
    glfwSetKeyCallback(window, KeyCallback);
    glfwSetScrollCallback(window, ScrollCallback);
    glfwSetCursorPosCallback(window, CursorPosCallback);
    glfwSetCursorEnterCallback(window, CursorEnterCallback);
}

void InputState::UpdateMouseState(GLFWwindow* window)
{
    glfwGetCursorPos(window, &mouse_x_, &mouse_y_);
    const bool down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    mouse_pressed_ = down && !prev_mouse_down_;
    prev_mouse_down_ = down;
    mouse_down_ = down;
}

void InputState::AddScroll(double yoffset)
{
    scroll_accum_ += yoffset;
}

// 输入文本（含输入法组词结果）：追加到本帧的 typed
void InputState::OnChar(unsigned int codepoint)
{
    append_utf8(keys_.typed, codepoint);
}

// 编辑键：翻成事件，不在这里改文本（文本框自己知道光标在哪）
// Editing keys become events here; the widget owns the text and the caret.
void InputState::OnKey(GLFWwindow* window, int key, int action, int mods)
{
    if (action != GLFW_PRESS && action != GLFW_REPEAT)
        return;
    const bool cmd = (mods & GLFW_MOD_SUPER) != 0;
    switch (key)
    {
    case GLFW_KEY_BACKSPACE:
        ++keys_.backspace;
        break;
    case GLFW_KEY_DELETE:
        ++keys_.del;
        break;
    case GLFW_KEY_LEFT:
        if (cmd)
            keys_.home = true;
        else
            ++keys_.left;
        break;
    case GLFW_KEY_RIGHT:
        if (cmd)
            keys_.end = true;
        else
            ++keys_.right;
        break;
    case GLFW_KEY_HOME:
        keys_.home = true;
        break;
    case GLFW_KEY_END:
        keys_.end = true;
        break;
    case GLFW_KEY_ESCAPE:
        keys_.escape = true;
        break;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER:
        keys_.enter = true;
        break;
    case GLFW_KEY_V:
        // Cmd+V：剪贴板用 GLFW 自带 API 读取，不需要原生控件；搜索框是单行，去掉换行
        // Cmd+V: read the clipboard through GLFW (no native view needed); strip newlines
        if (cmd)
        {
            if (const char* clip = glfwGetClipboardString(window))
            {
                for (const char* p = clip; *p; ++p)
                    if (*p != '\n' && *p != '\r')
                        keys_.typed += *p;
            }
        }
        break;
    default:
        break;
    }
}

void InputState::MarkMouseMoved()
{
    mouse_moved_ = true;
}

void InputState::ConsumeFrame()
{
    scroll_accum_ = 0.0;
    mouse_moved_ = false;
    keys_ = KeyEvents{};
}

double InputState::ScrollDelta() const
{
    return scroll_accum_;
}
double InputState::MouseX() const
{
    return mouse_x_;
}
double InputState::MouseY() const
{
    return mouse_y_;
}
bool InputState::MouseDown() const
{
    return mouse_down_;
}
bool InputState::MousePressed() const
{
    return mouse_pressed_;
}
bool InputState::MouseMoved() const
{
    return mouse_moved_;
}

} // namespace input
