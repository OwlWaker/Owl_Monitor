#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <type_traits>

#include "ui_internal.hpp"

RectF IntersectRects(RectF left, RectF right)
{
    const float x = std::max(left.x, right.x);
    const float y = std::max(left.y, right.y);
    return {x, y, std::max(0.0f, std::min(left.GetRight(), right.GetRight()) - x),
            std::max(0.0f, std::min(left.GetBottom(), right.GetBottom()) - y)};
}

void ExpandDamage(std::optional<RectF>& damage, RectF rect)
{
    if (rect.w <= 0.0f || rect.h <= 0.0f) return;

    if (!damage)
    {
        damage = rect;
        return;
    }

    const float x = std::min(damage->x, rect.x);
    const float y = std::min(damage->y, rect.y);
    damage = RectF{x, y, std::max(damage->GetRight(), rect.GetRight()) - x, std::max(damage->GetBottom(), rect.GetBottom()) - y};
}

bool Frame::Intersects(RectF bounds) const
{
    if (!region_) return true;

    const float margin = kRedrawMargin;
    const RectF expanded{bounds.x - margin, bounds.y - margin, bounds.w + 2.0f * margin, bounds.h + 2.0f * margin};
    const RectF overlap = IntersectRects(expanded, *region_);
    return overlap.w > 0.0f && overlap.h > 0.0f;
}

void Frame::Submit() const
{
    for (const auto& command : commands_)
    {
        std::visit(
            [&](const auto& draw) {
                using T = std::decay_t<decltype(draw)>;

                if constexpr (std::is_same_v<T, Text>)
                {
                    const std::string_view batch = text_by_size_.at(draw.size);
                    window_.DrawText(draw.rect, batch.substr(draw.offset, draw.length), draw.color, draw.size, draw.align);
                }
                else
                {
                    draw.Draw(window_);
                }
            },
            command);
    }
}

bool Frame::Present(Color background)
{
    // Keep all labels at a size in one request so they survive an atlas rebuild together.
    for (const auto& [font_size, text] : text_by_size_)
    {
        window_.CacheText(text, font_size);
    }

    bool started = false;

    if (region_) started = window_.RedrawRegion(*region_, background);

    else started = window_.Redraw(background);

    if (!started) return false;

    try
    {
        Submit();
        window_.Present();
    }
    catch (...)
    {
        window_.CancelDrawing();
        throw;
    }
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

static int Utf8Prev(const std::string& s, int i)
{
    if (i <= 0) return 0;
    int j = i - 1;
    while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80)
    {
        --j;
    }
    return j;
}

static int Utf8Next(const std::string& s, int i)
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

bool SearchBoxTick(SearchBoxState& st, double now)
{
    if (!st.focused || now < st.blink_deadline) return false;

    st.blink_deadline = now + kCaretBlinkPeriod;
    st.caret_on = !st.caret_on;
    return true;
}

SearchBoxEdit SearchBoxApplyKey(const EditEvent& key, std::string& text, SearchBoxState& st, double now)
{
    if (!st.focused) return {};

    SearchBoxEdit result{.redraw = !st.caret_on};
    st.blink_deadline = now + kCaretBlinkPeriod;
    st.caret_on = true;
    st.caret = std::clamp(st.caret, 0, static_cast<int>(text.size()));
    const int initial_caret = st.caret;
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

void DrawPageTitle(Frame& r, const RectF& content, const char* zh, const char* en)
{
    const RectF heading{content.x + kPagePadX, content.y + kPagePadY, content.w - kPagePadX * 2, kPageTitleH};
    DrawTextInRect(r, heading, Tr(zh, en), kPageTitleSize, r.palette.text);
}

// Settings controls and application information.

constexpr float kSegW = 58.0f;
constexpr float kSegGap = 6.0f;
constexpr float kSegH = 28.0f;

static RectF SlotRight(RectF row, float w, float h, float inset = 16.0f)
{
    return RectF{row.GetRight() - inset - w, row.GetCenterY() - h * 0.5f, w, h};
}

static void DrawSecondaryButton(Frame& r, RectF box, const std::string& label, bool hovered)
{
    Color background = r.palette.card;
    Color border = r.palette.border;
    if (hovered)
    {
        background = r.palette.hover;
        border = r.palette.accent;
    }
    r.DrawRoundedRect(box, 6, background, border, 1);
    DrawTextInRect(r, box, label, 13, r.palette.text, TextAlign::Center);
}

static void DrawLinkButton(Frame& r, RectF box, const std::string& label, bool hovered)
{
    if (hovered)
    {
        r.DrawRoundedRect(box, 8, r.palette.accent);
        DrawTextInRect(r, box, label, 12, r.palette.on_accent, TextAlign::Center);
    }
    else
    {
        r.DrawRoundedRect(box, 8, r.palette.card, r.palette.accent, 1);
        DrawTextInRect(r, box, label, 12, r.palette.accent, TextAlign::Center);
    }
}

static RectF OptionCell(RectF row, std::size_t count, std::size_t index)
{
    const float width = static_cast<float>(count) * kSegW + static_cast<float>(count - 1) * kSegGap;
    const RectF group = SlotRight(row, width, kSegH);
    return {group.x + static_cast<float>(index) * (kSegW + kSegGap), group.y, kSegW, group.h};
}

static void DrawOptionRow(Frame& r, RectF row, const std::string& label, const std::vector<std::string>& options, int selected,
                   std::optional<vk_window_lib::Point> pointer)
{
    DrawTextInRect(r, row, label, 14, r.palette.text);
    for (std::size_t index = 0; index < options.size(); ++index)
    {
        const RectF cell = OptionCell(row, options.size(), index);
        if (static_cast<int>(index) == selected)
        {
            r.DrawRoundedRect(cell, 6, r.palette.accent);
            DrawTextInRect(r, cell, options[index], 13, r.palette.on_accent, TextAlign::Center);
        }
        else
        {
            Color background = r.palette.track;

            if (pointer && cell.Contains(pointer->x, pointer->y)) background = r.palette.hover;

            r.DrawRoundedRect(cell, 6, background, r.palette.border, 1);
            DrawTextInRect(r, cell, options[index], 13, r.palette.text, TextAlign::Center);
        }
    }
}

static void DrawInfoRow(Frame& r, Color label_color, Color value_color, RectF row, const std::string& label, const std::string& value)
{
    DrawTextInRect(r, row, label, 14, label_color);
    DrawTextInRect(r, SlotRight(row, 300.0f, row.h, 0.0f), value, 13, value_color, TextAlign::Right);
}

static void DrawCard(Frame& r, RectF box)
{
    r.DrawRoundedRect(box, 8, r.palette.card, r.palette.border, 1);
}

static void DrawCardTitle(Frame& r, RectF rc, const char* zh, const char* en)
{
    DrawTextInRect(r, rc, Tr(zh, en), 15, r.palette.secondary);
}

constexpr float kSettingsRowH = 42.0f;
constexpr std::array<float, 4> kRefreshOptions{0.5f, 1.0f, 2.0f, 5.0f};
constexpr std::array<float, 4> kProcOptions{1.0f, 2.0f, 5.0f, 10.0f};
constexpr std::array<float, 4> kEndOptions{1.0f, 2.0f, 5.0f, 10.0f};

static constexpr float CardHeight(int rows, float row_height)
{
    return kCardTitleH + static_cast<float>(rows) * row_height + 2.0f * kCardPadY;
}

template <std::size_t N> static std::array<RectF, N> LayoutCards(RectF content, const std::array<float, N>& heights)
{
    std::array<RectF, N> cards;
    const float x = content.x + kPagePadX;
    const float w = std::min(content.w - 2.0f * kPagePadX, kMaxCardW);
    float y = content.y + kPagePadY + kPageTitleH;
    for (std::size_t index = 0; index < N; ++index)
    {
        cards[index] = {x, y, w, heights[index]};
        y += heights[index] + kCardGap;
    }
    return cards;
}

template <std::size_t N> static std::array<RectF, N + 1> CardRows(RectF card, float row_height)
{
    std::array<RectF, N + 1> rows;
    const float x = card.x + kCardPadX;
    const float w = std::max(0.0f, card.w - 2.0f * kCardPadX);
    const float y = card.y + kCardPadY;
    rows[0] = {x, y, w, kCardTitleH};
    for (std::size_t index = 0; index < N; ++index)
    {
        rows[index + 1] = {x, y + kCardTitleH + static_cast<float>(index) * row_height, w, row_height};
    }
    return rows;
}

static std::string FormatSeconds(float v)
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

template <std::size_t N> static int OptionIndex(const std::array<float, N>& options, float value)
{
    int best = 0;
    for (int i = 1; i < (int)N; ++i)
    {
        if (std::fabs(options[i] - value) < std::fabs(options[best] - value)) best = i;
    }
    return best;
}

template <std::size_t N> static std::vector<std::string> OptionLabels(const std::array<float, N>& options)
{
    std::vector<std::string> out;
    out.reserve(N);
    for (float option : options)
    {
        out.push_back(FormatSeconds(option));
    }
    return out;
}

static std::array<RectF, 4> SettingsCards(RectF content)
{
    const float card_h = CardHeight(2, kSettingsRowH);
    return LayoutCards(content, std::array{card_h, card_h, card_h, 32.0f});
}

static RectF GlassControl(RectF row)
{
    return SlotRight(row, 90.0f, row.h, 0.0f);
}

TaskManager::Hit TaskManager::HitSettings(vk_window_lib::Point point) const
{
    if (!layout_.content.Contains(point.x, point.y)) return {};

    const auto boxes = SettingsCards(layout_.content);
    const auto refresh = CardRows<2>(boxes[0], kSettingsRowH);
    const auto termination = CardRows<2>(boxes[1], kSettingsRowH);
    const auto appearance = CardRows<2>(boxes[2], kSettingsRowH);
    const auto option = [&](RectF row, Action action, std::size_t count) -> Hit {
        for (std::size_t index = 0; index < count; ++index)
        {
            const RectF cell = OptionCell(row, count, index);

            if (cell.Contains(point.x, point.y)) return {action, cell, index};
        }
        return {};
    };

    if (const Hit hit = option(refresh[1], Action::SetPerformanceInterval, kRefreshOptions.size()); hit.action != Action::None) return hit;

    if (const Hit hit = option(refresh[2], Action::SetProcessInterval, kProcOptions.size()); hit.action != Action::None) return hit;

    if (const Hit hit = option(termination[1], Action::SetEndWait, kEndOptions.size()); hit.action != Action::None) return hit;

    const RectF glass = GlassControl(appearance[2]);

    if (glass.Contains(point.x, point.y)) return {Action::ToggleGlass, glass};

    if (boxes[3].Contains(point.x, point.y)) return {Action::ResetSettings, boxes[3]};

    return {};
}

void TaskManager::ActivateSettingsControl(Hit hit, double now)
{
    auto& settings = settings_page_;
    switch (hit.action)
    {
    case Action::SetPerformanceInterval:

        settings.perf_interval = kRefreshOptions[hit.index];
        performance_deadline_ = now + settings.perf_interval;
        break;

    case Action::SetProcessInterval:

        settings.proc_interval = kProcOptions[hit.index];
        process_deadline_ = now + ProcessRefreshInterval();
        break;

    case Action::SetEndWait: settings.end_wait = kEndOptions[hit.index]; break;
    case Action::ToggleGlass: SetLiquidGlass(!HasLiquidGlass()); break;
    case Action::ResetSettings:

        settings = SettingsPageState{};
        performance_deadline_ = now + settings.perf_interval;
        process_deadline_ = now + ProcessRefreshInterval();
        SetLiquidGlass(true);
        break;

    default: break;
    }

    Invalidate(layout_.content);
}

void TaskManager::DrawSettings(Frame& r) const
{
    const RectF content = layout_.content;
    const auto& settings = settings_page_;
    DrawPageTitle(r, content, "设置", "Settings");

    const auto boxes = SettingsCards(content);

    if (r.Intersects(boxes[0]))
    {
        DrawCard(r, boxes[0]);
        const auto rows = CardRows<2>(boxes[0], kSettingsRowH);
        DrawCardTitle(r, rows[0], "刷新", "Refresh");
        r.PushScissor(boxes[0]);
        DrawOptionRow(r, rows[1], Tr("性能页刷新间隔", "Performance refresh"), OptionLabels(kRefreshOptions),
                      OptionIndex(kRefreshOptions, settings.perf_interval), pointer_);
        DrawOptionRow(r, rows[2], Tr("进程列表刷新间隔", "Process list refresh"), OptionLabels(kProcOptions),
                      OptionIndex(kProcOptions, settings.proc_interval), pointer_);
        r.PopScissor();
    }

    if (r.Intersects(boxes[1]))
    {
        DrawCard(r, boxes[1]);
        const auto rows = CardRows<2>(boxes[1], kSettingsRowH);
        DrawCardTitle(r, rows[0], "进程结束", "End process");
        r.PushScissor(boxes[1]);
        DrawOptionRow(r, rows[1], Tr("等待退出时间", "Wait before force quit"), OptionLabels(kEndOptions),
                      OptionIndex(kEndOptions, settings.end_wait), pointer_);
        const char* help = Tr("超过等待时间后，应用会提示是否强制结束。", "Owl Monitor offers to force quit after this delay.");
        DrawTextInRect(r, rows[2], help, 12, r.palette.muted);
        r.PopScissor();
    }

    if (r.Intersects(boxes[2]))
    {
        DrawCard(r, boxes[2]);
        const auto rows = CardRows<2>(boxes[2], kSettingsRowH);
        DrawCardTitle(r, rows[0], "外观", "Appearance");
        std::string theme_value = Tr("跟随系统（当前：浅色）", "Follow system (currently light)");
        if (&r.palette == &kDarkTheme) theme_value = Tr("跟随系统（当前：深色）", "Follow system (currently dark)");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("主题", "Theme"), theme_value);

        const RectF& row = rows[2];
        const RectF control = GlassControl(row);
        const RectF toggle = SlotRight(row, 39, 20, 0.0f);
        Color fill = r.palette.track;
        Color knob = r.palette.secondary;
        float x = toggle.x + 10.0f;
        const char* state = Tr("关闭", "Off");
        if (HasLiquidGlass())
        {
            fill = r.palette.accent;
            knob = r.palette.on_accent;
            x = toggle.GetRight() - 10.0f;
            state = Tr("开启", "On");
        }

        DrawTextInRect(r, row, Tr("液态玻璃", "Liquid Glass"), 14, r.palette.text);
        DrawTextInRect(r, {control.x, row.y, 41.0f, row.h}, state, 13, r.palette.secondary, TextAlign::Right);
        Color border = r.palette.border;

        if (IsHovered(control)) border = r.palette.secondary;

        r.DrawRoundedRect(toggle, 10, fill, border, 1);
        r.DrawCircle({x, toggle.GetCenterY()}, 6, knob);
    }

    if (r.Intersects(boxes[3])) DrawSecondaryButton(r, boxes[3], Tr("恢复默认设置", "Reset to defaults"), IsHovered(boxes[3]));
}

#ifndef OWL_VERSION
#define OWL_VERSION "dev"
#endif

constexpr float kAboutRowH = 25.0f;
constexpr float kBtnH = 30.0f;
constexpr const char* kProjectUrl = "https://github.com/OwlWaker/Owl_Monitor";

static std::array<RectF, 3> AboutCards(RectF content)
{
    return LayoutCards(content, std::array{CardHeight(3, kAboutRowH), CardHeight(3, kAboutRowH), CardHeight(5, kAboutRowH)});
}

static RectF ProjectButton(RectF last_card)
{
    const float width = std::min(320.0f, last_card.w - 8.0f);
    return {last_card.GetRight() - width, last_card.GetBottom() + kCardGap, width, kBtnH};
}

TaskManager::Hit TaskManager::HitAbout(vk_window_lib::Point point) const
{
    if (!layout_.content.Contains(point.x, point.y)) return {};

    const RectF button = ProjectButton(AboutCards(layout_.content).back());

    if (button.Contains(point.x, point.y)) return {Action::OpenProject, button};

    return {};
}

void TaskManager::OpenProject()
{
    OpenUrl(kProjectUrl);
}

void TaskManager::DrawAbout(Frame& r) const
{
    const RectF content = layout_.content;
    DrawPageTitle(r, content, "关于", "About");

    const auto boxes = AboutCards(content);

    if (r.Intersects(boxes[0]))
    {
        DrawCard(r, boxes[0]);
        const auto rows = CardRows<3>(boxes[0], kAboutRowH);
        DrawCardTitle(r, rows[0], "应用信息", "Application");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("名称", "Name"), Tr("猫头鹰监看器", "Owl Monitor"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("版本", "Version"), std::string("v") + OWL_VERSION);
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("许可", "License"), "MIT");
    }

    if (r.Intersects(boxes[1]))
    {
        DrawCard(r, boxes[1]);
        const auto rows = CardRows<3>(boxes[1], kAboutRowH);
        DrawCardTitle(r, rows[0], "技术栈", "Tech stack");
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("渲染后端", "Renderer"),
                    Tr("vk_window_lib（Vulkan / MoltenVK）", "vk_window_lib (Vulkan / MoltenVK)"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("窗口与输入", "Windowing"),
                    Tr("vk_window_lib（AppKit + GLFW）", "vk_window_lib (AppKit + GLFW)"));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("语言与 UI", "Language & UI"),
                    Tr("C++20 / Objective-C++，自绘控件层", "C++20 / Objective-C++, self-drawn widget layer"));
    }

    if (r.Intersects(boxes[2]))
    {
        DrawCard(r, boxes[2]);
        const auto rows = CardRows<5>(boxes[2], kAboutRowH);
        DrawCardTitle(r, rows[0], "运行环境", "Environment");
        const CpuInfo& cpu = cpu_;
        const GpuInfo& gpu = gpu_;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[1], Tr("系统", "System"), os_version_);
        std::string cpu_model = Tr("未知", "Unknown");
        if (!cpu.model.empty()) cpu_model = cpu.model;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[2], Tr("芯片", "Chip"), cpu_model);
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[3], Tr("物理 / 逻辑核心", "Physical / logical cores"),
                    std::to_string(cpu.physical) + " / " + std::to_string(cpu.logical));
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[4], Tr("物理内存", "Memory"), FormatBytes(ov_.mem_total));
        std::string gpu_name = Tr("未知", "Unknown");
        if (!gpu.name.empty()) gpu_name = gpu.name;
        DrawInfoRow(r, r.palette.text, r.palette.secondary, rows[5], Tr("图形", "Graphics"), gpu_name);
    }

    const RectF button = ProjectButton(boxes.back());

    if (r.Intersects(button)) DrawLinkButton(r, button, "github.com/OwlWaker/Owl_Monitor", IsHovered(button));
}
