#include <array>
#include <cstddef>
#include <string_view>

#include "input.hpp"

namespace vk_window_lib
{
static void ApplyButtonEdges(ButtonState& state, bool press, bool release)
{
    if (press)
    {
        state.down = true;
        state.pressed = true;
    }
    if (release && state.down)
    {
        state.down = false;
        state.released = true;
    }
}

template <std::size_t N> static void ClearButtonEdges(std::array<ButtonState, N>& states)
{
    for (auto& state : states)
    {
        state.pressed = false;
        state.released = false;
    }
}

template <class States, class Enum> static decltype(auto) GetCheckedInputState(States& states, Enum value)
{
    const auto index = static_cast<std::size_t>(value);

    if (index >= states.size()) throw UsageError("Invalid input identifier");

    return states[index];
}

void InputState::RecordKey(Key key, bool press, bool release)
{
    ApplyButtonEdges(GetCheckedInputState(pending_.keys, key), press, release);
}

void InputState::RecordMouseButton(MouseButton button, bool press, bool release)
{
    ApplyButtonEdges(GetCheckedInputState(pending_.buttons, button), press, release);
}

void InputState::RecordText(char32_t codepoint)
{
    pending_.text.push_back(codepoint);
}

void InputState::RecordScroll(Point delta)
{
    pending_.scroll.x += delta.x;
    pending_.scroll.y += delta.y;
}

void InputState::PublishSnapshot()
{
    current_.keys = pending_.keys;
    current_.buttons = pending_.buttons;
    current_.scroll = pending_.scroll;
    // Swaps the pending and published strings to reuse both storage buffers.
    current_.text.swap(pending_.text);
    ClearButtonEdges(pending_.keys);
    ClearButtonEdges(pending_.buttons);
    pending_.scroll = {};
    pending_.text.clear();
}

void InputState::ClearPendingInput()
{
    pending_.keys = {};
    pending_.buttons = {};
    pending_.scroll = {};
    pending_.text.clear();
}

std::u32string_view InputState::GetTextInput() const
{
    return current_.text;
}

Point InputState::GetScrollDelta() const
{
    return current_.scroll;
}

const ButtonState& InputState::GetKeyState(Key key) const
{
    return GetCheckedInputState(current_.keys, key);
}

const ButtonState& InputState::GetMouseButtonState(MouseButton button) const
{
    return GetCheckedInputState(current_.buttons, button);
}
}
