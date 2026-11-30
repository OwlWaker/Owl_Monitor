#pragma once

#include <string>

#include <vk_window_lib/application.hpp>

namespace input
{

struct KeyEvents
{
    // Text and key counts accumulate until the next input poll.
    std::string typed;
    int backspace = 0;
    int del = 0;
    int left = 0;
    int right = 0;
    bool home = false;
    bool end = false;
    bool escape = false;
    bool enter = false;

    bool Any() const
    {
        return !typed.empty() || backspace != 0 || del != 0 || left != 0 || right != 0 || home || end || escape || enter;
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

  private:
    double scroll_accum_ = 0.0;
    KeyEvents keys_;
};

}
