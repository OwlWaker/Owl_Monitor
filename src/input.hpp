#pragma once

#include <string>

#include <vk_window_lib/application.hpp>

namespace input
{

struct KeyEvents
{
    std::string typed;
    int backspace = 0;
    int del = 0;
    int left = 0, right = 0;
    bool home = false;
    bool end = false;
    bool escape = false;
    bool enter = false;

    bool Any() const
    {
        return !typed.empty() || backspace || del || left || right || home || end || escape || enter;
    }
};

class InputState
{
  public:
    void OnEvent(const vk_window_lib::WindowEvent& event);

    double ScrollDelta() const
    {
        return scroll_accum_;
    }
    const KeyEvents& Keys() const
    {
        return keys_;
    }

    bool Changed() const
    {
        return mouse_moved_ || keys_.Any() || scroll_accum_ != 0.0;
    }

  private:
    double scroll_accum_ = 0.0;
    bool mouse_moved_ = false;
    KeyEvents keys_;
};

}
