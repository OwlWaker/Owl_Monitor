#pragma once

#include <string>
#include <vector>

#include <vk_window_lib/application.hpp>

namespace input
{

enum class EditAction
{
    InsertText,
    Backspace,
    Delete,
    Left,
    Right,
    Home,
    End,
    Escape,
    Enter
};

struct EditEvent
{
    EditAction action;
    std::string text{};
};

using KeyEvents = std::vector<EditEvent>;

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
