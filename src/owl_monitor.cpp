#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <signal.h>
#include <unordered_set>
#include <utility>

#include <vk_window_lib/color_palette.hpp>

#include "owl_monitor.hpp"
#include "platform.hpp"

using vk_window_lib::MakeColorFromHex;
using vk_window_lib::TextAlign;
using vk_window_lib::WithAlpha;
using vk_window_lib::Window;
using sys::Tr;

namespace input
{
namespace
{

constexpr double kWheelStep = 50.0;

void AppendUtf8(std::string& out, char32_t codepoint)
{
    if (codepoint == 0) return;

    if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) codepoint = U'\ufffd';

    const unsigned int cp = static_cast<unsigned int>(codepoint);
    if (cp < 0x80)
    {
        out += static_cast<char>(cp);
    }
    else if (cp < 0x800)
    {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}
}

void InputState::OnEvent(const vk_window_lib::WindowEvent& event)
{
    switch (event.type)
    {
    case vk_window_lib::WindowEventType::FocusLost: *this = {}; break;
    case vk_window_lib::WindowEventType::Scroll:

        if (event.precise)
        {
            scroll_accum_ += (double)event.scroll.y;
        }
        else
        {
            scroll_accum_ += (double)event.scroll.y * kWheelStep;
        }
        break;
    case vk_window_lib::WindowEventType::TextInput: AppendUtf8(keys_.typed, event.codepoint); break;
    case vk_window_lib::WindowEventType::KeyPress: {
        const bool cmd = event.modifiers.super;
        switch (event.key)
        {
        case vk_window_lib::Key::Backspace: ++keys_.backspace; break;
        case vk_window_lib::Key::Delete: ++keys_.del; break;
        case vk_window_lib::Key::Left:
            if (cmd) keys_.home = true;
            else ++keys_.left;
            break;
        case vk_window_lib::Key::Right:
            if (cmd) keys_.end = true;
            else ++keys_.right;
            break;
        case vk_window_lib::Key::Home: keys_.home = true; break;
        case vk_window_lib::Key::End: keys_.end = true; break;
        case vk_window_lib::Key::Escape: keys_.escape = true; break;
        case vk_window_lib::Key::Enter: keys_.enter = true; break;
        case vk_window_lib::Key::V:
            if (cmd) keys_.typed += platform::ReadClipboardUtf8();
            break;
        default: break;
        }
        break;
    }
    default: break;
    }
}

}

namespace
{
constexpr float kTitleBarH = 44.0f;
constexpr float kSearchWidth = 304.0f;
constexpr float kWindowCornerRadius = 14.0f;
constexpr float kPageCornerRadius = 11.0f;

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

constexpr Palette kLightTheme{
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

constexpr Palette kDarkTheme{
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

vk_window_lib::WindowBackdropOptions LiquidGlassBackdrop()
{
    return {.material = vk_window_lib::BackdropMaterial::Glass, .corner_radius = kWindowCornerRadius};
}
}

struct ProcessRows
{
    std::vector<int> apps;
    std::vector<int> background;
    double max_cpu = 0;
    double max_mem = 0;
    double max_disk = 0;
    double total_disk = 0;
};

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
    std::optional<ProcessRows> process_rows;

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

void DrawTextInRect(Frame& r, RectF rc, std::string_view text, float size, Color color, TextAlign align)
{
    if (r.HandlesInput() || text.empty() || rc.w <= 0) return;

    const auto metrics = r.GetLineMetrics(size);
    rc.y += (rc.h - metrics.ascent - metrics.descent) * 0.5f;
    r.DrawText(rc, text, color, size, align);
}

std::string FormatBytes(double bytes)
{
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = bytes;
    int i = 0;
    while (v >= 1024 && i < 4)
    {
        v /= 1024;
        ++i;
    }
    char buf[32];
    if (i == 0)
    {
        std::snprintf(buf, sizeof buf, "%.0f %s", v, units[i]);
    }
    else
    {
        std::snprintf(buf, sizeof buf, "%.1f %s", v, units[i]);
    }
    return buf;
}

std::string FormatPercent(double v)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.1f%%", v);
    return buf;
}

void UiLayout::Compute(float w, float h)
{
    compact_nav = w < 920.0f;
    float sidebar_width = 178.0f;

    if (compact_nav) sidebar_width = 62.0f;

    constexpr float kOuterInset = 12.0f;
    constexpr float kNavInset = 8.0f;
    constexpr float kNavItemH = 40.0f;
    const float nav_w = sidebar_width - kNavInset * 2.0f;
    content = {sidebar_width, kTitleBarH, w - sidebar_width - kOuterInset, h - kTitleBarH - kOuterInset};
    top_title = {83.0f, 0.0f, 180.0f, kTitleBarH};
    top_search = {w - kSearchWidth - kOuterInset, 7.0f, kSearchWidth, 30.0f};

    nav[0] = {kNavInset, content.y + 12.0f, nav_w, kNavItemH};
    nav[1] = {kNavInset, nav[0].y + kNavItemH + 4.0f, nav_w, kNavItemH};
    nav[2] = {kNavInset, content.GetBottom() - kNavItemH * 2.0f - 4.0f, nav_w, kNavItemH};
    nav[3] = {kNavInset, content.GetBottom() - kNavItemH, nav_w, kNavItemH};

    const float page_header_bottom = content.y + kPagePadY + kPageTitleH;
    const float table_y = page_header_bottom + 4.0f;
    process_table = {content.x + kPagePadX, table_y, content.w - kPagePadX * 2.0f, content.GetBottom() - table_y - 18.0f};
    end_button = {content.GetRight() - kPagePadX - 126.0f, content.y + kPagePadY + 9.0f, 126.0f, 32.0f};
}


namespace
{

int Utf8Prev(const std::string& s, int i)
{
    if (i <= 0) return 0;
    int j = i - 1;
    while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80)
    {
        --j;
    }
    return j;
}

int Utf8Next(const std::string& s, int i)
{
    const int n = (int)s.size();
    if (i >= n) return n;
    int j = i + 1;
    while (j < n && ((unsigned char)s[j] & 0xC0) == 0x80)
    {
        ++j;
    }
    return j;
}

constexpr float kSearchPadX = 10.0f;
constexpr float kSearchFontSize = 13.0f;
constexpr float kSegW = 58.0f;
constexpr float kSegGap = 6.0f;
constexpr float kSegH = 28.0f;

RectF SlotRight(RectF row, float w, float h, float inset = 16.0f)
{
    return RectF{row.GetRight() - inset - w, row.GetCenterY() - h * 0.5f, w, h};
}

void DrawFittedText(Frame& r, RectF box, std::string_view text, float size, Color color, TextAlign align = TextAlign::Left)
{
    if (r.HandlesInput() || box.w <= 0) return;

    if (r.GetTextWidth(text, size) <= box.w)
    {
        DrawTextInRect(r, box, text, size, color, align);
        return;
    }

    constexpr std::string_view ellipsis = "…";
    const float space = box.w - r.GetTextWidth(ellipsis, size);

    if (space <= 0.0f) return;

    std::string label(text);
    do
    {
        label.resize(Utf8Prev(label, (int)label.size()));
    } while (r.GetTextWidth(label, size) > space);

    DrawTextInRect(r, box, label + std::string(ellipsis), size, color, align);
}
}

UiHit UiTest(UiFrame& ui, RectF box)
{
    const int id = ui.next_id++;
    const bool hover = box.Contains(ui.mx, ui.my);
    if (hover) ui.hover_id = id;
    const bool click = hover && ui.pressed;
    ui.clicked = ui.clicked || click;
    return {hover, click};
}

bool DrawSecondaryButton(Frame& r, UiFrame& ui, RectF box, const std::string& label)
{
    const UiHit h = UiTest(ui, box);
    Color background = r.palette.card;
    Color border = r.palette.border;
    if (h.hover)
    {
        background = r.palette.hover;
        border = r.palette.accent;
    }
    r.DrawRoundedRect(box, 6, background, border, 1);
    DrawTextInRect(r, box, label, 13, r.palette.text, TextAlign::Center);
    return h.click;
}

bool DrawLinkButton(Frame& r, UiFrame& ui, RectF box, const std::string& label)
{
    const UiHit h = UiTest(ui, box);
    if (h.hover)
    {
        r.DrawRoundedRect(box, 8, r.palette.accent);
        DrawTextInRect(r, box, label, 12, r.palette.on_accent, TextAlign::Center);
    }
    else
    {
        r.DrawRoundedRect(box, 8, r.palette.card, r.palette.accent, 1);
        DrawTextInRect(r, box, label, 12, r.palette.accent, TextAlign::Center);
    }
    return h.click;
}

int DrawSegments(Frame& r, UiFrame& ui, RectF box, const std::vector<std::string>& labels, int selected)
{
    if (labels.empty()) return -1;
    const float n = (float)labels.size();
    const float cell_w = (box.w - (n - 1.0f) * kSegGap) / n;
    int clicked = -1;
    for (size_t i = 0; i < labels.size(); ++i)
    {
        const RectF cell{box.x + (float)i * (cell_w + kSegGap), box.y, cell_w, box.h};
        const UiHit h = UiTest(ui, cell);
        const bool active = ((int)i == selected);
        if (active)
        {
            r.DrawRoundedRect(cell, 6, r.palette.accent);
        }
        else
        {
            Color background = r.palette.track;
            if (h.hover) background = r.palette.hover;
            r.DrawRoundedRect(cell, 6, background, r.palette.border, 1);
        }
        Color text = r.palette.text;
        if (active) text = r.palette.on_accent;
        DrawTextInRect(r, cell, labels[i], 13, text, TextAlign::Center);
        if (h.click) clicked = (int)i;
    }
    return clicked;
}

int DrawOptionRow(Frame& r, UiFrame& ui, Color label_color, RectF row, const std::string& label, const std::vector<std::string>& options,
                  int selected)
{
    DrawTextInRect(r, row, label, 14, label_color);
    const float group_w = (float)options.size() * kSegW + (float)(options.size() - 1) * kSegGap;
    return DrawSegments(r, ui, SlotRight(row, group_w, kSegH), options, selected);
}

void DrawInfoRow(Frame& r, Color label_color, Color value_color, RectF row, const std::string& label, const std::string& value)
{
    DrawTextInRect(r, row, label, 14, label_color);
    DrawTextInRect(r, SlotRight(row, 300.0f, row.h, 0.0f), value, 13, value_color, TextAlign::Right);
}

bool SearchBoxTick(SearchBoxState& st, float dt)
{
    if (!st.focused)
    {
        st.blink = 0;
        st.caret_on = true;
        return false;
    }
    constexpr float kPeriod = 0.53f;
    st.blink += dt;
    if (st.blink < kPeriod) return false;
    st.blink = 0;
    st.caret_on = !st.caret_on;
    return true;
}

bool SearchBoxApplyKeys(const input::KeyEvents& keys, std::string& text, SearchBoxState& st)
{
    if (!st.focused || !keys.Any()) return false;
    bool changed = false;

    st.blink = 0;
    st.caret_on = true;
    st.caret = std::max(0, std::min(st.caret, (int)text.size()));

    if (keys.home)
    {
        st.caret = 0;
        changed = true;
    }
    if (keys.end)
    {
        st.caret = (int)text.size();
        changed = true;
    }
    for (int i = 0; i < keys.left; ++i)
    {
        const int p = Utf8Prev(text, st.caret);
        if (p != st.caret)
        {
            st.caret = p;
            changed = true;
        }
    }
    for (int i = 0; i < keys.right; ++i)
    {
        const int n = Utf8Next(text, st.caret);
        if (n != st.caret)
        {
            st.caret = n;
            changed = true;
        }
    }
    for (int i = 0; i < keys.del; ++i)
    {
        if (st.caret >= (int)text.size()) break;
        text.erase(st.caret, (size_t)(Utf8Next(text, st.caret) - st.caret));
        changed = true;
    }
    for (int i = 0; i < keys.backspace; ++i)
    {
        if (st.caret <= 0) break;
        const int p = Utf8Prev(text, st.caret);
        text.erase((size_t)p, (size_t)(st.caret - p));
        st.caret = p;
        changed = true;
    }
    if (!keys.typed.empty())
    {
        text.insert((size_t)st.caret, keys.typed);
        st.caret += (int)keys.typed.size();
        changed = true;
    }
    if (keys.escape)
    {
        text.clear();
        st.caret = 0;
        st.focused = false;
        changed = true;
    }
    else if (keys.enter)
    {
        st.focused = false;
        changed = true;
    }
    return changed;
}

bool DrawSearchBox(Frame& r, UiFrame& ui, RectF box, const std::string& text, const std::string& placeholder, SearchBoxState& st)
{
    const UiHit h = UiTest(ui, box);
    if (h.click)
    {

        st.focused = true;
        st.caret = (int)text.size();
        st.blink = 0;
        st.caret_on = true;
    }

    if (r.HandlesInput()) return h.click;

    r.DrawRoundedRect(box, 7, r.palette.row, r.palette.border, 1);
    if (st.focused) r.DrawRoundedRect({box.x + 5.0f, box.GetBottom() - 2.0f, box.w - 10.0f, 2.0f}, 1.0f, r.palette.accent);

    const float icon_x = box.x + 15.0f;
    const float icon_y = box.GetCenterY() - 1.0f;
    r.DrawCircleOutline({icon_x, icon_y}, 4.0f, r.palette.secondary, 1.2f);
    r.DrawLine({icon_x + 3.0f, icon_y + 3.0f}, {icon_x + 6.0f, icon_y + 6.0f}, r.palette.secondary, 1.2f);

    constexpr float kTextInset = 30.0f;
    const float avail = box.w - kTextInset - kSearchPadX;
    const std::string_view query = text;
    const float full_w = r.GetTextWidth(query, kSearchFontSize);
    const float pre_w = r.GetTextWidth(query.substr(0, (size_t)st.caret), kSearchFontSize);
    float scroll = 0.0f;
    if (full_w > avail) scroll = std::min(full_w - avail + 4.0f, std::max(0.0f, pre_w - avail + 4.0f));

    const float base_x = box.x + kTextInset - scroll;
    const RectF label{base_x, box.y, avail, box.h};
    r.PushScissor({box.x + kTextInset, box.y + 1.0f, avail + 4.0f, box.h - 2.0f});
    DrawTextInRect(r, label, query, kSearchFontSize, r.palette.text);
    if (query.empty()) DrawTextInRect(r, label, placeholder, kSearchFontSize, r.palette.muted);

    if (st.focused && st.caret_on) r.DrawRoundedRect({base_x + pre_w, box.y + 5, 1.5f, std::max(4.0f, box.h - 10)}, 0.75f, r.palette.text);

    r.PopScissor();
    return h.click;
}

void DrawCard(Frame& r, RectF box)
{
    r.DrawRoundedRect(box, 8, r.palette.card, r.palette.border, 1);
}

void DrawCardTitle(Frame& r, RectF rc, const char* zh, const char* en)
{
    DrawTextInRect(r, rc, Tr(zh, en), 15, r.palette.secondary);
}

std::vector<RectF> CardRows(const RectF& card, int rows, float row_h)
{
    std::vector<RectF> out;
    out.reserve((std::size_t)rows + 1);
    const float x = card.x + kCardPadX;
    const float width = std::max(0.0f, card.w - kCardPadX * 2.0f);
    float y = card.y + kCardPadY;
    out.push_back(RectF{x, y, width, kCardTitleH});
    y += kCardTitleH;
    for (int i = 0; i < rows; ++i)
    {
        out.push_back(RectF{x, y, width, row_h});
        y += row_h;
    }
    return out;
}

std::vector<RectF> LayoutCards(const RectF& content, const std::vector<float>& heights, float card_w)
{
    std::vector<RectF> out;
    out.reserve(heights.size());
    float y = content.y + kPagePadY + kPageTitleH;
    for (float height : heights)
    {
        out.push_back(RectF{content.x + kPagePadX, y, card_w, height});
        y += height + kCardGap;
    }
    return out;
}

void DrawPageTitle(Frame& r, const RectF& content, const char* zh, const char* en)
{
    const RectF heading{content.x + kPagePadX, content.y + kPagePadY, content.w - kPagePadX * 2, kPageTitleH};
    DrawTextInRect(r, heading, Tr(zh, en), kPageTitleSize, r.palette.text);
}

float CardHeight(int rows, float row_h)
{
    return kCardTitleH + (float)rows * row_h + kCardPadY * 2;
}

namespace
{
constexpr float kChartPadX = 2.0f;
constexpr float kChartPadY = 2.0f;

void DrawLineChart(Frame& r, RectF box, const std::vector<float>& data, Color line, float max_value)
{
    if (!r.IsDrawing()) return;

    const int n = (int)data.size();
    const float w = box.w - kChartPadX * 2;
    const float max_h = box.h - kChartPadY * 2;
    if (n <= 0 || w <= 0 || max_h <= 0) return;
    const float x0 = box.x + kChartPadX;
    const float bottom = box.GetBottom() - kChartPadY;
    const int cols = std::max(1, (int)w);
    const int used_cols = std::max(1, (int)std::ceil((float)(n - 1) / (float)(History::kHist - 1) * (float)cols));
    const int left_gap = std::max(0, cols - used_cols);
    const Color fill = WithAlpha(line, 0.16f);
    const auto to_y = [&](float value) { return bottom - std::clamp(value / max_value, 0.0f, 1.0f) * max_h; };
    for (int px = left_gap; px < cols; ++px)
    {
        const float fx = (float)(px - left_gap) / (float)std::max(1, used_cols - 1) * (float)(n - 1);
        const int i0 = (int)fx;
        const int i1 = std::min(i0 + 1, n - 1);
        const float v = data[i0] + (data[i1] - data[i0]) * (fx - (float)i0);
        const float y = to_y(v);
        if (bottom - y > 0) r.DrawRect(RectF{x0 + (float)px, y, 1, bottom - y}, fill);
    }

    if (n == 1) r.DrawCircle({x0 + (float)left_gap, to_y(data.front())}, 1.0f, line);

    for (int i = 1; i < n; ++i)
    {
        const float dx = (float)(used_cols - 1) / (float)(n - 1);
        const float x = x0 + (float)left_gap + (float)i * dx;
        r.DrawLine({x - dx, to_y(data[i - 1])}, {x, to_y(data[i])}, line, 1.35f);
    }
}
}

void Charts::DrawCoreBox(Frame& r, RectF box, int core_index, Color c)
{
    r.DrawRoundedRect(box, 4, r.palette.plot);
    if (core_index >= 0 && core_index < (int)hist.core_hist.size())
    {
        DrawRefLines(r, box);
        DrawAreaLine(r, box, hist.core_hist[core_index], c);
    }
    r.DrawRoundedOutline(box, 4, WithAlpha(c, 0.45f), 1);
}

void Charts::DrawCoreGrid(Frame& r, RectF area, int s_cores, int p_cores, int e_cores)
{
    const int total_cores = s_cores + p_cores + e_cores;
    if (total_cores <= 0 || area.w <= 0.0f || area.h <= 0.0f) return;

    constexpr float kGap = 5.0f;
    constexpr float kLevelGap = 8.0f;

    struct Group
    {
        int count;
        Color color;
    };
    const Group groups[] = {{s_cores, r.palette.purple}, {p_cores, r.palette.accent}, {e_cores, r.palette.green}};
    const int max_columns = std::max({s_cores, p_cores, e_cores});
    int group_count = 0;
    for (const Group& group : groups)
    {
        if (group.count > 0) ++group_count;
    }

    float box = 0.0f;
    int per_row = 1;
    for (int columns = 1; columns <= max_columns; ++columns)
    {
        int rows = 0;
        for (const Group& group : groups)
        {
            rows += (group.count + columns - 1) / columns;
        }
        const float bw = (area.w - (float)(columns - 1) * kGap) / (float)columns;
        const float gaps = (float)(rows - group_count) * kGap + (float)(group_count - 1) * kLevelGap;
        const float bh = (area.h - gaps) / (float)rows;
        const float candidate = std::min({bw, bh, 72.0f});
        if (candidate >= box)
        {
            box = candidate;
            per_row = columns;
        }
    }

    if (box < 6.0f) return;

    float y = area.y;
    int index = 0;
    for (const Group& group : groups)
    {
        if (group.count == 0) continue;

        int remain = group.count;
        while (remain > 0)
        {
            const int count = std::min(per_row, remain);
            float x = area.x;
            for (int i = 0; i < count; ++i, ++index)
            {
                DrawCoreBox(r, RectF{x, y, box, box}, index, group.color);
                x += box + kGap;
            }
            remain -= count;
            y += box + kGap;
        }
        y += kLevelGap - kGap;
    }
}

void Charts::DrawAreaLine(Frame& r, RectF box, const std::vector<float>& data, Color line)
{
    DrawLineChart(r, box, data, line, 100.0f);
}

void Charts::DrawRateLine(Frame& r, RectF box, const std::vector<float>& data, Color line, float max_value)
{
    if (max_value <= 0.0f)
    {
        for (float v : data)
        {
            max_value = std::max(max_value, v);
        }
    }
    if (max_value <= 0.0f) max_value = 1.0f;
    DrawLineChart(r, box, data, line, max_value);
}

void Charts::DrawRefLines(Frame& r, RectF box)
{
    if (!r.IsDrawing()) return;

    const float x0 = box.x + kChartPadX;
    const float line_w = box.w - kChartPadX * 2;
    const float y0 = box.y + kChartPadY;
    const float h = box.h - kChartPadY * 2;
    if (line_w < 1.0f || h <= 0.0f) return;

    const float bottom = box.GetBottom() - kChartPadY;
    for (int p = 25; p <= 75; p += 25)
    {
        r.DrawRect(RectF{x0, bottom - (float)p * 0.01f * h, line_w, 1}, r.palette.grid);
    }

    const int columns = std::clamp((int)(line_w / 40), 2, 12);
    for (int i = 1; i < columns; ++i)
    {
        r.DrawRect({x0 + line_w * (float)i / (float)columns, y0, 1, h}, r.palette.grid);
    }
}


namespace
{
const char* const kNavLabelsZh[kNavCount] = {"性能", "进程", "设置", "关于"};
const char* const kNavLabelsEn[kNavCount] = {"Performance", "Processes", "Settings", "About"};
}

TaskManager::TaskManager(Window& window) : window_(window), os_version_(sys::OsVersion())
{
    sys::SampleCpuInfo(cpu_);
    sys::SampleGpuInfo(gpu_);
    sampler_.SampleOverview(ov_);
    sampler_.SampleProcs(procs_);
    ApplySort();
}

bool TaskManager::Resize(vk_window_lib::Size size)
{
    if (size.width <= 0 || size.height <= 0 || (size.width == layout_size_.width && size.height == layout_size_.height)) return false;

    layout_.Compute(size.width, size.height);
    window_.SetTitlebarRegion({0.0f, 0.0f, layout_.top_search.x - 8.0f, kTitleBarH});
    layout_size_ = size;
    return true;
}

void TaskManager::ApplySort()
{
    auto& st = processes_page_;
    std::sort(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& a, const sys::ProcInfo& b) {
        int cmp = 0;
        switch (st.sort_col)
        {
        case 0: {
            std::string na = a.name;
            if (!a.display_name.empty()) na = a.display_name;

            std::string nb = b.name;
            if (!b.display_name.empty()) nb = b.display_name;
            cmp = na.compare(nb);
            break;
        }
        case 1: cmp = (a.pid > b.pid) - (a.pid < b.pid); break;
        case 2: cmp = a.name.compare(b.name); break;
        case 3: cmp = (a.cpu_percent > b.cpu_percent) - (a.cpu_percent < b.cpu_percent); break;
        case 4: cmp = (a.mem_bytes > b.mem_bytes) - (a.mem_bytes < b.mem_bytes); break;
        case 5: {
            const double da = a.disk_read_bs + a.disk_write_bs;
            const double db = b.disk_read_bs + b.disk_write_bs;
            cmp = (da > db) - (da < db);
            break;
        }
        }
        if (st.sort_asc) return cmp < 0;

        return cmp > 0;
    });
}

void TaskManager::SelectProcess(int index)
{
    if (index >= 0 && index < (int)procs_.size()) sel_pid_ = procs_[index].pid;
}

void TaskManager::UpdateEndProcess(float dt)
{
    if (pending_pid_ < 0 || end_stage_ != EndStage::None) return;
    pending_timer_ += dt;
    if (pending_timer_ < settings_page_.end_wait) return;
    if (sys::ProcessExists(pending_pid_))
    {
        end_pid_ = pending_pid_;
        std::string message = Tr("进程未退出，是否强制结束？", "The process did not exit. Force end?");
        end_msg_ = message + " (PID " + std::to_string(end_pid_) + ")";
        end_stage_ = EndStage::ForceConfirm;
        platform::ConfirmSheet(window_.GetNativeHandle(), Tr("强制结束", "Force end"), end_msg_.c_str(), Tr("强制结束", "Force end"),
                               Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
    }
    else
    {
        sel_pid_ = -1;
        redraw_request_ = true;
    }
    pending_pid_ = -1;
}

bool TaskManager::UpdateScroll(double scroll_delta)
{
    auto& st = processes_page_;
    if (page_ != Page::Processes || scroll_delta == 0 || st.list_view_h <= 0) return false;

    st.scroll -= (float)scroll_delta;
    st.scroll = std::clamp(st.scroll, 0.0f, std::max(0.0f, st.list_content_h - st.list_view_h));
    return true;
}

bool TaskManager::UpdateRefresh(float dt)
{
    bool repaint = false;
    refresh_timer_ += dt;
    if (refresh_timer_ >= settings_page_.perf_interval)
    {
        refresh_timer_ = 0;
        repaint = true;
        sampler_.SampleOverview(ov_);

        std::vector<double> cores;
        if (sampler_.SampleCores(cores))
        {
            if (hist_.core_hist.size() != cores.size())
            {
                hist_.core_hist.clear();
                hist_.core_hist.resize(cores.size());
            }
            double sum = 0;
            for (size_t i = 0; i < cores.size(); ++i)
            {
                History::PushSmooth(hist_.core_hist[i], (float)cores[i]);
                sum += cores[i];
            }
            float cpu_average = 0.0f;
            if (!cores.empty()) cpu_average = (float)(sum / (double)cores.size());
            History::PushSmooth(hist_.cpu_hist, cpu_average);
        }

        const double gpu_util = sys::SampleGpuUtilization();
        if (gpu_util >= 0) hist_.gpu_util = (float)gpu_util;
        History::PushSmooth(hist_.gpu_hist, hist_.gpu_util);
        History::PushSmooth(hist_.disk_read_hist, (float)ov_.disk_read_bs);
        History::PushSmooth(hist_.disk_write_hist, (float)ov_.disk_write_bs);
        History::PushSmooth(hist_.mem_hist, (float)ov_.mem_percent);
    }

    proc_timer_ += dt;
    if (proc_timer_ >= settings_page_.proc_interval)
    {
        proc_timer_ = 0;
        repaint = true;
        if (sampler_.SampleProcs(procs_) && !app_icons_.empty())
        {
            std::unordered_set<int> active_pids;
            active_pids.reserve(procs_.size());
            for (const auto& process : procs_)
            {
                active_pids.insert(process.pid);
            }
            std::erase_if(app_icons_, [&](const auto& entry) { return !active_pids.contains(entry.first); });
        }
        ApplySort();

        if (sel_pid_ >= 0 && std::none_of(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& p) { return p.pid == sel_pid_; })) sel_pid_ = -1;
    }
    return repaint;
}

bool TaskManager::Update(double scroll_delta, const input::KeyEvents& keys, float dt)
{
    bool repaint = redraw_request_;
    redraw_request_ = false;
    UpdateEndProcess(dt);
    repaint |= UpdateScroll(scroll_delta);
    repaint |= UpdateRefresh(dt);
    if (SearchBoxApplyKeys(keys, processes_page_.search_text, processes_page_.search_box))
    {
        if (!keys.typed.empty() || keys.backspace || keys.del || keys.escape) processes_page_.scroll = 0.0f;

        repaint = true;
    }
    repaint |= SearchBoxTick(processes_page_.search_box, dt);
    return repaint;
}

void TaskManager::EndConfirmDone(int choice, void* user)
{
    auto* tm = static_cast<TaskManager*>(user);
    if (!tm) return;
    if (tm->end_stage_ == EndStage::Confirm && choice == 1)
    {
        int err = 0;
        sys::TerminateProcess(tm->end_pid_, SIGTERM, &err);
        if (err == 0)
        {
            tm->pending_pid_ = tm->end_pid_;
            tm->pending_timer_ = 0;
        }
        else
        {
            tm->sel_pid_ = -1;
        }
    }
    else if (tm->end_stage_ == EndStage::ForceConfirm)
    {
        if (choice == 1) sys::TerminateProcess(tm->end_pid_, SIGKILL);
        tm->pending_pid_ = -1;
        tm->sel_pid_ = -1;
    }
    tm->end_pid_ = -1;
    tm->end_stage_ = EndStage::None;

    tm->redraw_request_ = true;
}

void TaskManager::OnEndButtonClicked()
{
    if (page_ != Page::Processes || end_stage_ != EndStage::None || sel_pid_ < 0) return;
    std::string name;
    for (const auto& p : procs_)
    {
        if (p.pid != sel_pid_) continue;

        name = p.name;
        break;
    }
    end_pid_ = sel_pid_;
    end_msg_ = std::string(Tr("确定要结束进程", "End process")) + " \"" + name + "\" (" + std::to_string(sel_pid_) + ")?";
    end_stage_ = EndStage::Confirm;
    platform::ConfirmSheet(window_.GetNativeHandle(), Tr("结束进程", "End process"), end_msg_.c_str(), Tr("结束", "End"),
                           Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
}

bool TaskManager::DrawFrame(UiFrame ui)
{
    if (!window_.IsPresentable() || layout_size_.width <= 0 || layout_size_.height <= 0) return false;

    const Palette* theme = &kLightTheme;

    if (sys::SystemDarkMode()) theme = &kDarkTheme;

    Frame frame(window_, *theme);
    bool clicked = false;
    if (ui.pressed)
    {
        const bool search_clicked = DrawContents(frame, ui);
        clicked = ui.clicked;
        if (processes_page_.search_box.focused && !search_clicked)
        {
            processes_page_.search_box.focused = false;
            redraw_request_ = true;
        }
    }

    // Prepare resources using the same UI state and hover position that will be drawn.
    UiFrame paint{ui.mx, ui.my};
    frame.Prepare();
    DrawContents(frame, paint);

    if (paint.hover_id != last_hover_id_ || clicked)
    {
        last_hover_id_ = paint.hover_id;
        redraw_request_ = true;
    }

    Color background = theme->shell;

    if (HasLiquidGlass()) background = theme->glass_shell;

    if (!frame.BeginDrawing(background)) return false;

    try
    {
        UiFrame drawing{ui.mx, ui.my};
        DrawContents(frame, drawing);
    }
    catch (...)
    {
        window_.CancelDrawing();
        throw;
    }
    window_.Present();
    return true;
}

bool TaskManager::DrawContents(Frame& r, UiFrame& ui)
{
    DrawTitleBar(r);
    DrawNavigation(r, ui);
    r.DrawRoundedRect(layout_.content, kPageCornerRadius, r.palette.page, r.palette.border, 1.0f);
    bool search_clicked = false;
    switch (page_)
    {
    case Page::Overview: overview_panel_.Draw(r, ui); break;
    case Page::Processes:

        search_clicked = DrawSearchField(r, ui);
        DrawPageTitle(r, layout_.content, "进程", "Processes");
        DrawEndButton(r, ui);
        processes_panel_.Draw(r, ui);
        break;

    case Page::Settings: settings_panel_.Draw(r, ui); break;
    case Page::About: about_panel_.Draw(r, ui); break;
    }
    return search_clicked;
}

void TaskManager::DrawTitleBar(Frame& r)
{
    const RectF& title = layout_.top_title;
    const float x = title.x;
    const float y = title.GetCenterY() - 9.0f;
    r.DrawRoundedRect({x, y, 18, 18}, 5, r.palette.accent);
    r.DrawLine({x + 3, y + 12}, {x + 7, y + 8}, r.palette.on_accent, 1.4f);
    r.DrawLine({x + 7, y + 8}, {x + 11, y + 11}, r.palette.on_accent, 1.4f);
    r.DrawLine({x + 11, y + 11}, {x + 15, y + 5}, r.palette.on_accent, 1.4f);
    DrawTextInRect(r, {x + 27, title.y, title.w - 27, title.h}, Tr("猫头鹰监看器", "Owl Monitor"), 14, r.palette.text);
}

void TaskManager::DrawNavigation(Frame& r, UiFrame& ui)
{
    const float footer_y = layout_.nav[(int)Page::Settings].y - 9.0f;
    r.DrawLine({14, footer_y}, {layout_.content.x - 14, footer_y}, r.palette.border, 1.0f);

    std::array<UiHit, kNavCount> hits;
    for (int i = 0; i < kNavCount; ++i)
    {
        hits[i] = UiTest(ui, layout_.nav[i]);

        if (hits[i].click) page_ = (Page)i;
    }

    for (int i = 0; i < kNavCount; ++i)
    {
        const RectF& item = layout_.nav[i];
        const bool active = (int)page_ == i;
        Color ink = r.palette.secondary;
        if (active)
        {
            ink = r.palette.accent;
            r.DrawRoundedRect(item, 7, r.palette.selected);
            r.DrawRoundedRect({item.x + 1, item.GetCenterY() - 9, 3, 18}, 1.5f, ink);
        }
        else if (hits[i].hover) r.DrawRoundedRect(item, 7, r.palette.hover);

        float x = item.x + 23;
        const float y = item.GetCenterY();

        if (layout_.compact_nav) x = item.GetCenterX();

        switch ((Page)i)
        {
        case Page::Overview:

            r.DrawRoundedOutline({x - 8, y - 7, 16, 14}, 3, ink, 1.35f);
            r.DrawLine({x - 5, y + 3}, {x - 2, y}, ink, 1.35f);
            r.DrawLine({x - 2, y}, {x + 1, y + 2}, ink, 1.35f);
            r.DrawLine({x + 1, y + 2}, {x + 5, y - 3}, ink, 1.35f);
            break;

        case Page::Processes:

            for (float dy : {-5.0f, 0.0f, 5.0f})
            {
                r.DrawCircle({x - 6, y + dy}, 1, ink);
                r.DrawLine({x - 2, y + dy}, {x + 7, y + dy}, ink, 1.35f);
            }
            break;

        case Page::Settings:

            r.DrawLine({x - 7, y - 5}, {x + 7, y - 5}, ink, 1.35f);
            r.DrawLine({x - 7, y + 5}, {x + 7, y + 5}, ink, 1.35f);
            r.DrawLine({x - 2, y - 8}, {x - 2, y - 2}, ink, 1.65f);
            r.DrawLine({x + 3, y + 2}, {x + 3, y + 8}, ink, 1.65f);
            break;

        case Page::About:

            r.DrawCircleOutline({x, y}, 7, ink, 1.35f);
            r.DrawCircle({x, y - 3}, 0.9f, ink);
            r.DrawLine({x, y}, {x, y + 3}, ink, 1.35f);
            break;
        }

        if (!layout_.compact_nav)
        {
            DrawTextInRect(r, {item.x + 43, item.y, item.w - 43, item.h}, Tr(kNavLabelsZh[i], kNavLabelsEn[i]), 14, ink);
        }
    }
}

bool TaskManager::DrawSearchField(Frame& r, UiFrame& ui)
{
    auto& st = processes_page_;
    return DrawSearchBox(r, ui, layout_.top_search, st.search_text, Tr("搜索名称或 PID", "Search by name or PID"), st.search_box);
}

void TaskManager::DrawEndButton(Frame& r, UiFrame& ui)
{
    const RectF& button = layout_.end_button;
    const bool enabled = sel_pid_ >= 0 && end_stage_ == EndStage::None;
    UiHit hit{};

    if (enabled) hit = UiTest(ui, button);

    Color fill = r.palette.card;
    Color ink = r.palette.text;

    if (!enabled) ink = WithAlpha(r.palette.muted, 0.60f);

    if (hit.hover) fill = r.palette.header;

    r.DrawRoundedRect(button, 6, fill, r.palette.border, 1);
    const float x = button.x + 19;
    const float y = button.GetCenterY();
    r.DrawCircleOutline({x, y}, 6.0f, ink, 1.2f);
    r.DrawLine({x - 2.2f, y - 2.2f}, {x + 2.2f, y + 2.2f}, ink, 1.2f);
    r.DrawLine({x - 2.2f, y + 2.2f}, {x + 2.2f, y - 2.2f}, ink, 1.2f);
    DrawTextInRect(r, {button.x + 33, button.y, button.w - 37, button.h}, Tr("结束进程", "End process"), 13, ink);

    if (hit.click) OnEndButtonClicked();
}

bool TaskManager::HasLiquidGlass() const
{
    return window_.GetBackdrop().material == vk_window_lib::BackdropMaterial::Glass;
}

void TaskManager::SetLiquidGlass(bool enabled)
{
    if (enabled == HasLiquidGlass()) return;

    vk_window_lib::WindowBackdropOptions backdrop;

    if (enabled) backdrop = LiquidGlassBackdrop();

    window_.SetBackdrop(backdrop);
    redraw_request_ = true;
}


namespace
{
constexpr float kMiniPadX = 3.0f;
constexpr float kMiniPadY = 4.0f;
constexpr float kStatLabelH = 20.0f;
constexpr float kStatValueH = 26.0f;
constexpr float kStatGap = 2.0f;
constexpr float kStatRowGap = 8.0f;
constexpr float kMemRowH = 56.0f;

struct PageColumns
{
    RectF list;
    RectF detail;
};

PageColumns OverviewColumns(const RectF& content)
{
    constexpr float kListWidth = 193.0f;
    constexpr float kGap = 22.0f;
    const float x = content.x + kPagePadX;
    const float y = content.y + kPagePadY + kPageTitleH + 4.0f;
    const float width = content.w - kPagePadX * 2.0f;
    const float height = content.GetBottom() - y - 20.0f;
    return {{x, y, kListWidth, height}, {x + kListWidth + kGap, y, std::max(0.0f, width - kListWidth - kGap), height}};
}

RectF DeviceItem(const RectF& list, int index)
{
    constexpr float kGap = 6.0f;
    constexpr float kHeight = 70.0f;
    return {list.x, list.y + (float)index * (kHeight + kGap), list.w, kHeight};
}

struct DetailColumnRects
{
    RectF label;
    RectF usage;
    RectF sub_label;
    RectF bar;
    RectF stats;
};

DetailColumnRects DetailColumn(const RectF& rc)
{
    constexpr float kPadX = 4.0f;
    constexpr float kPadTop = 6.0f;
    constexpr float kLabelH = 20.0f;
    constexpr float kLabelGap = 4.0f;
    constexpr float kSubLabelH = 18.0f;
    constexpr float kSubLabelGap = 4.0f;
    constexpr float kBarH = 28.0f;
    constexpr float kBarGap = 18.0f;
    constexpr float kUsageGap = 26.0f;
    const float x = rc.x + kPadX;
    const float width = std::max(0.0f, rc.w - kPadX * 2.0f);
    float y = rc.y + kPadTop;

    DetailColumnRects out;
    out.label = RectF{x, y, width, kLabelH};
    y += kLabelH + kLabelGap;
    const float fixed_below = kSubLabelH + kSubLabelGap + kBarH + kBarGap + 3.0f * kMemRowH + kUsageGap;
    out.usage = RectF{x, y, width, std::max(0.0f, rc.GetBottom() - y - fixed_below)};
    y = out.usage.y + out.usage.h + kUsageGap;
    out.sub_label = RectF{x, y, width, kSubLabelH};
    y += kSubLabelH + kSubLabelGap;
    out.bar = RectF{x, y, width, kBarH};
    y += kBarH + kBarGap;
    out.stats = RectF{x, y, width, 3.0f * kMemRowH};
    return out;
}

RectF EqualCell(const RectF& row, int index, int count)
{
    const float cell_width = row.w / (float)count;
    return RectF{row.x + (float)index * cell_width, row.y, cell_width, row.h};
}

void DrawStatCell(Frame& r, RectF cell, const std::string& label, const std::string& value)
{
    DrawFittedText(r, {cell.x, cell.y, cell.w - 6, kStatLabelH}, label, 12, r.palette.muted);
    DrawFittedText(r, {cell.x, cell.y + kStatLabelH + kStatGap, cell.w - 6, kStatValueH}, value, 19, r.palette.text);
}

void DrawStatRow(Frame& r, RectF row, const std::string& label_a, const std::string& value_a, const std::string& label_b,
                 const std::string& value_b)
{
    DrawStatCell(r, EqualCell(row, 0, 2), label_a, value_a);
    DrawStatCell(r, EqualCell(row, 1, 2), label_b, value_b);
}

std::string ChartHistoryLabel(float interval)
{
    return std::to_string((int)(interval * History::kHist)) + Tr(" 秒", " s");
}

void DrawChartLabels(Frame& r, RectF box, std::string_view history, const std::string& peak)
{
    DrawTextInRect(r, {box.GetRight() - 122, box.y - 20, 122, 18}, peak, 12, r.palette.muted, TextAlign::Right);
    DrawTextInRect(r, {box.x, box.GetBottom() + 2, 100, 16}, history, 11, r.palette.muted);
    DrawTextInRect(r, {box.GetRight() - 30, box.GetBottom() + 2, 30, 16}, "0", 11, r.palette.muted, TextAlign::Right);
}

void DrawChartBlock(Frame& r, Charts& charts, RectF box, const std::vector<float>& data, Color color, std::string_view history,
                    const std::string& peak)
{
    r.DrawRoundedRect(box, 5, r.palette.plot);
    charts.DrawRefLines(r, box);
    charts.DrawAreaLine(r, box, data, color);
    r.DrawRoundedOutline(box, 5, r.palette.border, 1);
    DrawChartLabels(r, box, history, peak);
}

std::vector<float> DiskTotalSeries(const History& hist)
{
    std::vector<float> out(std::max(hist.disk_read_hist.size(), hist.disk_write_hist.size()), 0.0f);
    for (size_t i = 0; i < hist.disk_read_hist.size(); ++i)
    {
        out[i] += hist.disk_read_hist[i];
    }
    for (size_t i = 0; i < hist.disk_write_hist.size(); ++i)
    {
        out[i] += hist.disk_write_hist[i];
    }
    return out;
}

float SeriesMax(const std::vector<float>& a, const std::vector<float>& b = {})
{
    float max_value = 0.0f;
    for (float v : a)
    {
        max_value = std::max(max_value, v);
    }
    for (float v : b)
    {
        max_value = std::max(max_value, v);
    }
    return max_value;
}
}

void OverviewPanel::Draw(Frame& r, UiFrame& ui)
{
    const RectF& content = owner_.layout_.content;
    const PageColumns columns = OverviewColumns(content);
    DrawPageTitle(r, content, "性能", "Performance");

    DrawDeviceList(r, ui, columns.list);

    const Device dev = owner_.overview_dev_;
    std::string_view label;
    std::string value;
    switch (dev)
    {
    case Device::Cpu:

        label = "CPU";
        value = owner_.cpu_.model;
        break;

    case Device::Memory:

        label = Tr("内存", "Memory");
        value = FormatBytes(owner_.ov_.mem_total);
        break;

    case Device::Disk:

        label = Tr("磁盘", "Disk");
        value = FormatBytes(owner_.ov_.disk_total);
        break;

    default:

        label = "GPU";
        value = owner_.gpu_.name;
        break;
    }
    const RectF& detail = columns.detail;
    r.DrawLine({detail.x - 11, detail.y}, {detail.x - 11, detail.GetBottom()}, r.palette.divider, 1);
    DrawTextInRect(r, {detail.x + 4, detail.y, detail.w, 39}, label, 25, r.palette.text);
    const float value_w = detail.w * 0.62f;
    DrawFittedText(r, {detail.GetRight() - value_w - 4, detail.y + 2, value_w, 39}, value, 14, r.palette.secondary, TextAlign::Right);
    const RectF body{detail.x, detail.y + 42, detail.w, detail.h - 42};
    switch (dev)
    {
    case Device::Cpu: DrawCpuDetail(r, body); break;
    case Device::Memory: DrawMemoryDetail(r, body); break;
    case Device::Disk: DrawDiskDetail(r, body); break;
    default: DrawGpuDetail(r, body); break;
    }
}

void OverviewPanel::DrawDeviceList(Frame& r, UiFrame& ui, RectF list)
{
    auto& tm = owner_;
    auto& hist = tm.hist_;
    auto& ov = tm.ov_;

    const char* names[] = {"CPU", Tr("内存", "Memory"), Tr("磁盘", "Disk"), "GPU"};
    float cpu_now = 0.0f;
    if (!hist.cpu_hist.empty()) cpu_now = hist.cpu_hist.back();
    const float values[] = {cpu_now, (float)ov.mem_percent, (float)(ov.disk_read_bs + ov.disk_write_bs), hist.gpu_util};

    for (int i = 0; i < (int)Device::Count; ++i)
    {
        const RectF item = DeviceItem(list, i);
        const UiHit hit = UiTest(ui, item);

        if (hit.click) tm.overview_dev_ = (Device)i;

        const bool selected = ((int)tm.overview_dev_ == i);
        if (selected)
        {
            r.DrawRoundedRect(item, 7, r.palette.selected, r.palette.border, 1);
            r.DrawRoundedRect({item.x + 1, item.GetCenterY() - 11, 3, 22}, 1.5f, r.palette.accent);
        }
        else if (hit.hover) r.DrawRoundedRect(item, 7, r.palette.hover, r.palette.border, 1);

        else r.DrawRoundedRect(item, 7, r.palette.card, r.palette.border, 1);

        constexpr float kItemPadX = 12.0f;
        constexpr float kItemPadY = 9.0f;
        constexpr float kThumbWidth = 67.0f;
        constexpr float kThumbHeight = 50.0f;
        constexpr float kItemGap = 10.0f;
        const RectF thumb{item.x + kItemPadX, item.y + kItemPadY, kThumbWidth, kThumbHeight};
        const RectF text_col{thumb.x + kThumbWidth + kItemGap, item.y + kItemPadY, std::max(0.0f, item.w - kItemPadX * 2.0f - kThumbWidth - kItemGap),
                             std::max(0.0f, item.h - kItemPadY * 2.0f)};
        r.DrawRoundedRect(thumb, 6, r.palette.plot, r.palette.border, 1);

        const RectF mini{thumb.x + kMiniPadX, thumb.y + kMiniPadY, thumb.w - kMiniPadX * 2.0f, thumb.h - kMiniPadY * 2.0f};
        switch ((Device)i)
        {
        case Device::Cpu: tm.charts_.DrawAreaLine(r, mini, hist.cpu_hist, r.palette.blue); break;
        case Device::Memory: tm.charts_.DrawAreaLine(r, mini, hist.mem_hist, r.palette.purple); break;
        case Device::Disk: {
            const std::vector<float> disk = DiskTotalSeries(hist);
            tm.charts_.DrawRateLine(r, mini, disk, r.palette.green, SeriesMax(disk));
            break;
        }
        default: tm.charts_.DrawAreaLine(r, mini, hist.gpu_hist, r.palette.orange); break;
        }

        Color name_text = r.palette.secondary;
        if (selected) name_text = r.palette.text;
        DrawTextInRect(r, RectF{text_col.x, text_col.y, text_col.w, 22}, names[i], 15, name_text);

        std::string value_text = FormatPercent(values[i]);
        if (i == (int)Device::Disk) value_text = FormatBytes(values[i]) + "/s";
        DrawFittedText(r, {text_col.x, text_col.y + 24, text_col.w, 20}, value_text, 15, r.palette.text);
    }
}

void OverviewPanel::DrawCpuDetail(Frame& r, RectF rc)
{
    auto& tm = owner_;
    const auto& cpu = tm.cpu_;
    const auto& ov = tm.ov_;
    const auto& hist = tm.hist_;

    const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
    const float stats_height = 2.0f * stat_cell_h + kStatRowGap;
    const float x = rc.x + 4.0f;
    const float width = std::max(0.0f, rc.w - 8.0f);
    const RectF label_row{x, rc.y + 6, width, 20};
    const RectF stats{x, rc.GetBottom() - stats_height, width, stats_height};
    const float chart_y = label_row.GetBottom() + 3.0f;
    const float chart_h = std::max(0.0f, stats.y - chart_y - 53.0f) * 0.55f;
    const RectF chart{x, chart_y, width, chart_h};
    const RectF core_label_row{x, chart.GetBottom() + 23.0f, width, 20};
    const float grid_top = core_label_row.GetBottom() + 4.0f;
    const RectF grid{x, grid_top, width, std::max(0.0f, stats.y - grid_top - 10.0f)};

    DrawTextInRect(r, label_row, Tr("CPU 总体利用率", "Overall CPU utilization"), 13, r.palette.muted);
    DrawChartBlock(r, tm.charts_, chart, hist.cpu_hist, r.palette.blue, ChartHistoryLabel(tm.settings_page_.perf_interval), "100%");
    DrawTextInRect(r, core_label_row, Tr("逻辑处理器", "Logical processors"), 13, r.palette.muted);
    tm.charts_.DrawCoreGrid(r, grid, cpu.s_cores, cpu.p_cores, cpu.e_cores);

    auto cell_at = [&](int row, int column) {
        const RectF row_rc{stats.x, stats.y + (float)row * (stat_cell_h + kStatRowGap), stats.w, stat_cell_h};
        return EqualCell(row_rc, column, 4);
    };
    float cpu_utilization = 0.0f;
    if (!hist.cpu_hist.empty()) cpu_utilization = hist.cpu_hist.back();
    DrawStatCell(r, cell_at(0, 0), Tr("利用率", "Utilization"), FormatPercent(cpu_utilization));
    DrawStatCell(r, cell_at(0, 1), Tr("核心", "Cores"), std::to_string(cpu.physical));
    DrawStatCell(r, cell_at(0, 2), Tr("逻辑处理器", "Logical processors"), std::to_string(cpu.logical));
    DrawStatCell(r, cell_at(0, 3), Tr("进程", "Processes"), std::to_string(ov.proc_count));

    std::string core_label;
    std::string core_count;
    auto append_core = [&](int n, const char* tag) {
        if (n <= 0) return;
        if (!core_label.empty())
        {
            core_label += " / ";
            core_count += " / ";
        }
        core_label += tag;
        core_count += std::to_string(n);
    };
    append_core(cpu.s_cores, "S");
    append_core(cpu.p_cores, "P");
    append_core(cpu.e_cores, "E");
    core_label += Tr(" 核", " cores");
    DrawStatCell(r, cell_at(1, 0), Tr("L1 缓存", "L1 cache"), FormatBytes(cpu.cache.l1d));
    std::string l2 = "—";
    if (cpu.cache.l2 > 0) l2 = FormatBytes(cpu.cache.l2);
    DrawStatCell(r, cell_at(1, 1), Tr("L2 缓存", "L2 cache"), l2);

    std::string l3 = "—";
    if (cpu.cache.l3 > 0) l3 = FormatBytes(cpu.cache.l3);
    DrawStatCell(r, cell_at(1, 2), Tr("L3 缓存", "L3 cache"), l3);
    DrawStatCell(r, cell_at(1, 3), core_label, core_count);
}

void OverviewPanel::DrawMemoryDetail(Frame& r, RectF rc)
{
    auto& tm = owner_;
    const auto& ov = tm.ov_;
    const auto& hist = tm.hist_;
    const DetailColumnRects c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("内存使用", "Memory usage"), 13, r.palette.muted);
    DrawChartBlock(r, tm.charts_, c.usage, hist.mem_hist, r.palette.purple, ChartHistoryLabel(tm.settings_page_.perf_interval),
                   FormatBytes(ov.mem_total));

    DrawTextInRect(r, c.sub_label, Tr("内存构成", "Memory composition"), 13, r.palette.muted);
    r.DrawRoundedRect(c.bar, 3, r.palette.track);
    const double parts[] = {ov.mem_app, ov.mem_wired, ov.mem_compressed, ov.mem_cached};
    const Color colors[] = {r.palette.accent, r.palette.blue, r.palette.purple, r.palette.green};
    const double total = parts[0] + parts[1] + parts[2] + parts[3];
    float x = c.bar.x;
    for (int i = 0; i < 4; ++i)
    {
        float w = 0.0f;
        if (total > 0.0) w = c.bar.w * (float)(parts[i] / total);
        if (w > 1.0f) r.DrawRect(RectF{x, c.bar.y, w, c.bar.h}, colors[i]);
        x += w;
    }
    r.DrawRoundedOutline(c.bar, 3, r.palette.border, 1);

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    DrawStatRow(r, row(0), Tr("已使用 (已压缩)", "In use (compressed)"), Tr("可用", "Available"),
                FormatBytes(ov.mem_used) + " (" + FormatBytes(ov.mem_compressed) + ")", FormatBytes(std::max(0.0, ov.mem_total - ov.mem_used)));
    DrawStatRow(r, row(1), Tr("已提交", "Committed"), Tr("已缓存文件", "Cached files"),
                FormatBytes(ov.mem_used + ov.mem_cached) + " / " + FormatBytes(ov.mem_total), FormatBytes(ov.mem_cached));
    DrawStatRow(r, row(2), Tr("App 内存", "App memory"), Tr("联动内存", "Wired memory"), FormatBytes(ov.mem_app), FormatBytes(ov.mem_wired));
}

void OverviewPanel::DrawDiskDetail(Frame& r, RectF rc)
{
    auto& tm = owner_;
    const auto& ov = tm.ov_;
    const auto& hist = tm.hist_;
    const DetailColumnRects c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("磁盘使用", "Disk usage"), 13, r.palette.muted);
    const float max_rate = SeriesMax(hist.disk_read_hist, hist.disk_write_hist);
    r.DrawRoundedRect(c.usage, 5, r.palette.plot);
    tm.charts_.DrawRefLines(r, c.usage);
    tm.charts_.DrawRateLine(r, c.usage, hist.disk_read_hist, r.palette.green, max_rate);
    tm.charts_.DrawRateLine(r, c.usage, hist.disk_write_hist, r.palette.yellow, max_rate);
    r.DrawRoundedOutline(c.usage, 5, r.palette.border, 1);
    DrawChartLabels(r, c.usage, ChartHistoryLabel(tm.settings_page_.perf_interval), FormatBytes(max_rate) + "/s");

    DrawTextInRect(r, c.sub_label, Tr("读 / 写速率", "Read / Write rate"), 13, r.palette.muted);
    const double read = ov.disk_read_bs;
    const double write = ov.disk_write_bs;
    r.DrawRoundedRect(c.bar, 3, r.palette.track);
    if (read + write > 0.01)
    {
        const float split = (float)(read / (read + write));
        r.DrawRect(RectF{c.bar.x, c.bar.y, c.bar.w * split, c.bar.h}, r.palette.green);
        r.DrawRect(RectF{c.bar.x + c.bar.w * split, c.bar.y, c.bar.w * (1.0f - split), c.bar.h}, r.palette.yellow);
    }
    r.DrawRoundedOutline(c.bar, 3, r.palette.border, 1);

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    std::string read_text = FormatBytes(ov.disk_read_bs) + "/s";
    std::string write_text = FormatBytes(ov.disk_write_bs) + "/s";
    DrawStatRow(r, row(0), Tr("读速率", "Read"), Tr("写速率", "Write"), read_text, write_text);
    DrawStatRow(r, row(1), Tr("总速率", "Total"), Tr("容量", "Capacity"), FormatBytes(ov.disk_read_bs + ov.disk_write_bs) + "/s",
                FormatBytes(ov.disk_total));
    DrawStatRow(r, row(2), Tr("已用", "Used"), Tr("可用", "Available"), FormatBytes(std::max(0.0, ov.disk_total - ov.disk_free)),
                FormatBytes(ov.disk_free));
}

void OverviewPanel::DrawGpuDetail(Frame& r, RectF rc)
{
    auto& tm = owner_;
    const auto& ov = tm.ov_;
    const auto& gpu = tm.gpu_;
    const auto& hist = tm.hist_;
    const DetailColumnRects c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("GPU 使用", "GPU usage"), 13, r.palette.muted);
    DrawChartBlock(r, tm.charts_, c.usage, hist.gpu_hist, r.palette.orange, ChartHistoryLabel(tm.settings_page_.perf_interval), "100%");

    std::string arch = Tr("架构 · ", "Architecture · ") + gpu.arch;
    if (gpu.cores > 0) arch += std::string(Tr(" · 核心 × ", " · Cores × ")) + std::to_string(gpu.cores);
    DrawTextInRect(r, c.sub_label, arch, 13, r.palette.muted);

    r.DrawRoundedRect(c.bar, 3, r.palette.track, r.palette.border, 1);
    if (gpu.mem_bytes > 0.0)
    {
        const double frac = std::min(1.0, gpu.mem_bytes / std::max(1.0, ov.mem_total));
        r.DrawRect(RectF{c.bar.x, c.bar.y, c.bar.w * (float)frac, c.bar.h}, r.palette.orange);
    }

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    std::string gpu_core_count = "—";
    if (gpu.cores > 0) gpu_core_count = std::to_string(gpu.cores);
    DrawStatRow(r, row(0), Tr("利用率", "Utilization"), Tr("核心", "Cores"), FormatPercent(hist.gpu_util), gpu_core_count);
    DrawStatRow(r, row(1), Tr("架构", "Architecture"), Tr("显存 / 统一内存", "VRAM / Unified memory"), gpu.arch, FormatBytes(gpu.mem_bytes));
    DrawStatRow(r, row(2), Tr("名称", "Name"), Tr("图形接口", "Graphics API"), gpu.name, "Vulkan / MoltenVK");
}


namespace
{
constexpr float kProcRowH = 35.0f;
constexpr float kGroupH = 34.0f;
constexpr int kColumnCount = 6;
constexpr float kTextCellInset = 9.0f;
constexpr float kMetricCellInset = 4.0f;

std::array<RectF, kColumnCount> ColumnRects(const RectF& table, float y)
{
    // Allow for sort arrows and formatted values such as 8888.8% and 1024.0 MB/s.
    constexpr float kPidWidth = 52.0f;
    constexpr float kCpuWidth = 67.0f;
    constexpr float kMemoryWidth = 82.0f;
    constexpr float kDiskWidth = 102.0f;
    constexpr float kFixedWidth = kPidWidth + kCpuWidth + kMemoryWidth + kDiskWidth;
    const float text_width = std::max(0.0f, table.w - 16.0f - kFixedWidth);
    const float name_width = text_width * 0.6f;
    const std::array<float, kColumnCount> widths = {name_width, kPidWidth, text_width - name_width, kCpuWidth, kMemoryWidth, kDiskWidth};
    std::array<RectF, kColumnCount> out{};
    float x = table.x + 6.0f;
    for (int i = 0; i < kColumnCount; ++i)
    {
        out[i] = {x, y, widths[i], kProcRowH};
        x += widths[i];
    }
    return out;
}

RectF InsetCell(RectF cell, float inset = kTextCellInset)
{
    return {cell.x + inset, cell.y, cell.w - 2.0f * inset, cell.h};
}

void DrawUsageCell(Frame& r, RectF cell, const std::string& label, Color color, double value, double peak)
{
    if (peak > 0.0 && value > 0.0)
    {
        const float strength = (float)std::clamp(value / peak, 0.0, 1.0);
        const float width = (cell.w - 8.0f) * strength;
        r.DrawRoundedRect({cell.x + 3.0f, cell.y + 4.0f, cell.w - 6.0f, cell.h - 8.0f}, 4, WithAlpha(color, 0.08f + strength * 0.20f));

        if (width >= 1.0f)
        {
            r.DrawRoundedRect({cell.x + 4.0f, cell.GetBottom() - 6.0f, width, 2.0f}, 1, WithAlpha(color, 0.66f));
        }
    }
    DrawFittedText(r, InsetCell(cell, kMetricCellInset), label, 13, r.palette.text, TextAlign::Right);
}

std::string Lower(std::string s)
{
    for (char& ch : s)
    {
        ch = (char)std::tolower((unsigned char)ch);
    }
    return s;
}

bool MatchesSearch(const sys::ProcInfo& p, const std::string& query)
{
    if (query.empty()) return true;
    return Lower(p.name).find(query) != std::string::npos || Lower(p.display_name).find(query) != std::string::npos ||
           std::to_string(p.pid).find(query) != std::string::npos;
}
}

void ProcessesPanel::Draw(Frame& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    auto& st = tm.processes_page_;
    const RectF& table = tm.layout_.process_table;
    r.DrawRoundedRect(table, 7, r.palette.row, r.palette.border, 1);
    DrawHeader(r, ui);
    if (!r.process_rows)
    {
        auto& rows = r.process_rows.emplace();
        const std::string query = Lower(st.search_text);
        for (int i = 0; i < (int)tm.procs_.size(); ++i)
        {
            const sys::ProcInfo& p = tm.procs_[i];
            const double disk = p.disk_read_bs + p.disk_write_bs;
            rows.max_cpu = std::max(rows.max_cpu, p.cpu_percent);
            rows.max_mem = std::max(rows.max_mem, p.mem_bytes);
            rows.max_disk = std::max(rows.max_disk, disk);
            rows.total_disk += disk;

            if (!MatchesSearch(p, query)) continue;

            if (p.is_app) rows.apps.push_back(i);

            else rows.background.push_back(i);
        }
    }
    const auto& rows = *r.process_rows;
    DrawTotalRow(r, rows.total_disk);

    const float list_top = table.y + 2.0f * kProcRowH;
    const RectF list{table.x + 1.0f, list_top, table.w - 2.0f, table.GetBottom() - list_top - 6.0f};
    r.PushScissor(list);

    const bool over_list = list.Contains(ui.mx, ui.my);
    st.list_view_h = list.h;
    if (rows.apps.empty() && rows.background.empty())
    {
        st.list_content_h = 0.0f;
        st.scroll = 0.0f;
        const RectF empty{list.x, list.y + 30.0f, list.w, 40.0f};
        const char* label = Tr("没有可显示的进程", "No processes to display");

        if (!st.search_text.empty()) label = Tr("没有找到匹配的进程", "No matching processes");

        DrawTextInRect(r, empty, label, 14, r.palette.secondary, TextAlign::Center);
        r.PopScissor();
        return;
    }

    size_t shown = 0;

    if (st.group_front_open) shown += rows.apps.size();

    if (st.group_bg_open) shown += rows.background.size();

    const float content_h = kProcRowH * (float)shown + 2.0f * kGroupH;
    st.list_content_h = content_h;
    st.scroll = std::clamp(st.scroll, 0.0f, std::max(0.0f, content_h - list.h));
    float y = list.y - st.scroll;

    auto draw_group = [&](const std::vector<int>& indices, bool& open, const char* zh, const char* en) {
        const RectF group{list.x, y, list.w, kGroupH};
        if (group.GetBottom() > list.y && group.y < list.GetBottom())
        {
            UiHit hit{};

            if (over_list) hit = UiTest(ui, group);

            if (hit.click) open = !open;

            if (hit.hover) r.DrawRect(group, r.palette.hover);

            const float cx = group.x + 17.0f;
            const float cy = group.GetCenterY();
            if (open)
            {
                r.DrawLine({cx - 4.0f, cy - 2.0f}, {cx, cy + 2.0f}, r.palette.secondary, 1.4f);
                r.DrawLine({cx, cy + 2.0f}, {cx + 4.0f, cy - 2.0f}, r.palette.secondary, 1.4f);
            }
            else
            {
                r.DrawLine({cx - 2.0f, cy - 4.0f}, {cx + 2.0f, cy}, r.palette.secondary, 1.4f);
                r.DrawLine({cx + 2.0f, cy}, {cx - 2.0f, cy + 4.0f}, r.palette.secondary, 1.4f);
            }
            const RectF label{group.x + 30.0f, group.y, group.w - 42.0f, group.h};
            DrawTextInRect(r, label, std::string(Tr(zh, en)) + " (" + std::to_string(indices.size()) + ")", 14, r.palette.text);
        }
        y += kGroupH;

        if (!open) return;

        for (int index : indices)
        {
            if (y + kProcRowH > list.y && y < list.GetBottom())
            {
                DrawProcessRow(r, ui, tm.procs_[index], index, y, over_list, rows.max_cpu, rows.max_mem, rows.max_disk);
            }
            y += kProcRowH;
        }
    };
    draw_group(rows.apps, st.group_front_open, "应用", "Apps");
    draw_group(rows.background, st.group_bg_open, "后台进程", "Background processes");

    if (content_h - list.h > 0.5f) DrawScrollBar(r, list, content_h);

    r.PopScissor();
}

void ProcessesPanel::DrawHeader(Frame& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    auto& st = tm.processes_page_;
    const RectF& table = tm.layout_.process_table;
    r.DrawRoundedRect({table.x + 2.0f, table.y + 2.0f, table.w - 4.0f, kProcRowH - 2.0f}, 5, r.palette.header);
    const auto cols = ColumnRects(table, table.y);
    const char* const names[kColumnCount] = {Tr("名称", "Name"), "PID", Tr("进程名", "Process name"), "CPU", Tr("内存", "Memory"),
                                             Tr("磁盘", "Disk")};
    const int sort_col = st.sort_col;
    for (int c = 0; c < kColumnCount; ++c)
    {
        const RectF cell = cols[c];
        const UiHit hit = UiTest(ui, cell);
        std::string label = names[c];
        Color ink = r.palette.secondary;
        if (c == sort_col)
        {
            ink = r.palette.accent;
            if (st.sort_asc) label += " ↑";

            else label += " ↓";
        }

        if (hit.hover) r.DrawRoundedRect({cell.x + 2, cell.y + 3, cell.w - 4, cell.h - 5}, 4, r.palette.hover);

        TextAlign align = TextAlign::Right;
        float inset = kMetricCellInset;
        if (c == 0 || c == 2)
        {
            align = TextAlign::Left;
            inset = kTextCellInset;
        }

        DrawFittedText(r, InsetCell(cell, inset), label, 13, ink, align);

        if (hit.click)
        {
            st.sort_asc = st.sort_col == c && !st.sort_asc;
            st.sort_col = c;
            tm.ApplySort();
        }
    }
}

void ProcessesPanel::DrawTotalRow(Frame& r, double disk)
{
    TaskManager& tm = owner_;
    const RectF& table = tm.layout_.process_table;
    const RectF row{table.x + 1.0f, table.y + kProcRowH, table.w - 2.0f, kProcRowH};
    r.DrawLine({row.x, row.GetBottom()}, {row.GetRight(), row.GetBottom()}, r.palette.divider, 1.0f);

    float cpu = 0.0f;

    if (!tm.hist_.cpu_hist.empty()) cpu = tm.hist_.cpu_hist.back();

    const auto cols = ColumnRects(table, row.y);
    DrawTextInRect(r, InsetCell(cols[0]), Tr("总计", "Total"), 14, r.palette.secondary);
    DrawFittedText(r, InsetCell(cols[3], kMetricCellInset), FormatPercent(cpu), 14, r.palette.text, TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[4], kMetricCellInset), FormatPercent(tm.ov_.mem_percent), 14, r.palette.text, TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[5], kMetricCellInset), FormatBytes(disk) + "/s", 14, r.palette.text, TextAlign::Right);
}

void ProcessesPanel::DrawProcessRow(Frame& r, UiFrame& ui, const sys::ProcInfo& p, int index, float y, bool over_list, double max_cpu,
                                    double max_mem, double max_disk)
{
    TaskManager& tm = owner_;
    const RectF& table = tm.layout_.process_table;
    const RectF row{table.x + 1.0f, y, table.w - 2.0f, kProcRowH};
    UiHit hit{};

    if (over_list) hit = UiTest(ui, row);

    if (hit.click) tm.SelectProcess(index);

    if (p.pid == tm.sel_pid_)
    {
        r.DrawRoundedRect({row.x + 3, row.y + 1, row.w - 12, row.h - 2}, 4, r.palette.selected);
        r.DrawRoundedRect({row.x + 3, row.GetCenterY() - 7, 3, 14}, 1.5f, r.palette.accent);
    }
    else if (hit.hover) r.DrawRect(row, r.palette.hover);

    r.DrawRect({row.x + 8.0f, row.GetBottom() - 1.0f, row.w - 20.0f, 1.0f}, r.palette.divider);
    const auto cols = ColumnRects(table, y);
    const RectF name_cell = InsetCell(cols[0]);
    constexpr float kIconWidth = 17.0f;
    constexpr float kIconGap = 9.0f;
    const RectF icon{name_cell.x, name_cell.GetCenterY() - kIconWidth * 0.5f, kIconWidth, kIconWidth};
    const RectF name{icon.x + kIconWidth + kIconGap, y, name_cell.w - kIconWidth - kIconGap, row.h};

    if (r.IsPreparing() && !tm.app_icons_.contains(p.pid))
    {
        tm.app_icons_.emplace(p.pid, platform::LoadAppIcon(tm.window_, p.pid));
    }

    const auto icon_entry = tm.app_icons_.find(p.pid);

    if (icon_entry != tm.app_icons_.end() && icon_entry->second.IsValid()) r.DrawTexture(icon, icon_entry->second);

    else
    {
        Color icon_color = r.palette.secondary;

        if (p.is_app) icon_color = r.palette.accent;

        r.DrawRoundedRect(icon, 4, WithAlpha(icon_color, 0.14f));
        r.DrawRoundedOutline({icon.x + 4, icon.y + 5, 9, 7}, 2, icon_color, 1);
    }

    if (p.frontmost) r.DrawCircle({icon.GetRight() - 1, icon.y + 1}, 3.0f, r.palette.green);

    const bool missing = p.name.empty() && p.display_name.empty();
    constexpr const char* na = "N/A";
    std::string_view name_text = p.display_name;

    if (name_text.empty()) name_text = p.name;

    if (missing) name_text = na;

    DrawFittedText(r, name, name_text, 14, r.palette.text);
    DrawFittedText(r, InsetCell(cols[1], kMetricCellInset), std::to_string(p.pid), 13, r.palette.muted, TextAlign::Right);
    std::string_view process_name = p.name;

    if (process_name.empty()) process_name = na;

    DrawFittedText(r, InsetCell(cols[2]), process_name, 13, r.palette.secondary);

    const double disk = p.disk_read_bs + p.disk_write_bs;
    if (missing)
    {
        for (int column = 3; column <= 5; ++column)
        {
            DrawTextInRect(r, InsetCell(cols[column], kMetricCellInset), na, 13, r.palette.muted, TextAlign::Right);
        }
    }
    else
    {
        DrawUsageCell(r, cols[3], FormatPercent(p.cpu_percent), r.palette.blue, p.cpu_percent, max_cpu);
        DrawUsageCell(r, cols[4], FormatBytes(p.mem_bytes), r.palette.purple, p.mem_bytes, max_mem);
        DrawUsageCell(r, cols[5], FormatBytes(disk) + "/s", r.palette.green, disk, max_disk);
    }
}

void ProcessesPanel::DrawScrollBar(Frame& r, RectF list, float content_h)
{
    const float max_scroll = std::max(0.0f, content_h - list.h);
    constexpr float kTrackWidth = 4.0f;
    const float track_x = list.GetRight() - 10.0f;
    r.DrawRoundedRect(RectF{track_x, list.y, kTrackWidth, list.h}, 2, r.palette.track);
    const float thumb_h = std::max(24.0f, list.h * (list.h / content_h));
    const float thumb_y = list.y + (list.h - thumb_h) * std::min(1.0f, owner_.processes_page_.scroll / max_scroll);
    r.DrawRoundedRect(RectF{track_x, thumb_y, kTrackWidth, thumb_h}, 2, r.palette.secondary);
}


namespace
{
constexpr float kSettingsRowH = 42.0f;
constexpr std::array<float, 4> kRefreshOptions{0.5f, 1.0f, 2.0f, 5.0f};
constexpr std::array<float, 4> kProcOptions{1.0f, 2.0f, 5.0f, 10.0f};
constexpr std::array<float, 4> kEndOptions{1.0f, 2.0f, 5.0f, 10.0f};

std::string FormatSeconds(float v)
{
    char buf[16];
    if (v < 1.0f)
    {
        std::snprintf(buf, sizeof buf, "%.1f", (double)v);
    }
    else
    {
        std::snprintf(buf, sizeof buf, "%.0f", (double)v);
    }
    return std::string(buf) + Tr("秒", " s");
}

template <std::size_t N> int OptionIndex(const std::array<float, N>& options, float value)
{
    int best = 0;
    for (int i = 1; i < (int)N; ++i)
    {
        if (std::fabs(options[i] - value) < std::fabs(options[best] - value)) best = i;
    }
    return best;
}

template <std::size_t N> std::vector<std::string> OptionLabels(const std::array<float, N>& options)
{
    std::vector<std::string> out;
    out.reserve(N);
    for (float option : options)
    {
        out.push_back(FormatSeconds(option));
    }
    return out;
}
}

void SettingsPanel::Draw(Frame& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    const RectF content = tm.layout_.content;
    auto& settings = tm.settings_page_;
    DrawPageTitle(r, content, "设置", "Settings");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    const auto boxes =
        LayoutCards(content, {CardHeight(2, kSettingsRowH), CardHeight(2, kSettingsRowH), CardHeight(2, kSettingsRowH), 32.0f}, card_w);

    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 2, kSettingsRowH);
        DrawCardTitle(r, rows[0], "刷新", "Refresh");
        r.PushScissor(boxes[0]);
        const int perf = DrawOptionRow(r, ui, r.palette.text, rows[1], Tr("性能页刷新间隔", "Performance refresh"),
                                       OptionLabels(kRefreshOptions), OptionIndex(kRefreshOptions, settings.perf_interval));
        if (perf >= 0)
        {
            settings.perf_interval = kRefreshOptions[(size_t)perf];
            tm.refresh_timer_ = 0;
        }
        const int proc = DrawOptionRow(r, ui, r.palette.text, rows[2], Tr("进程列表刷新间隔", "Process list refresh"),
                                       OptionLabels(kProcOptions), OptionIndex(kProcOptions, settings.proc_interval));
        if (proc >= 0)
        {
            settings.proc_interval = kProcOptions[(size_t)proc];
            tm.proc_timer_ = 0;
        }
        r.PopScissor();
    }

    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 2, kSettingsRowH);
        DrawCardTitle(r, rows[0], "进程结束", "End process");
        r.PushScissor(boxes[1]);
        const int wait = DrawOptionRow(r, ui, r.palette.text, rows[1], Tr("等待退出时间", "Wait before force quit"), OptionLabels(kEndOptions),
                                       OptionIndex(kEndOptions, settings.end_wait));
        if (wait >= 0) settings.end_wait = kEndOptions[(size_t)wait];
        const char* help = Tr("超过等待时间后，应用会提示是否强制结束。", "Owl Monitor offers to force quit after this delay.");
        DrawTextInRect(r, rows[2], help, 12, r.palette.muted);
        r.PopScissor();
    }

    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 2, kSettingsRowH);
        DrawCardTitle(r, rows[0], "外观", "Appearance");
        std::string theme_value = Tr("跟随系统（当前：浅色）", "Follow system (currently light)");
        if (&r.palette == &kDarkTheme) theme_value = Tr("跟随系统（当前：深色）", "Follow system (currently dark)");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("主题", "Theme"), theme_value);

        const RectF& row = rows[2];
        const RectF control = SlotRight(row, 90.0f, row.h, 0.0f);
        const UiHit hit = UiTest(ui, control);

        if (hit.click) tm.SetLiquidGlass(!tm.HasLiquidGlass());

        const RectF toggle = SlotRight(row, 39, 20, 0.0f);
        Color fill = r.palette.track;
        Color knob = r.palette.secondary;
        float x = toggle.x + 10.0f;
        const char* state = Tr("关闭", "Off");
        if (tm.HasLiquidGlass())
        {
            fill = r.palette.accent;
            knob = r.palette.on_accent;
            x = toggle.GetRight() - 10.0f;
            state = Tr("开启", "On");
        }

        DrawTextInRect(r, row, Tr("液态玻璃", "Liquid Glass"), 14, r.palette.text);
        DrawTextInRect(r, {control.x, row.y, 41.0f, row.h}, state, 13, r.palette.secondary, TextAlign::Right);
        Color border = r.palette.border;

        if (hit.hover) border = r.palette.secondary;

        r.DrawRoundedRect(toggle, 10, fill, border, 1);
        r.DrawCircle({x, toggle.GetCenterY()}, 6, knob);
    }

    if (DrawSecondaryButton(r, ui, boxes[3], Tr("恢复默认设置", "Reset to defaults")))
    {
        tm.SetLiquidGlass(true);
        settings = TaskManager::SettingsPageState{};
        tm.refresh_timer_ = 0;
        tm.proc_timer_ = 0;
    }
}


#ifndef OWL_VERSION
#define OWL_VERSION "dev"
#endif

namespace
{
constexpr float kAboutRowH = 25.0f;
constexpr float kBtnH = 30.0f;
constexpr const char* kProjectUrl = "https://github.com/OwlWaker/Owl_Monitor";
}

void AboutPanel::Draw(Frame& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    const RectF content = tm.layout_.content;
    DrawPageTitle(r, content, "关于", "About");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    const auto boxes = LayoutCards(content, {CardHeight(3, kAboutRowH), CardHeight(3, kAboutRowH), CardHeight(5, kAboutRowH)}, card_w);

    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 3, kAboutRowH);
        DrawCardTitle(r, rows[0], "应用信息", "Application");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("名称", "Name"), Tr("猫头鹰监看器", "Owl Monitor"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("版本", "Version"), std::string("v") + OWL_VERSION);
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("许可", "License"), "MIT");
    }

    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 3, kAboutRowH);
        DrawCardTitle(r, rows[0], "技术栈", "Tech stack");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("渲染后端", "Renderer"),
                    Tr("vk_window_lib（Vulkan / MoltenVK）", "vk_window_lib (Vulkan / MoltenVK)"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("窗口与输入", "Windowing"),
                    Tr("vk_window_lib（AppKit + GLFW）", "vk_window_lib (AppKit + GLFW)"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("语言与 UI", "Language & UI"),
                    Tr("C++20 / Objective-C++，自绘控件层", "C++20 / Objective-C++, self-drawn widget layer"));
    }

    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 5, kAboutRowH);
        DrawCardTitle(r, rows[0], "运行环境", "Environment");
        const sys::CpuInfo& cpu = tm.cpu_;
        const sys::GpuInfo& gpu = tm.gpu_;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("系统", "System"), tm.os_version_);
        std::string cpu_model = Tr("未知", "Unknown");
        if (!cpu.model.empty()) cpu_model = cpu.model;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("芯片", "Chip"), cpu_model);
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("物理 / 逻辑核心", "Physical / logical cores"),
                    std::to_string(cpu.physical) + " / " + std::to_string(cpu.logical));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[4], Tr("物理内存", "Memory"), FormatBytes(tm.ov_.mem_total));
        std::string gpu_name = Tr("未知", "Unknown");
        if (!gpu.name.empty()) gpu_name = gpu.name;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[5], Tr("图形", "Graphics"), gpu_name);
    }

    const float button_w = std::min(320.0f, card_w - 8.0f);
    const RectF button{content.x + kPagePadX + card_w - button_w, boxes[2].y + boxes[2].h + kCardGap, button_w, kBtnH};
    if (DrawLinkButton(r, ui, button, "github.com/OwlWaker/Owl_Monitor")) platform::OpenUrl(kProjectUrl);
}

vk_window_lib::WindowOptions CreateWindowOptions()
{
    const RectF area = vk_window_lib::Application::GetPrimaryWorkArea();

    vk_window_lib::WindowOptions options;
    options.size_limits = {.min_width = 800, .min_height = 600};
    options.width = std::clamp((int)(area.w - 80.0f), options.size_limits.min_width, 1160);
    options.height = std::clamp((int)(area.h - 80.0f), options.size_limits.min_height, 760);
    options.title = Tr("猫头鹰监看器", "Owl Monitor");
    options.position = vk_window_lib::Point{area.GetCenterX() - options.width * 0.5f, area.GetCenterY() - options.height * 0.5f};
    options.visible = false;
    options.backdrop = LiquidGlassBackdrop();
    options.font.font_config = {.atlas_size = 2048, .max_size_caches = 16};
    options.font.font_initialization = vk_window_lib::FontInitialization::Eager;
    return options;
}
