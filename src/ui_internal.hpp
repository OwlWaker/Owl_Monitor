#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

#include "owl_monitor.hpp"

using vk_window_lib::TextAlign;
using vk_window_lib::Window;

namespace owl_detail
{

constexpr Color WithAlpha(Color color, float alpha)
{
    color.a = alpha;
    return color;
}

constexpr Color MakeColorFromHex(unsigned int hex, float alpha = 1.0f)
{
    return vk_window_lib::MakeColor(
        ((hex >> 16) & 0xff) / 255.0f,
        ((hex >> 8) & 0xff) / 255.0f,
        (hex & 0xff) / 255.0f,
        alpha);
}

inline constexpr float kTitleBarH = 44.0f;
inline constexpr float kSearchWidth = 304.0f;
inline constexpr float kWindowCornerRadius = 14.0f;
inline constexpr float kPageCornerRadius = 11.0f;

struct Palette
{
    Color shell;
    Color glass_shell;
    Color page;
    Color card;
    Color border;
    Color row;
    Color header;
    Color selected;
    Color text;
    Color secondary;
    Color muted;
    Color accent;
    Color on_accent;
    Color hover;
    Color track;
    Color blue;
    Color green;
    Color yellow;
    Color orange;
    Color purple;
    Color plot;
    Color divider;
    Color grid;
};

inline constexpr Palette kLightTheme{
    .shell = vk_window_lib::color_purple_100,
    .glass_shell = WithAlpha(vk_window_lib::color_purple_200, 0.75f),
    .page = WithAlpha(vk_window_lib::color_white, 0.5f),
    .card = vk_window_lib::color_white,
    .border = WithAlpha(vk_window_lib::color_gray_800, 0.14f),
    .row = vk_window_lib::color_white,
    .header = vk_window_lib::color_gray_100,
    .selected = WithAlpha(vk_window_lib::color_purple_800, 0.13f),
    .text = vk_window_lib::color_gray_900,
    .secondary = vk_window_lib::color_gray_700,
    .muted = vk_window_lib::color_gray_600,
    .accent = vk_window_lib::color_purple_800,
    .on_accent = vk_window_lib::color_white,
    .hover = WithAlpha(vk_window_lib::color_gray_700, 0.07f),
    .track = vk_window_lib::color_gray_200,
    .blue = vk_window_lib::color_blue_600,
    .green = vk_window_lib::color_green_700,
    .yellow = vk_window_lib::color_amber_700,
    .orange = vk_window_lib::color_orange_700,
    .purple = vk_window_lib::color_purple_700,
    .plot = vk_window_lib::color_gray_50,
    .divider = WithAlpha(vk_window_lib::color_gray_800, 0.10f),
    .grid = WithAlpha(vk_window_lib::color_gray_600, 0.16f),
};

inline constexpr Palette kDarkTheme{
    .shell = vk_window_lib::color_gray_900,
    .glass_shell = WithAlpha(vk_window_lib::color_purple_900, 0.01f),
    .page = MakeColorFromHex(0x181818, 0.5f),
    .card = MakeColorFromHex(0x2c2c2c),
    .border = WithAlpha(vk_window_lib::color_purple_100, 0.16f),
    .row = MakeColorFromHex(0x222222),
    .header = MakeColorFromHex(0x2c2c2c),
    .selected = WithAlpha(vk_window_lib::color_purple_400, 0.20f),
    .text = vk_window_lib::color_gray_100,
    .secondary = vk_window_lib::color_blue_200,
    .muted = vk_window_lib::color_gray_300,
    .accent = vk_window_lib::color_purple_300,
    .on_accent = vk_window_lib::color_gray_900,
    .hover = WithAlpha(vk_window_lib::color_purple_100, 0.09f),
    .track = MakeColorFromHex(0x3a3a3a),
    .blue = vk_window_lib::color_blue_300,
    .green = vk_window_lib::color_green_400,
    .yellow = vk_window_lib::color_amber_400,
    .orange = vk_window_lib::color_red_300,
    .purple = vk_window_lib::color_purple_400,
    .plot = MakeColorFromHex(0x222222),
    .divider = WithAlpha(vk_window_lib::color_purple_100, 0.10f),
    .grid = WithAlpha(vk_window_lib::color_purple_300, 0.15f),
};

inline constexpr const char* kNavLabelsZh[kNavCount] = {"性能", "进程", "设置", "关于"};
inline constexpr const char* kNavLabelsEn[kNavCount] = {"Performance", "Processes", "Settings", "About"};

}

using Palette = owl_detail::Palette;
using owl_detail::WithAlpha;
using owl_detail::kDarkTheme;
using owl_detail::kLightTheme;
using owl_detail::kNavLabelsEn;
using owl_detail::kNavLabelsZh;
using owl_detail::kPageCornerRadius;
using owl_detail::kSearchWidth;
using owl_detail::kTitleBarH;
using owl_detail::kWindowCornerRadius;

// Records the laid-out page while the window is idle, then submits the same commands in order.
class Frame
{
  public:
    Frame(Window& window, const Palette& theme) : palette(theme), window_(window) {}

    void Clear();
    bool Present(Color background);

    void DrawRect(RectF rect, Color color)
    {
        commands_.emplace_back(Rectangle{rect, color});
    }

    void DrawRoundedRect(RectF rect, float radius, Color fill, Color border = {}, float thickness = 0)
    {
        commands_.emplace_back(RoundedRect{rect, radius, fill, border, thickness});
    }

    void DrawRoundedOutline(RectF rect, float radius, Color color, float thickness)
    {
        commands_.emplace_back(RoundedOutline{rect, radius, color, thickness});
    }

    void DrawLine(vk_window_lib::Point from, vk_window_lib::Point to, Color color, float thickness)
    {
        commands_.emplace_back(Line{from, to, color, thickness});
    }

    void DrawCircle(vk_window_lib::Point center, float radius, Color color)
    {
        commands_.emplace_back(Circle{center, radius, color});
    }

    void DrawCircleOutline(vk_window_lib::Point center, float radius, Color color, float thickness)
    {
        commands_.emplace_back(CircleOutline{center, radius, color, thickness});
    }

    void PushScissor(RectF rect)
    {
        commands_.emplace_back(Scissor{rect});
    }

    void PopScissor()
    {
        commands_.emplace_back(EndScissor{});
    }

    void DrawTexture(RectF rect, const vk_window_lib::Texture& texture)
    {
        commands_.emplace_back(Image{rect, texture});
    }

    void DrawText(RectF rect, std::string_view text, Color color, float size, TextAlign align);
    float GetTextWidth(std::string_view text, float size);
    vk_window_lib::LineMetrics GetLineMetrics(float size);

    const Palette& palette;

  private:
    struct Rectangle
    {
        RectF rect;
        Color color;
        void Draw(Window& window) const { window.DrawRect(rect, color); }
    };

    struct RoundedRect
    {
        RectF rect;
        float radius;
        Color fill, border;
        float thickness;
        void Draw(Window& window) const { window.DrawRoundedRect(rect, radius, fill, border, thickness); }
    };

    struct RoundedOutline
    {
        RectF rect;
        float radius;
        Color color;
        float thickness;
        void Draw(Window& window) const { window.DrawRoundedOutline(rect, radius, color, thickness); }
    };

    struct Line
    {
        vk_window_lib::Point from, to;
        Color color;
        float thickness;
        void Draw(Window& window) const { window.DrawLine(from, to, color, thickness); }
    };

    struct Circle
    {
        vk_window_lib::Point center;
        float radius;
        Color color;
        void Draw(Window& window) const { window.DrawCircle(center, radius, color); }
    };

    struct CircleOutline
    {
        vk_window_lib::Point center;
        float radius;
        Color color;
        float thickness;
        void Draw(Window& window) const { window.DrawCircleOutline(center, radius, color, thickness); }
    };

    struct Scissor
    {
        RectF rect;
        void Draw(Window& window) const { window.PushScissor(rect); }
    };

    struct EndScissor
    {
        void Draw(Window& window) const { window.PopScissor(); }
    };

    struct Image
    {
        RectF rect;
        vk_window_lib::Texture texture;
        void Draw(Window& window) const { window.DrawTexture(rect, texture); }
    };

    struct Text
    {
        RectF rect;
        std::size_t offset, length;
        Color color;
        float size;
        TextAlign align;
    };

    using Command = std::variant<Rectangle, RoundedRect, RoundedOutline, Line, Circle, CircleOutline, Scissor, EndScissor, Image, Text>;

    Window& window_;
    std::vector<Command> commands_;
    std::unordered_map<float, std::string> text_by_size_;
    std::unordered_map<float, std::map<std::string, float, std::less<>>> text_widths_;
    std::unordered_map<float, vk_window_lib::LineMetrics> line_metrics_;
};

RectF SlotRight(RectF row, float width, float height, float inset = 16.0f);
void DrawFittedText(Frame& frame, RectF box, std::string_view text, float size, Color color,
                    TextAlign align = TextAlign::Left);
