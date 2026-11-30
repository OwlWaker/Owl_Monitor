#include <algorithm>
#include <cstdio>
#include <string>
#include <type_traits>

#include "ui_internal.hpp"

using sys::Tr;

void Frame::Clear()
{
    commands_.clear();
    text_by_size_.clear();
    text_widths_.clear();
    line_metrics_.clear();
}

bool Frame::Present(Color background)
{
    // Cache each size as a full batch so every visible label survives an atlas rebuild.
    for (const auto& [size, text] : text_by_size_)
    {
        window_.CacheText(text, size);
    }

    if (!window_.Redraw(background)) return false;

    try
    {
        for (const auto& command : commands_)
        {
            std::visit([&](const auto& draw) {
                if constexpr (std::is_same_v<std::decay_t<decltype(draw)>, Text>)
                {
                    const std::string_view batch = text_by_size_.at(draw.size);
                    window_.DrawText(draw.rect, batch.substr(draw.offset, draw.length), draw.color, draw.size, draw.align);
                }
                else
                {
                    draw.Draw(window_);
                }
            }, command);
        }
    }
    catch (...)
    {
        window_.CancelDrawing();
        throw;
    }

    window_.Present();
    return true;
}

void Frame::DrawText(RectF rect, std::string_view text, Color color, float size, TextAlign align)
{
    // Line breaks keep each label's shaping independent within the glyph batch.
    std::string& batch = text_by_size_[size];

    if (!batch.empty()) batch += '\n';

    const std::size_t offset = batch.size();
    batch += text;
    commands_.emplace_back(Text{rect, offset, text.size(), color, size, align});
}

float Frame::GetTextWidth(std::string_view text, float size)
{
    auto& widths = text_widths_[size];
    const auto found = widths.find(text);

    if (found != widths.end()) return found->second;

    const float width = window_.GetTextWidth(text, size);
    widths.emplace(text, width);
    return width;
}

vk_window_lib::LineMetrics Frame::GetLineMetrics(float size)
{
    const auto found = line_metrics_.find(size);

    if (found != line_metrics_.end()) return found->second;

    return line_metrics_.emplace(size, window_.GetLineMetrics(size)).first->second;
}

void DrawTextInRect(Frame& r, RectF rc, std::string_view text, float size, Color color, TextAlign align)
{
    if (text.empty() || rc.w <= 0) return;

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
    if (box.w <= 0) return;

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
    const bool hover = box.Contains(ui.mx, ui.my);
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

SearchBoxEdit SearchBoxApplyKeys(const input::KeyEvents& keys, std::string& text, SearchBoxState& st)
{
    if (!st.focused || keys.empty()) return {};

    SearchBoxEdit result{.redraw = !st.caret_on};
    st.blink = 0;
    st.caret_on = true;
    st.caret = std::clamp(st.caret, 0, static_cast<int>(text.size()));
    const int initial_caret = st.caret;

    for (const auto& key : keys)
    {
        using input::EditAction;
        switch (key.action)
        {
        case EditAction::Home: st.caret = 0; break;
        case EditAction::End: st.caret = static_cast<int>(text.size()); break;
        case EditAction::Left: st.caret = Utf8Prev(text, st.caret); break;
        case EditAction::Right: st.caret = Utf8Next(text, st.caret); break;

        case EditAction::Delete:

            if (st.caret >= static_cast<int>(text.size())) break;

            text.erase(st.caret, Utf8Next(text, st.caret) - st.caret);
            result.text_changed = true;
            break;

        case EditAction::Backspace:
        {

            if (st.caret <= 0) break;

            const int previous = Utf8Prev(text, st.caret);
            text.erase(previous, st.caret - previous);
            st.caret = previous;
            result.text_changed = true;
            break;

        }
        case EditAction::InsertText:

            if (key.text.empty()) break;

            text.insert(st.caret, key.text);
            st.caret += static_cast<int>(key.text.size());
            result.text_changed = true;
            break;

        case EditAction::Escape:

            text.clear();
            st.caret = 0;
            result.text_changed = true;
            st.focused = false;
            break;

        case EditAction::Enter: st.focused = false; break;
        }

        if (!st.focused) break;
    }

    result.redraw |= result.text_changed || st.caret != initial_caret || !st.focused;
    return result;
}

void DrawSearchBox(Frame& r, RectF box, std::string_view query, std::string_view placeholder, const SearchBoxState& st)
{
    r.DrawRoundedRect(box, 7, r.palette.row, r.palette.border, 1);

    if (st.focused) r.DrawRoundedRect({box.x + 5.0f, box.GetBottom() - 2.0f, box.w - 10.0f, 2.0f}, 1.0f, r.palette.accent);

    const float icon_x = box.x + 15.0f;
    const float icon_y = box.GetCenterY() - 1.0f;
    r.DrawCircleOutline({icon_x, icon_y}, 4.0f, r.palette.secondary, 1.2f);
    r.DrawLine({icon_x + 3.0f, icon_y + 3.0f}, {icon_x + 6.0f, icon_y + 6.0f}, r.palette.secondary, 1.2f);

    constexpr float kTextInset = 30.0f;
    const float avail = box.w - kTextInset - kSearchPadX;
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
