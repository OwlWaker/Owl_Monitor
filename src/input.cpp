#include <string>

#include <vk_window_lib/application.hpp>

#include "input.hpp"
#include "platform.hpp"

namespace input
{
namespace
{

constexpr double kWheelStep = 50.0;

void AppendUtf8(std::string& out, char32_t codepoint)
{
    if (codepoint == 0) return;

    if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) codepoint = U'\ufffd';

    const unsigned int value = static_cast<unsigned int>(codepoint);
    if (value < 0x80)
    {
        out += static_cast<char>(value);
    }
    else if (value < 0x800)
    {
        out += static_cast<char>(0xC0 | (value >> 6));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
    else if (value < 0x10000)
    {
        out += static_cast<char>(0xE0 | (value >> 12));
        out += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (value >> 18));
        out += static_cast<char>(0x80 | ((value >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
}

}

void InputState::OnEvent(const vk_window_lib::WindowEvent& event)
{
    using vk_window_lib::Key;
    using vk_window_lib::WindowEventType;

    switch (event.type)
    {
    case WindowEventType::FocusLost: *this = {}; break;

    case WindowEventType::Scroll:

        if (event.precise)
        {
            scroll_accum_ += event.scroll.y;
        }
        else
        {
            scroll_accum_ += event.scroll.y * kWheelStep;
        }
        break;

    case WindowEventType::TextInput: AppendUtf8(keys_.typed, event.codepoint); break;

    case WindowEventType::KeyPress:

        switch (event.key)
        {
        case Key::Backspace: ++keys_.backspace; break;
        case Key::Delete: ++keys_.del; break;

        case Key::Left:

            if (event.modifiers.super) keys_.home = true;

            else ++keys_.left;

            break;

        case Key::Right:

            if (event.modifiers.super) keys_.end = true;

            else ++keys_.right;

            break;

        case Key::Home: keys_.home = true; break;
        case Key::End: keys_.end = true; break;
        case Key::Escape: keys_.escape = true; break;
        case Key::Enter: keys_.enter = true; break;

        case Key::V:

            if (event.modifiers.super) keys_.typed += platform::ReadClipboardUtf8();

            break;

        default: break;
        }
        break;

    default: break;
    }
}

}
