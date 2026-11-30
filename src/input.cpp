#include <string>

#include <utility>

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

    case WindowEventType::TextInput:
    {

        if (event.codepoint == 0) break;

        auto& edit = keys_.emplace_back(EditEvent{EditAction::InsertText});
        AppendUtf8(edit.text, event.codepoint);
        break;

    }

    case WindowEventType::KeyPress:

        switch (event.key)
        {
        case Key::Backspace: keys_.push_back({EditAction::Backspace}); break;
        case Key::Delete: keys_.push_back({EditAction::Delete}); break;

        case Key::Left:

            if (event.modifiers.super) keys_.push_back({EditAction::Home});

            else keys_.push_back({EditAction::Left});

            break;

        case Key::Right:

            if (event.modifiers.super) keys_.push_back({EditAction::End});

            else keys_.push_back({EditAction::Right});

            break;

        case Key::Home: keys_.push_back({EditAction::Home}); break;
        case Key::End: keys_.push_back({EditAction::End}); break;
        case Key::Escape: keys_.push_back({EditAction::Escape}); break;
        case Key::Enter: keys_.push_back({EditAction::Enter}); break;

        case Key::V:
        {

            if (!event.modifiers.super) break;

            std::string text = platform::ReadClipboardUtf8();
            if (!text.empty()) keys_.push_back({EditAction::InsertText, std::move(text)});

            break;

        }
        default: break;
        }
        break;

    default: break;
    }
}

}
