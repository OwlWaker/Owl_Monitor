#pragma once

#include <vk_window_lib/application.hpp>

namespace calculator
{
using vk_window_lib::Color;
using vk_window_lib::Point;
using vk_window_lib::Rect;
using vk_window_lib::Window;

constexpr Color ColorFromHex(unsigned rgb, float alpha = 1)
{
    return vk_window_lib::MakeColor(static_cast<float>((rgb >> 16) & 0xff) / 255, static_cast<float>((rgb >> 8) & 0xff) / 255,
                                    static_cast<float>(rgb & 0xff) / 255, alpha);
}

struct Palette
{
    Color backdrop, page, card, outline, display, text, muted, hover, pressed, selected, key, operator_key, accent, accent_hover, accent_pressed,
        accent_text, error;
};

// The page background overlays the window backdrop; both layers keep their alpha so the system material shows through.
inline constexpr Palette kLightPalette{
    .backdrop = ColorFromHex(0xEEEBF6, 0.43f),
    .page = ColorFromHex(0xF8F7FB, 0.20f),
    .card = ColorFromHex(0xFFFFFF),
    .outline = ColorFromHex(0xE5E1EC),
    .display = ColorFromHex(0xF2EEFD),
    .text = ColorFromHex(0x242036),
    .muted = ColorFromHex(0x625C73),
    .hover = ColorFromHex(0xEBE7F5),
    .pressed = ColorFromHex(0xE1DAF0),
    .selected = ColorFromHex(0xE7DFF8),
    .key = ColorFromHex(0xFBFAFD),
    .operator_key = ColorFromHex(0xF2EFF8),
    .accent = ColorFromHex(0x6341B4),
    .accent_hover = ColorFromHex(0x7351C2),
    .accent_pressed = ColorFromHex(0x503296),
    .accent_text = ColorFromHex(0xFFFFFF),
    .error = ColorFromHex(0xAA2A45),
};

inline constexpr Palette kDarkPalette{
    .backdrop = ColorFromHex(0x1D1A28, 0.53f),
    .page = ColorFromHex(0x252231, 0.26f),
    .card = ColorFromHex(0x2C293A),
    .outline = ColorFromHex(0x403B51),
    .display = ColorFromHex(0x372D4D),
    .text = ColorFromHex(0xF6F2FF),
    .muted = ColorFromHex(0xC2B8D3),
    .hover = ColorFromHex(0x3B344D),
    .pressed = ColorFromHex(0x47405D),
    .selected = ColorFromHex(0x433557),
    .key = ColorFromHex(0x342F45),
    .operator_key = ColorFromHex(0x3C344F),
    .accent = ColorFromHex(0xC8ADFF),
    .accent_hover = ColorFromHex(0xDAC9FF),
    .accent_pressed = ColorFromHex(0xB79AF5),
    .accent_text = ColorFromHex(0x271841),
    .error = ColorFromHex(0xFFABC0),
};

enum class Icon
{
    None,
    Brand,
    Menu,
    Calculator,
    History,
    Settings,
    Backspace,
    Chevron,
    Appearance,
};

inline void DrawIcon(Window& window, Icon icon, Point center, Color color)
{
    const auto line = [&](float x0, float y0, float x1, float y1) {
        window.DrawLine({center.x + x0, center.y + y0}, {center.x + x1, center.y + y1}, color, 1.4f);
    };

    switch (icon)
    {
    case Icon::None: break;

    case Icon::Brand:

        line(-6, -3, 0, -3);
        line(-3, -6, -3, 0);
        line(1, 2, 7, 2);
        line(1, 5, 7, 5);
        break;

    case Icon::Menu:

        line(-7, -5, 7, -5);
        line(-7, 0, 7, 0);
        line(-7, 5, 7, 5);
        break;

    case Icon::Calculator:

        window.DrawRoundedOutline({center.x - 6, center.y - 8, 12, 16}, 2.5f, color, 1.4f);
        line(-3, -3, 3, -3);
        for (const float x : {-2.5f, 2.5f})
        {
            window.DrawCircle({center.x + x, center.y + 1}, 0.8f, color);
            window.DrawCircle({center.x + x, center.y + 5}, 0.8f, color);
        }
        break;

    case Icon::History:

        window.DrawCircleOutline(center, 7.6f, color, 1.4f);
        line(0, -4, 0, 0);
        line(0, 0, 3, 2.5f);
        break;

    case Icon::Settings:

        line(-7, -5, 7, -5);
        line(-7, 0, 7, 0);
        line(-7, 5, 7, 5);
        line(-2, -7, -2, -3);
        line(3, -2, 3, 2);
        line(-3, 3, -3, 7);
        break;

    case Icon::Backspace:

        line(-10, 0, -4, -5.5f);
        line(-10, 0, -4, 5.5f);
        line(-4, -5.5f, 8, -5.5f);
        line(-4, 5.5f, 8, 5.5f);
        line(8, -5.5f, 8, 5.5f);
        line(-1, -2.5f, 4, 2.5f);
        line(-1, 2.5f, 4, -2.5f);
        break;

    case Icon::Chevron:

        line(-2, -4, 2, 0);
        line(2, 0, -2, 4);
        break;

    case Icon::Appearance:

        window.DrawRoundedOutline({center.x - 8, center.y - 6, 16, 11}, 2, color, 1.4f);
        line(0, 5, 0, 8);
        line(-4, 8, 4, 8);
        break;
    }
}

enum class ButtonStyle
{
    Quiet,
    Navigation,
    Key,
    Operator,
    Accent,
};

struct Button
{
    Rect bounds;
    ButtonStyle style = ButtonStyle::Quiet;
    bool selected = false;

    void Draw(Window& window, const Palette& palette, bool hovered, bool pressed, bool focused) const
    {
        Color fill{};
        Color border{};

        switch (style)
        {
        case ButtonStyle::Quiet:
        case ButtonStyle::Navigation: break;
        case ButtonStyle::Key:
            fill = palette.key;
            border = palette.outline;
            break;
        case ButtonStyle::Operator:
            fill = palette.operator_key;
            border = palette.outline;
            break;
        case ButtonStyle::Accent: fill = palette.accent; break;
        }

        if (style == ButtonStyle::Accent)
        {
            if (pressed) fill = palette.accent_pressed;
            else if (hovered) fill = palette.accent_hover;
        }
        else
        {
            if (pressed) fill = palette.pressed;
            else if (hovered) fill = palette.hover;
            else if (selected) fill = palette.selected;
        }

        if (fill.a > 0) window.DrawRoundedRect(bounds, 6, fill, border, 1);

        if (style == ButtonStyle::Navigation && selected) window.DrawRoundedRect({bounds.x, bounds.GetCenterY() - 8, 3, 16}, 1.5f, palette.accent);

        if (focused)
        {
            const Rect ring{bounds.x + 2, bounds.y + 2, bounds.w - 4, bounds.h - 4};
            Color ink = palette.accent;

            if (style == ButtonStyle::Accent) ink = palette.accent_text;

            window.DrawRoundedOutline(ring, 4, ink, 1.5f);
        }
    }
};
}
