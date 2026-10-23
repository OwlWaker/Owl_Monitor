#pragma once

// 依赖自包含：GLFW 的窗口属性（GLFW_MOUSE_PASSTHROUGH）与 Carbon 的全局热键 API
#include <Carbon/Carbon.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <stdexcept>

class MousePassthroughHotkey
{
  public:
    explicit MousePassthroughHotkey(GLFWwindow* window)
        : window_(window),
          mouse_passthrough_(glfwGetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH) == GLFW_TRUE)
    {
        const EventTypeSpec event_type = {kEventClassKeyboard, kEventHotKeyPressed};
        OSStatus status = InstallApplicationEventHandler(HandleEvent, 1, &event_type, this, &handler_);
        if (status != noErr)
            throw std::runtime_error("Cannot install the global hotkey event handler.");

        const EventHotKeyID hotkey_id = {0x56554931u, 1};
        status = RegisterEventHotKey(kVK_ANSI_P, cmdKey | optionKey, hotkey_id,
                                     GetApplicationEventTarget(), 0, &hotkey_);
        if (status != noErr)
        {
            RemoveEventHandler(handler_);
            handler_ = nullptr;
            throw std::runtime_error("Cannot register the global hotkey Command-Option-P.");
        }
    }

    ~MousePassthroughHotkey()
    {
        if (hotkey_) UnregisterEventHotKey(hotkey_);
        if (handler_) RemoveEventHandler(handler_);
    }

    MousePassthroughHotkey(const MousePassthroughHotkey&) = delete;
    MousePassthroughHotkey& operator=(const MousePassthroughHotkey&) = delete;

    bool IsEnabled() const { return mouse_passthrough_; }

  private:
    static OSStatus HandleEvent(EventHandlerCallRef, EventRef event, void* user_data)
    {
        EventHotKeyID hotkey_id{};
        const OSStatus status = GetEventParameter(event, kEventParamDirectObject,
                                                  typeEventHotKeyID, nullptr, sizeof(hotkey_id),
                                                  nullptr, &hotkey_id);
        if (status != noErr || hotkey_id.signature != 0x56554931u || hotkey_id.id != 1)
            return eventNotHandledErr;

        MousePassthroughHotkey* self = static_cast<MousePassthroughHotkey*>(user_data);
        self->mouse_passthrough_ = !self->mouse_passthrough_;
        glfwSetWindowAttrib(self->window_, GLFW_MOUSE_PASSTHROUGH,
                            self->mouse_passthrough_ ? GLFW_TRUE : GLFW_FALSE);
        fprintf(stderr, "Mouse passthrough: %s\n",
                self->mouse_passthrough_ ? "enabled" : "disabled");
        return noErr;
    }

    GLFWwindow* window_;
    bool mouse_passthrough_;
    EventHandlerRef handler_ = nullptr;
    EventHotKeyRef hotkey_ = nullptr;
};