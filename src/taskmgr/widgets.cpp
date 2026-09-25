#include "taskmgr/widgets.hpp"
#include "taskmgr/layout.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "sys/system.hpp"

#include <algorithm>

// 界面语言翻译帮助（由 sys/system.hpp 提供，跟随系统语言）
using ::sys::tr;

// 控件层实现：悬停/点击判定 + 统一观感。所有坐标都是屏幕点空间。
// Widget implementations: pointer testing plus one consistent look.

namespace {
// 颜色向白色靠近（用于悬停高亮）
Color lighten(Color c, float t) {
    return Color{c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}
}

UiHit UiTest(UiFrame& ui, Rect box) {
    const int id = ui.next_id++;
    const bool hovered = hit(box, ui.mx, ui.my);
    if (hovered) ui.hover_id = id;
    const bool clicked = hovered && ui.pressed;
    if (clicked) ui.clicked = true;
    return UiHit{hovered, clicked};
}

Rect SlotRight(Rect row, float w, float h, float inset) {
    return Rect{row.x + row.w - inset - w, row.y + (row.h - h) * 0.5f, w, h};
}

bool DrawButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label) {
    const UiHit h = UiTest(ui, box);
    r.draw_shadow(Rect{box.x, box.y + 1, box.w, box.h}, 8, kShadow, 5);
    r.draw_rounded_rect(box, 8, h.hover ? lighten(kAccent, 0.18f) : kAccent);
    draw_text_in_rect(r, box, label, 13, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
    return h.click;
}

bool DrawSecondaryButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label) {
    const UiHit h = UiTest(ui, box);
    r.draw_rounded_rect(box, 8, h.hover ? kHoverBg : kCardBg);
    r.draw_rounded_outline(box, 8, h.hover ? kAccent : kBorder, 1);
    draw_text_in_rect(r, box, label, 13, kText, 1);
    return h.click;
}

bool DrawLinkButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label) {
    const UiHit h = UiTest(ui, box);
    if (h.hover) {
        r.draw_rounded_rect(box, 8, kAccent);
        draw_text_in_rect(r, box, label, 12, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
    } else {
        r.draw_rounded_rect(box, 8, kCardBg);
        r.draw_rounded_outline(box, 8, kAccent, 1);
        draw_text_in_rect(r, box, label, 12, kAccent, 1);
    }
    return h.click;
}

int DrawSegments(Renderer& r, UiFrame& ui, Rect box, const std::vector<std::string>& labels, int selected) {
    if (labels.empty()) return -1;
    const float n = (float)labels.size();
    const float cell_w = (box.w - (n - 1.0f) * kSegGap) / n;
    int clicked = -1;
    for (size_t i = 0; i < labels.size(); ++i) {
        const Rect cell{box.x + (float)i * (cell_w + kSegGap), box.y, cell_w, box.h};
        const UiHit h = UiTest(ui, cell);
        const bool active = ((int)i == selected);
        if (active) {
            r.draw_rounded_rect(cell, 6, kAccent);
        } else {
            r.draw_rounded_rect(cell, 6, h.hover ? kHoverBg : kTrack);
            r.draw_rounded_outline(cell, 6, kBorder, 1);
        }
        draw_text_in_rect(r, cell, labels[i], 13,
                          active ? Color{1.0f, 1.0f, 1.0f, 1.0f} : kText, 1);
        if (h.click) clicked = (int)i;
    }
    return clicked;
}

int DrawOptionRow(Renderer& r, UiFrame& ui, Color label_color, Rect row,
                  const std::string& label, const std::vector<std::string>& options, int selected) {
    draw_text_in_rect(r, row, label, 14, label_color, 0);
    const float group_w = (float)options.size() * kSegW + (float)(options.size() - 1) * kSegGap;
    return DrawSegments(r, ui, SlotRight(row, group_w, kSegH), options, selected);
}

void DrawInfoRow(Renderer& r, Color label_color, Color value_color, Rect row,
                 const std::string& label, const std::string& value) {
    draw_text_in_rect(r, row, label, 14, label_color, 0);
    draw_text_in_rect(r, Rect{row.x + row.w - 300, row.y, 300, row.h}, value, 13, value_color, 2);
}

void DrawCard(Renderer& r, Rect box) {
    r.draw_rounded_rect(box, 10, kCardBg);
    r.draw_rounded_outline(box, 10, kBorder, 1);
}

std::vector<Rect> CardRows(const Rect& card, int rows, float row_h) {
    fl::Flex f;
    f.dir = fl::Dir::Column;
    f.pad = {kCardPadX, kCardPadY, kCardPadX, kCardPadY};
    f.items.push_back(fl::Item{.size = kCardTitleH});
    for (int i = 0; i < rows; ++i) f.items.push_back(fl::Item{.size = row_h});
    return f.layout(card);
}

std::vector<Rect> LayoutCards(const Rect& content, const std::vector<float>& heights, float card_w) {
    fl::Flex col;
    col.dir = fl::Dir::Column;
    col.pad = {kPagePadX, kPagePadY + kPageTitleH, kPagePadX, kPagePadY};
    col.gap = kCardGap;
    col.align = fl::Align::Start;
    for (float h : heights) col.items.push_back(fl::Item{.size = h, .cross = card_w});
    return col.layout(content);
}

void DrawPageTitle(Renderer& r, const Rect& content, const char* zh, const char* en) {
    draw_text_in_rect(r, Rect{content.x + kPagePadX, content.y + kPagePadY,
                              content.w - kPagePadX * 2, kPageTitleH}, tr(zh, en), 36, kText, 0);
}

float CardHeight(int rows, float row_h) {
    return kCardTitleH + (float)rows * row_h + kCardPadY * 2;
}
