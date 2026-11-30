#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <utility>

#include "ui_internal.hpp"

using sys::Tr;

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
}

RectF SlotRight(RectF row, float w, float h, float inset)
{
    return RectF{row.GetRight() - inset - w, row.GetCenterY() - h * 0.5f, w, h};
}

void DrawFittedText(Frame& r, RectF box, std::string_view text, float size, Color color, TextAlign align)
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

// Chart drawing helpers used by the overview page.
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
