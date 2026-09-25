#pragma once

#include "render/renderer.hpp"
#include "types/color.hpp"
#include "types/rect.hpp"
#include <string>
#include <vector>

// —— 极简控件层 ——
// 思路取自 Visual_UI 的 controls/：控件在绘制时**同一帧**就判定悬停与点击，上层只处理
// "被点了"这一件事。于是不再需要"绘制时存命中矩形、下一帧 update 再命中"的两遍耦合，
// 也不需要一堆 hover_xxx_ / xxx_hit_ 成员。
// Minimal widget layer: widgets test the pointer while drawing, so there is no
// draw-then-hit-next-frame coupling and no per-widget hover/hit state.

// 一帧的交互上下文：鼠标状态 + 控件序号记账
struct UiFrame {
    float mx = 0, my = 0;
    bool pressed = false;   // 本帧是否刚按下
    bool clicked = false;   // 本帧是否有控件被点击（绘制后据此再补一帧）
    int next_id = 0;        // 控件序号（每帧从 0 开始递增）
    int hover_id = -1;      // 本帧鼠标所在控件的序号（-1 = 无）
};

// 单个控件与鼠标的交互结果
struct UiHit {
    bool hover = false;     // 鼠标在本控件上
    bool click = false;     // 本帧按下且落在本控件上
};

// 判定控件矩形：登记序号、记录悬停序号、给出 hover/click
UiHit UiTest(UiFrame& ui, Rect box);

// 行内右侧槽位：右对齐 + 垂直居中（等价 Visual_UI 的 SlotRight）。
// 用它就不必再手写 fl::Item 的交叉轴尺寸，从根上避开"零高度控件"那类坑。
Rect SlotRight(Rect row, float w, float h, float inset = 16.0f);

// —— 控件 ——
// 主按钮：实心强调色 + 阴影，悬停变亮；返回是否被点击
bool DrawButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label);
// 次要按钮：描边胶囊，悬停高亮描边；返回是否被点击
bool DrawSecondaryButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label);
// 链接按钮：描边 + 强调色文字，悬停填充强调色；返回是否被点击
bool DrawLinkButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label);
// 分段选项：等分的若干胶囊，选中项强调色；返回被点击的选项下标（-1 = 无）
int DrawSegments(Renderer& r, UiFrame& ui, Rect box, const std::vector<std::string>& labels, int selected);
// 设置行：左侧标签 + 右侧分段选项；返回被点击的选项下标（-1 = 无）
int DrawOptionRow(Renderer& r, UiFrame& ui, Color label_color, Rect row,
                  const std::string& label, const std::vector<std::string>& options, int selected);
// 只读信息行：左侧标签 + 右侧右对齐的值
void DrawInfoRow(Renderer& r, Color label_color, Color value_color, Rect row,
                 const std::string& label, const std::string& value);
// 卡片外框：圆角背景 + 1px 描边
void DrawCard(Renderer& r, Rect box);
// 卡片内行矩形：第 0 行是卡片标题，其后 rows 个等高的数据行
std::vector<Rect> CardRows(const Rect& card, int rows, float row_h);
// 卡片列：顶部与页面标题对齐、宽度上限 card_w，返回每张卡片的矩形
std::vector<Rect> LayoutCards(const Rect& content, const std::vector<float>& heights, float card_w);
// 卡片高度：标题行 + rows 个数据行 + 上下内边距（给 LayoutCards 的高度表用）
float CardHeight(int rows, float row_h);
// 页面大标题（字号与性能页的详情标题一致）
void DrawPageTitle(Renderer& r, const Rect& content, const char* zh, const char* en);

// —— 卡片/页面尺寸常量（设置页与关于页共用）——
constexpr float kPagePadX = 24;
constexpr float kPagePadY = 16;
constexpr float kPageTitleH = 46;
constexpr float kMaxCardW = 760;
constexpr float kCardPadX = 16;
constexpr float kCardPadY = 12;
constexpr float kCardTitleH = 30;
constexpr float kCardGap = 14;
constexpr float kRowH = 46;        // 设置行高
constexpr float kInfoRowH = 34;    // 信息行高
constexpr float kSegW = 58;        // 分段选项宽度
constexpr float kSegGap = 6;       // 分段选项间距
constexpr float kSegH = 28;        // 分段选项高度
constexpr float kBtnH = 30;        // 按钮高度
