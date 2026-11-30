#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "button.hpp"
#include "calculator.hpp"

namespace calculator
{
using vk_window_lib::Size;
using vk_window_lib::TextAlign;

inline constexpr float kTitlebarHeight = 48;
inline constexpr float kExpandedPaneWidth = 840;
inline constexpr std::size_t kHistoryLimit = 8;

inline Rect OutsetForAntialiasing(Rect bounds)
{
    constexpr float padding = 2;
    return {bounds.x - padding, bounds.y - padding, bounds.w + 2 * padding, bounds.h + 2 * padding};
}

enum class Page
{
    Calculator,
    History,
    Settings,
};

enum class Command
{
    None,
    TogglePane,
    OpenHistory,
    Calculator,
    History,
    Settings,
    Key,
    Result,
    ClearHistory,
    Light,
    Dark,
};

struct Action
{
    Command command = Command::None;
    std::size_t index = 0;

    bool operator==(const Action&) const = default;
};

struct KeySpec
{
    char command;
    std::string_view label;
    ButtonStyle style;
};

inline constexpr KeySpec kKeys[] = {
    {'C', "Clear", ButtonStyle::Operator}, {'\b', {}, ButtonStyle::Operator}, {'/', "÷", ButtonStyle::Operator}, {'7', "7", ButtonStyle::Key},
    {'8', "8", ButtonStyle::Key},          {'9', "9", ButtonStyle::Key},      {'*', "×", ButtonStyle::Operator}, {'4', "4", ButtonStyle::Key},
    {'5', "5", ButtonStyle::Key},          {'6', "6", ButtonStyle::Key},      {'-', "−", ButtonStyle::Operator}, {'1', "1", ButtonStyle::Key},
    {'2', "2", ButtonStyle::Key},          {'3', "3", ButtonStyle::Key},      {'+', "+", ButtonStyle::Operator}, {'~', "±", ButtonStyle::Key},
    {'0', "0", ButtonStyle::Key},          {'.', ".", ButtonStyle::Key},      {'=', "=", ButtonStyle::Accent},
};

class View
{
  public:
    struct Control
    {
        Button button;
        Action action;
    };

    View(Size size, Page page, bool pane_open, bool dark, const Calculator& calculator, const std::vector<Result>& history) : palette_(kLightPalette)
    {
        if (dark) palette_ = kDarkPalette;

        float rail = 60;

        if (pane_open) rail = 176;

        const Rect panel{rail, kTitlebarHeight, size.width - rail - 12, size.height - kTitlebarHeight - 12};
        const float width = std::min(panel.w - 56, 1060.0f);
        const Rect content{panel.GetCenterX() - width * 0.5f, panel.y + 94, width, panel.h - 116};

        AddSurface(panel, 10, palette_.page, palette_.outline);
        AddSurface({88, 12, 24, 24}, 6, palette_.accent);
        icons_.push_back({{100, 24}, Icon::Brand, palette_.accent_text});
        AddLabel({122, 0, 200, kTitlebarHeight}, "Sum Studio", palette_.text, 14);

        AddNavigation({10, 58, 40, 36}, Icon::Menu, {}, {Command::TogglePane}, false);
        AddNavigation({10, 106, rail - 20, 40}, Icon::Calculator, "Calculator", {Command::Calculator}, pane_open, page == Page::Calculator);
        AddNavigation({10, 151, rail - 20, 40}, Icon::History, "History", {Command::History}, pane_open, page == Page::History);
        AddNavigation({10, size.height - 62, rail - 20, 40}, Icon::Settings, "Settings", {Command::Settings}, pane_open, page == Page::Settings);

        switch (page)
        {
        case Page::Calculator:

            AddHeading(content, "Calculator", "Standard mode");
            AddCalculator(content, calculator, history);
            break;

        case Page::History:

            AddHeading(content, "Calculation history", "Select a result to use it again.");
            AddHistory(content, history);
            break;

        case Page::Settings:

            AddHeading(content, "Settings", "Customize the appearance of Sum Studio.");
            AddSettings(content, dark);
            break;
        }
    }

    const std::vector<Control>& GetControls() const
    {
        return controls_;
    }

    Rect GetCalculatorDisplayBounds() const
    {
        return display_bounds_;
    }

    Rect GetRecentResultsBounds() const
    {
        return recent_results_bounds_;
    }

    Action HitTest(Point point) const
    {
        for (const auto& control : controls_)
        {
            if (control.button.bounds.Contains(point.x, point.y)) return control.action;
        }

        return {};
    }

    void PrepareText(Window& window)
    {
        const float scale = window.GetDisplayScale();

        if (layout_scale_ != scale)
        {
            for (auto& label : labels_)
            {
                label.font_size = label.requested_size;

                if (label.fit)
                {
                    const float width = window.GetTextWidth(label.text, label.font_size);

                    if (width > label.bounds.w) label.font_size = std::max(1.0f, std::floor(label.font_size * label.bounds.w / width));
                }

                const auto metrics = window.GetLineMetrics(label.font_size);
                label.top = label.bounds.GetCenterY() - (metrics.ascent + metrics.descent) * 0.5f;
            }
            layout_scale_ = scale;
        }

        // The shared glyph cache can change independently of the layout scale.
        for (const auto& label : labels_)
        {
            window.CacheText(label.text, label.font_size);
        }
    }

    Color GetBackdrop() const
    {
        return palette_.backdrop;
    }

    void Draw(Window& window, Action hovered, Action pressed, Action focused, const std::optional<Rect>& region) const
    {
        const auto intersects = [&](Rect bounds) {
            if (!region) return true;

            bounds = OutsetForAntialiasing(bounds);
            return bounds.x < region->GetRight() && bounds.GetRight() > region->x && bounds.y < region->GetBottom() && bounds.GetBottom() > region->y;
        };

        for (const auto& [bounds, radius, fill, outline] : surfaces_)
        {
            if (intersects(bounds)) window.DrawRoundedRect(bounds, radius, fill, outline, 1);
        }

        for (const auto& [button, action] : controls_)
        {
            if (!intersects(button.bounds)) continue;

            button.Draw(window, palette_, hovered == action, hovered == action && pressed == action, focused == action);
        }

        for (const auto& [center, icon, color] : icons_)
        {
            const Rect bounds{center.x - 11, center.y - 11, 22, 22};

            if (intersects(bounds)) DrawIcon(window, icon, center, color);
        }

        // Text ink may extend past the layout box; clipping is handled uniformly by the draw region.
        for (const auto& label : labels_)
        {
            const Rect bounds{label.bounds.x, label.top, label.bounds.w, label.bounds.h};
            window.DrawText(bounds, label.text, label.color, label.font_size, label.align);
        }
    }

  private:
    struct Label
    {
        Rect bounds;
        std::string text;
        Color color;
        float requested_size;
        TextAlign align;
        bool fit;
        float font_size = 0;
        float top = 0;
    };

    struct Surface
    {
        Rect bounds;
        float radius;
        Color fill;
        Color outline;
    };

    struct Symbol
    {
        Point center;
        Icon icon;
        Color color;
    };

    void AddLabel(Rect bounds, std::string_view text, Color color, float size, TextAlign align = TextAlign::Left, bool fit = false)
    {
        if (!text.empty()) labels_.push_back({bounds, std::string(text), color, size, align, fit});
    }

    void AddSurface(Rect bounds, float radius, Color fill, Color outline = {})
    {
        surfaces_.push_back({bounds, radius, fill, outline});
    }

    void AddButton(Rect bounds, Action action, std::string_view label, ButtonStyle style, float size, bool selected = false)
    {
        controls_.push_back({{bounds, style, selected}, action});
        Color ink = palette_.text;

        if (style == ButtonStyle::Accent) ink = palette_.accent_text;

        AddLabel(bounds, label, ink, size, TextAlign::Center);
    }

    void AddNavigation(Rect bounds, Icon icon, std::string_view label, Action action, bool expanded, bool selected = false)
    {
        controls_.push_back({{bounds, ButtonStyle::Navigation, selected}, action});
        Color ink = palette_.text;

        if (selected) ink = palette_.accent;

        icons_.push_back({{bounds.x + 20, bounds.GetCenterY()}, icon, ink});

        if (expanded) AddLabel({bounds.x + 40, bounds.y, bounds.w - 40, bounds.h}, label, ink, 14);
    }

    void AddHeading(Rect content, std::string_view title, std::string_view subtitle)
    {
        AddLabel({content.x, content.y - 78, content.w, 40}, title, palette_.text, 32);
        AddLabel({content.x, content.y - 38, content.w, 25}, subtitle, palette_.muted, 14);
    }

    void AddCalculator(Rect content, const Calculator& calculator, const std::vector<Result>& history)
    {
        constexpr float gap = 6;
        constexpr float inset = 14;
        Rect deck = content;
        deck.h = std::min(deck.h, 484.0f);

        constexpr float aside_width = 268;
        const bool show_aside = content.w >= 700;

        if (show_aside) deck.w -= aside_width + 16;

        AddSurface(deck, 9, palette_.card, palette_.outline);
        const Rect display{deck.x + inset, deck.y + inset, deck.w - inset * 2, 110};
        display_bounds_ = display;
        AddSurface(display, 7, palette_.display);
        const Rect expression{display.x + 14, display.y + 11, display.w - 28, 22};
        const Rect readout{display.x + 14, display.y + 31, display.w - 28, 69};
        Color readout_ink = palette_.text;

        if (calculator.HasError()) readout_ink = palette_.error;

        AddLabel(expression, calculator.Expression(), palette_.muted, 14, TextAlign::Right);
        AddLabel(readout, calculator.Display(), readout_ink, 52, TextAlign::Right, true);

        const float key_top = display.GetBottom() + 12;
        const float key_height = (deck.GetBottom() - inset - key_top - 4 * gap) / 5;
        const float key_width = (display.w - 3 * gap) / 4;
        std::size_t cell = 0;
        for (std::size_t index = 0; index < std::size(kKeys); ++index)
        {
            const auto& key = kKeys[index];
            Rect bounds{display.x + static_cast<float>(cell % 4) * (key_width + gap), key_top + static_cast<float>(cell / 4) * (key_height + gap),
                        key_width, key_height};
            ++cell;
            float font_size = 22;

            if (key.command == 'C')
            {
                bounds.w += key_width + gap;
                font_size = 14;
                ++cell;
            }

            if (key.command == '\b') icons_.push_back({{bounds.GetCenterX(), bounds.GetCenterY()}, Icon::Backspace, palette_.text});

            AddButton(bounds, {Command::Key, index}, key.label, key.style, font_size, calculator.IsPending(key.command));
        }

        if (show_aside)
        {
            AddRecent({content.GetRight() - aside_width, deck.y, aside_width, 230}, history);
            AddShortcuts({content.GetRight() - aside_width, deck.y + 244, aside_width, 146});
        }
    }

    void AddRecent(Rect card, const std::vector<Result>& history)
    {
        recent_results_bounds_ = card;
        AddSurface(card, 9, palette_.card, palette_.outline);
        AddLabel({card.x + 16, card.y + 10, card.w - 32, 28}, "Recent results", palette_.text, 16);

        if (history.empty())
        {
            const Point center{card.GetCenterX(), card.y + 87};
            AddSurface({center.x - 19, center.y - 19, 38, 38}, 19, palette_.display);
            icons_.push_back({center, Icon::History, palette_.accent});
            AddLabel({card.x + 12, card.y + 112, card.w - 24, 24}, "Completed calculations", palette_.muted, 14, TextAlign::Center);
            AddLabel({card.x + 12, card.y + 134, card.w - 24, 24}, "will appear here.", palette_.muted, 14, TextAlign::Center);
        }

        for (std::size_t index = 0; index < std::min<std::size_t>(3, history.size()); ++index)
        {
            const Rect row{card.x + 10, card.y + 44 + static_cast<float>(index) * 46, card.w - 20, 43};
            controls_.push_back({{row}, {Command::Result, index}});
            const Rect line{row.x + 8, row.y + 2, row.w - 24, 17};
            AddLabel(line, history[index].expression, palette_.muted, 12, TextAlign::Left, true);
            AddLabel({line.x, row.y + 18, line.w, 22}, Calculator::Format(history[index].value), palette_.text, 16);
        }

        const Rect link{card.x + 10, card.GetBottom() - 44, card.w - 20, 34};
        controls_.push_back({{link}, {Command::OpenHistory}});
        AddLabel({link.x + 8, link.y, link.w - 28, link.h}, "Open history", palette_.accent, 14);
        icons_.push_back({{link.GetRight() - 13, link.GetCenterY()}, Icon::Chevron, palette_.accent});
    }

    void AddShortcuts(Rect card)
    {
        constexpr std::pair<std::string_view, std::string_view> shortcuts[] = {
            {"Evaluate", "Enter"},
            {"Delete digit", "Backspace"},
            {"Clear display", "Esc"},
        };

        AddSurface(card, 9, palette_.card, palette_.outline);
        AddLabel({card.x + 16, card.y + 10, card.w - 32, 28}, "Keyboard shortcuts", palette_.text, 16);
        float top = card.y + 45;
        for (const auto& [label, key] : shortcuts)
        {
            const Rect chip{card.GetRight() - 94, top, 78, 23};
            AddSurface(chip, 4, palette_.key, palette_.outline);
            AddLabel(chip, key, palette_.muted, 12, TextAlign::Center);
            AddLabel({card.x + 16, top, card.w - 110, 23}, label, palette_.muted, 14);
            top += 29;
        }
    }

    void AddHistory(Rect content, const std::vector<Result>& history)
    {
        if (history.empty())
        {
            AddSurface({content.x, content.y, content.w, 120}, 9, palette_.card, palette_.outline);
            icons_.push_back({{content.GetCenterX(), content.y + 39}, Icon::History, palette_.accent});
            AddLabel({content.x, content.y + 59, content.w, 24}, "No completed calculations yet.", palette_.muted, 14, TextAlign::Center);
            return;
        }

        AddButton({content.GetRight() - 120, content.y - 42, 120, 30}, {Command::ClearHistory}, "Clear history", ButtonStyle::Key, 14);
        AddSurface({content.x, content.y, content.w, 16 + static_cast<float>(history.size()) * 46}, 9, palette_.card, palette_.outline);

        for (std::size_t index = 0; index < history.size(); ++index)
        {
            const Rect row{content.x + 8, content.y + 8 + static_cast<float>(index) * 46, content.w - 16, 44};
            controls_.push_back({{row}, {Command::Result, index}});
            AddLabel({row.x + 10, row.y, row.w * 0.55f - 15, row.h}, history[index].expression, palette_.muted, 14, TextAlign::Left, true);
            AddLabel({row.x + row.w * 0.55f, row.y, row.w * 0.45f - 34, row.h}, Calculator::Format(history[index].value), palette_.text, 16,
                     TextAlign::Right, true);
            icons_.push_back({{row.GetRight() - 15, row.GetCenterY()}, Icon::Chevron, palette_.muted});
        }
    }

    void AddSettings(Rect content, bool dark)
    {
        Rect card{content.x, content.y, content.w, 76};
        float button_y = card.y + 21;

        if (card.w < 445)
        {
            card.h = 112;
            button_y = card.y + 62;
        }

        AddSurface(card, 9, palette_.card, palette_.outline);
        icons_.push_back({{card.x + 23, card.y + 35}, Icon::Appearance, palette_.accent});
        AddLabel({card.x + 45, card.y + 8, 240, 28}, "Color theme", palette_.text, 16);
        AddLabel({card.x + 45, card.y + 36, 240, 26}, "Choose a light or dark palette.", palette_.muted, 14);
        ButtonStyle light_style = ButtonStyle::Accent;
        ButtonStyle dark_style = ButtonStyle::Key;

        if (dark) std::swap(light_style, dark_style);

        AddButton({card.GetRight() - 168, button_y, 72, 34}, {Command::Light}, "Light", light_style, 14);
        AddButton({card.GetRight() - 88, button_y, 72, 34}, {Command::Dark}, "Dark", dark_style, 14);
    }

    Palette palette_;
    std::vector<Surface> surfaces_;
    std::vector<Control> controls_;
    std::vector<Symbol> icons_;
    std::vector<Label> labels_;
    Rect display_bounds_{};
    Rect recent_results_bounds_{};
    float layout_scale_ = 0;
};
}
