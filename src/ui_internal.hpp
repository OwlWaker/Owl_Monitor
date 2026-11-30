#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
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

struct ProcessTableData
{
    std::vector<int> app_indices;
    std::vector<int> background_indices;
    double peak_cpu = 0;
    double peak_memory = 0;
    double peak_disk_rate = 0;
    double total_disk_rate = 0;
};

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

// Collects visible text and measurements before the draw pass begins.
class Frame
{
  public:
    Frame(Window& window, const Palette& theme) : palette(theme), window_(window) {}

    bool HandlesInput() const
    {
        return phase_ == Phase::Input;
    }

    bool IsPreparing() const
    {
        return phase_ == Phase::Prepare;
    }

    bool IsDrawing() const
    {
        return phase_ == Phase::Draw;
    }

    void Prepare()
    {
        phase_ = Phase::Prepare;
    }

    bool BeginDrawing(Color background)
    {
        // Each size is prepared as a full batch so an atlas rebuild keeps every label.
        for (const auto& [size, text] : text_by_size_)
        {
            window_.CacheText(text, size);
        }

        if (!window_.Redraw(background)) return false;

        phase_ = Phase::Draw;
        return true;
    }

    void DrawRect(RectF rect, Color color)
    {
        if (IsDrawing()) window_.DrawRect(rect, color);
    }

    void DrawRoundedRect(RectF rect, float radius, Color fill, Color border = {}, float thickness = 0)
    {
        if (IsDrawing()) window_.DrawRoundedRect(rect, radius, fill, border, thickness);
    }

    void DrawRoundedOutline(RectF rect, float radius, Color color, float thickness)
    {
        if (IsDrawing()) window_.DrawRoundedOutline(rect, radius, color, thickness);
    }

    void DrawLine(vk_window_lib::Point from, vk_window_lib::Point to, Color color, float thickness)
    {
        if (IsDrawing()) window_.DrawLine(from, to, color, thickness);
    }

    void DrawCircle(vk_window_lib::Point center, float radius, Color color)
    {
        if (IsDrawing()) window_.DrawCircle(center, radius, color);
    }

    void DrawCircleOutline(vk_window_lib::Point center, float radius, Color color, float thickness)
    {
        if (IsDrawing()) window_.DrawCircleOutline(center, radius, color, thickness);
    }

    void PushScissor(RectF rect)
    {
        if (IsDrawing()) window_.PushScissor(rect);
    }

    void PopScissor()
    {
        if (IsDrawing()) window_.PopScissor();
    }

    void DrawTexture(RectF rect, const vk_window_lib::Texture& texture)
    {
        if (IsDrawing()) window_.DrawTexture(rect, texture);
    }

    void DrawText(RectF rect, std::string_view text, Color color, float size, TextAlign align)
    {
        if (IsDrawing())
        {
            window_.DrawText(rect, text, color, size, align);
            return;
        }

        // Newlines preserve contextual shaping within each label.
        std::string& batch = text_by_size_[size];

        if (!batch.empty()) batch += '\n';

        batch += text;
    }

    float GetTextWidth(std::string_view text, float size)
    {
        auto& widths = text_widths_[size];
        const auto found = widths.find(text);

        if (found != widths.end()) return found->second;

        const float width = window_.GetTextWidth(text, size);
        widths.emplace(text, width);
        return width;
    }

    vk_window_lib::LineMetrics GetLineMetrics(float size)
    {
        const auto found = line_metrics_.find(size);

        if (found != line_metrics_.end()) return found->second;

        return line_metrics_.emplace(size, window_.GetLineMetrics(size)).first->second;
    }

    const Palette& palette;
    std::optional<owl_detail::ProcessTableData> process_table_data;

  private:
    enum class Phase
    {
        Input,
        Prepare,
        Draw
    };

    Window& window_;
    Phase phase_ = Phase::Input;
    std::unordered_map<float, std::string> text_by_size_;
    std::unordered_map<float, std::map<std::string, float, std::less<>>> text_widths_;
    std::unordered_map<float, vk_window_lib::LineMetrics> line_metrics_;
};

RectF SlotRight(RectF row, float width, float height, float inset = 16.0f);
void DrawFittedText(Frame& frame, RectF box, std::string_view text, float size, Color color,
                    TextAlign align = TextAlign::Left);
vk_window_lib::WindowBackdropOptions LiquidGlassBackdrop();
