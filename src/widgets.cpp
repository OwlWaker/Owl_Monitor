// widgets.cpp - 控件（仿 visual_ui 的一职责一文件）

#include "system.hpp"
#include "ui.hpp"

#include <algorithm>

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）
using ::sys::Tr;

// 控件层实现：悬停/点击判定 + 统一观感。所有坐标都是屏幕点空间。
// Widget implementations: pointer testing plus one consistent look.

namespace
{
// 颜色向白色靠近（用于悬停高亮）
Color Lighten(Color c, float t)
{
    return Color{c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}

// UTF-8：返回 i（字节下标，已在字符边界上）左边/右边一个字符的下标
// UTF-8 helpers: step to the previous/next character boundary
int Utf8Prev(const std::string& s, int i)
{
    if (i <= 0)
        return 0;
    int j = i - 1;
    while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80)
        --j;
    return j;
}

int Utf8Next(const std::string& s, int i)
{
    const int n = (int)s.size();
    if (i >= n)
        return n;
    int j = i + 1;
    while (j < n && ((unsigned char)s[j] & 0xC0) == 0x80)
        ++j;
    return j;
}

// 搜索框的内边距与字号
constexpr float kSearchPadX = 10.0f;
constexpr float kSearchFontSize = 13.0f;
} // namespace

UiHit UiTest(UiFrame& ui, Rect box)
{
    const int id = ui.next_id++;
    const bool hovered = Hit(box, ui.mx, ui.my);
    if (hovered)
        ui.hover_id = id;
    const bool clicked = hovered && ui.pressed;
    if (clicked)
        ui.clicked = true;
    return UiHit{hovered, clicked};
}

Rect SlotRight(Rect row, float w, float h, float inset)
{
    return Rect{row.x + row.w - inset - w, row.y + (row.h - h) * 0.5f, w, h};
}

bool DrawButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label, bool enabled)
{
    // 禁用态：不登记序号、不参与命中，配色压暗（悬停/点击都不会发生）
    if (!enabled)
    {
        r.DrawRoundedRect(box, 8, kTrack);
        DrawTextInRect(r, box, label, 13, kDimText, 1);
        return false;
    }
    const UiHit h = UiTest(ui, box);
    r.DrawShadow(Rect{box.x, box.y + 1, box.w, box.h}, 8, kShadow, 5);
    r.DrawRoundedRect(box, 8, h.hover ? Lighten(kAccent, 0.18f) : kAccent);
    DrawTextInRect(r, box, label, 13, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
    return h.click;
}

bool DrawSecondaryButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label)
{
    const UiHit h = UiTest(ui, box);
    r.DrawRoundedRect(box, 8, h.hover ? kHoverBg : kCardBg);
    r.DrawRoundedOutline(box, 8, h.hover ? kAccent : kBorder, 1);
    DrawTextInRect(r, box, label, 13, kText, 1);
    return h.click;
}

bool DrawLinkButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label)
{
    const UiHit h = UiTest(ui, box);
    if (h.hover)
    {
        r.DrawRoundedRect(box, 8, kAccent);
        DrawTextInRect(r, box, label, 12, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
    }
    else
    {
        r.DrawRoundedRect(box, 8, kCardBg);
        r.DrawRoundedOutline(box, 8, kAccent, 1);
        DrawTextInRect(r, box, label, 12, kAccent, 1);
    }
    return h.click;
}

int DrawSegments(Renderer& r, UiFrame& ui, Rect box, const std::vector<std::string>& labels,
                 int selected)
{
    if (labels.empty())
        return -1;
    const float n = (float)labels.size();
    const float cell_w = (box.w - (n - 1.0f) * kSegGap) / n;
    int clicked = -1;
    for (size_t i = 0; i < labels.size(); ++i)
    {
        const Rect cell{box.x + (float)i * (cell_w + kSegGap), box.y, cell_w, box.h};
        const UiHit h = UiTest(ui, cell);
        const bool active = ((int)i == selected);
        if (active)
        {
            r.DrawRoundedRect(cell, 6, kAccent);
        }
        else
        {
            r.DrawRoundedRect(cell, 6, h.hover ? kHoverBg : kTrack);
            r.DrawRoundedOutline(cell, 6, kBorder, 1);
        }
        DrawTextInRect(r, cell, labels[i], 13, active ? Color{1.0f, 1.0f, 1.0f, 1.0f} : kText, 1);
        if (h.click)
            clicked = (int)i;
    }
    return clicked;
}

int DrawOptionRow(Renderer& r, UiFrame& ui, Color label_color, Rect row, const std::string& label,
                  const std::vector<std::string>& options, int selected)
{
    DrawTextInRect(r, row, label, 14, label_color, 0);
    const float group_w = (float)options.size() * kSegW + (float)(options.size() - 1) * kSegGap;
    return DrawSegments(r, ui, SlotRight(row, group_w, kSegH), options, selected);
}

void DrawInfoRow(Renderer& r, Color label_color, Color value_color, Rect row, const std::string& label,
                 const std::string& value)
{
    DrawTextInRect(r, row, label, 14, label_color, 0);
    DrawTextInRect(r, Rect{row.x + row.w - 300, row.y, 300, row.h}, value, 13, value_color, 2);
}

// —— 自绘搜索框 ——
// Self-drawn search box

bool SearchBoxTick(SearchBoxState& st, float dt)
{
    if (!st.focused)
    {
        st.blink = 0;
        st.caret_on = true; // 失焦时把光标状态复位，下次聚焦立即可见
        return false;
    }
    constexpr float kPeriod = 0.53f; // 系统光标的典型闪烁周期
    st.blink += dt;
    if (st.blink < kPeriod)
        return false;
    st.blink = 0;
    st.caret_on = !st.caret_on;
    return true;
}

bool SearchBoxApplyKeys(const input::KeyEvents& keys, std::string& text, SearchBoxState& st)
{
    if (!st.focused || !keys.Any())
        return false;
    bool changed = false;
    // 一有按键就让光标常亮，避免"正打着字光标却在暗的那一半周期"
    st.blink = 0;
    st.caret_on = true;
    // 文本可能被外部改短，光标位置防御性夹取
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
        if (st.caret >= (int)text.size())
            break;
        text.erase(st.caret, (size_t)(Utf8Next(text, st.caret) - st.caret));
        changed = true;
    }
    for (int i = 0; i < keys.backspace; ++i)
    {
        if (st.caret <= 0)
            break;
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
    // Esc：清空并失焦；回车：只失焦
    if (keys.escape)
    {
        if (!text.empty())
        {
            text.clear();
            changed = true;
        }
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

bool DrawSearchBox(Renderer& r, UiFrame& ui, Rect box, const std::string& text,
                   const std::string& placeholder, SearchBoxState& st)
{
    const UiHit h = UiTest(ui, box);
    if (h.click)
    {
        // 点击即取得焦点并把光标放到末尾（不做按点定位与选区，保持实现简单）
        st.focused = true;
        st.caret = (int)text.size();
        st.blink = 0;
        st.caret_on = true;
    }

    // 外观：圆角底 + 描边；聚焦时白底 + 强调色描边，与其它控件同一套观感
    r.DrawRoundedRect(box, 8, st.focused ? kCardBg : kRowBg);
    r.DrawRoundedOutline(box, 8, st.focused ? kAccent : kBorder, 1);

    // 文本（超宽时水平滚动，光标始终留在可视区内）
    const float avail = std::max(8.0f, box.w - kSearchPadX * 2);
    const float full_w = text.empty() ? 0.0f : r.GetTextWidth(text.c_str(), kSearchFontSize);
    const float pre_w =
        text.empty() ? 0.0f : r.GetTextWidth(text.substr(0, (size_t)st.caret).c_str(), kSearchFontSize);
    float scroll = 0.0f;
    if (full_w > avail)
        scroll = std::min(full_w - avail + 4.0f, std::max(0.0f, pre_w - avail + 4.0f));
    const float base_x = box.x + kSearchPadX - scroll;

    r.SetScissor(Rect{box.x + 1, box.y + 1, std::max(0.0f, box.w - 2), std::max(0.0f, box.h - 2)});
    if (text.empty())
    {
        DrawTextInRect(r, Rect{base_x, box.y, avail, box.h}, placeholder, kSearchFontSize, kDimText, 0);
    }
    else
    {
        // 直接按 x 落笔（垂直居中），以便随滚动平移
        float ascent = 0, descent = 0;
        r.GetTextMetrics(kSearchFontSize, ascent, descent);
        r.DrawText(base_x, box.y + box.h * 0.5f - (ascent + descent) * 0.5f, text.c_str(), kText,
                   kSearchFontSize);
    }
    // 光标：1.5px 竖条（矩形绘制，无需额外图元类型）
    if (st.focused)
    {
        const float cx = base_x + pre_w;
        st.caret_rect = Rect{cx, box.y + 5, 1.5f, std::max(4.0f, box.h - 10)};
        if (st.caret_on)
            r.DrawRoundedRect(st.caret_rect, 0.75f, kText);
    }
    else
    {
        st.caret_rect = Rect{box.x + kSearchPadX, box.y + 5, 1.5f, std::max(4.0f, box.h - 10)};
    }
    r.ClearScissor();
    return h.click;
}

void DrawCard(Renderer& r, Rect box)
{
    r.DrawRoundedRect(box, 10, kCardBg);
    r.DrawRoundedOutline(box, 10, kBorder, 1);
}

std::vector<Rect> CardRows(const Rect& card, int rows, float row_h)
{
    // 列式堆叠：标题行在上，随后是 rows 个等高数据行；左右留 kCardPadX
    // Column stack: title row first, then the data rows, padded on both sides
    std::vector<Rect> out;
    out.reserve((std::size_t)rows + 1);
    const float x = card.x + kCardPadX;
    const float width = std::max(0.0f, card.w - kCardPadX * 2.0f);
    float y = card.y + kCardPadY;
    out.push_back(Rect{x, y, width, kCardTitleH});
    y += kCardTitleH;
    for (int i = 0; i < rows; ++i)
    {
        out.push_back(Rect{x, y, width, row_h});
        y += row_h;
    }
    return out;
}

std::vector<Rect> LayoutCards(const Rect& content, const std::vector<float>& heights, float card_w)
{
    // 卡片从页面标题下开始，逐张向下堆叠，间距 kCardGap
    // Cards start below the page title and stack downward with kCardGap between them
    std::vector<Rect> out;
    out.reserve(heights.size());
    const float x = content.x + kPagePadX;
    float y = content.y + kPagePadY + kPageTitleH;
    for (float height : heights)
    {
        out.push_back(Rect{x, y, card_w, height});
        y += height + kCardGap;
    }
    return out;
}

void DrawPageTitle(Renderer& r, const Rect& content, const char* zh, const char* en)
{
    DrawTextInRect(
        r, Rect{content.x + kPagePadX, content.y + kPagePadY, content.w - kPagePadX * 2, kPageTitleH},
        Tr(zh, en), 36, kText, 0);
}

float CardHeight(int rows, float row_h)
{
    return kCardTitleH + (float)rows * row_h + kCardPadY * 2;
}
