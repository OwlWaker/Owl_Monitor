// ui.hpp - UI 层声明：布局常量、主题、绘制工具、控件、图表与布局。
// UI layer declarations: metrics, theme, drawing helpers, widgets, charts and layout.

#pragma once

#include "core.hpp"
#include "platform.hpp"
#include "renderer.hpp"

#include <string>
#include <vector>


// ============================================================================
// 尺寸常量 / Metrics
// ============================================================================

// 界面尺寸常量：单元格 / 统计块内部绘制用，集中在这里，避免各处散落硬编码偏移。
// Layout metrics used while drawing inside a cell or stat block.

// —— 图元内边距 ——
constexpr float kChartPadX = 2;   // 折线/网格框水平内边距
constexpr float kChartPadY = 2;   // 折线/网格框垂直内边距
constexpr float kMiniPadX = 3;    // 设备列表缩略图曲线水平内边距
constexpr float kMiniPadY = 4;    // 设备列表缩略图曲线垂直内边距
constexpr float kStatLabelH = 20; // 统计块标签行高
constexpr float kStatValueH = 26; // 统计块数值行高
constexpr float kStatGap = 2;     // 统计块标签与数值间距
constexpr float kStatRowGap = 8;  // CPU 统计区两行间距（56 - 行高 48）
constexpr float kMemRowH = 56;    // 内存/GPU 统计区行高

// —— 顶部导航栏 ——
constexpr float kTopNavH = 32.0f;   // 顶部导航栏高度
constexpr float kNavItemW = 118.0f; // 顶部导航项宽度（四个导航项需容纳较长英文标签）

// ============================================================================
// 主题 / Theme
// ============================================================================

// 配色主题：深色 / 浅色两套常量，以及"当前激活"的那一组（由 theme::Update() 按
// 系统外观填充）。绘制代码只用下面 extern 的那组名字，切换主题时无需重新编译。
// Palette: dark/light constant sets plus the active one, refreshed by theme::Update().

// 深色主题（Windows 11 任务管理器深色风格）
constexpr Color kNavBgDark = {0.121f, 0.121f, 0.129f, 1.0f};
constexpr Color kCardBgDark = {0.165f, 0.165f, 0.176f, 1.0f};
constexpr Color kBorderDark = {1.0f, 1.0f, 1.0f, 0.07f};
constexpr Color kShadowDark = {0.0f, 0.0f, 0.0f, 0.30f};
constexpr Color kRowBgDark = {0.145f, 0.145f, 0.153f, 1.0f};
constexpr Color kRowAltBgDark = {0.129f, 0.129f, 0.137f, 1.0f};
constexpr Color kHeadBgDark = {0.110f, 0.110f, 0.117f, 1.0f};
constexpr Color kSelBgDark = {0.212f, 0.212f, 0.224f, 1.0f};
constexpr Color kTextDark = {0.945f, 0.945f, 0.957f, 1.0f};
constexpr Color kSubTextDark = {0.620f, 0.620f, 0.650f, 1.0f};
constexpr Color kDimTextDark = {0.450f, 0.450f, 0.480f, 1.0f};
constexpr Color kAccentDark = {0.255f, 0.608f, 0.980f, 1.0f};
constexpr Color kHoverBgDark = {0.200f, 0.200f, 0.212f, 1.0f};
constexpr Color kTrackDark = {0.220f, 0.220f, 0.235f, 1.0f};
constexpr Color kBlueDark = {0.255f, 0.608f, 0.980f, 1.0f};
constexpr Color kGreenDark = {0.200f, 0.740f, 0.420f, 1.0f};
constexpr Color kSColorDark = {0.620f, 0.470f, 0.940f, 1.0f};
constexpr Color kYellowDark = {0.980f, 0.720f, 0.220f, 1.0f};
constexpr Color kOrangeDark = {0.980f, 0.580f, 0.160f, 1.0f};
constexpr Color kRedDark = {0.910f, 0.360f, 0.360f, 1.0f};
constexpr Color kPurpleDark = {0.620f, 0.470f, 0.940f, 1.0f};
constexpr Color kBoxBgDark = {0.129f, 0.129f, 0.137f, 1.0f};
constexpr Color kDividerDark = {1.0f, 1.0f, 1.0f, 0.06f};
constexpr Color kRefLineDark = {1.0f, 1.0f, 1.0f, 0.10f}; // 图表参考线（深色：白）
// 浅色主题（macOS 原生浅色）
constexpr Color kNavBgLight = {0.957f, 0.957f, 0.961f, 1.0f};
constexpr Color kCardBgLight = {0.980f, 0.980f, 0.984f, 1.0f};
constexpr Color kBorderLight = {0.0f, 0.0f, 0.0f, 0.08f};
constexpr Color kShadowLight = {0.0f, 0.0f, 0.0f, 0.12f};
constexpr Color kRowBgLight = {1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color kRowAltBgLight = {0.961f, 0.961f, 0.965f, 1.0f};
constexpr Color kHeadBgLight = {0.933f, 0.933f, 0.941f, 1.0f};
constexpr Color kSelBgLight = {0.878f, 0.925f, 0.984f, 1.0f};
constexpr Color kTextLight = {0.114f, 0.114f, 0.122f, 1.0f};
constexpr Color kSubTextLight = {0.431f, 0.431f, 0.451f, 1.0f};
constexpr Color kDimTextLight = {0.525f, 0.525f, 0.545f, 1.0f};
constexpr Color kAccentLight = {0.0f, 0.478f, 1.0f, 1.0f};
constexpr Color kHoverBgLight = {0.922f, 0.937f, 0.957f, 1.0f};
constexpr Color kTrackLight = {0.851f, 0.851f, 0.863f, 1.0f};
constexpr Color kBlueLight = {0.0f, 0.478f, 1.0f, 1.0f};
constexpr Color kGreenLight = {0.204f, 0.780f, 0.349f, 1.0f};
constexpr Color kSColorLight = {0.686f, 0.322f, 0.871f, 1.0f};
constexpr Color kYellowLight = {1.0f, 0.624f, 0.039f, 1.0f};
constexpr Color kOrangeLight = {1.0f, 0.520f, 0.100f, 1.0f};
constexpr Color kRedLight = {1.0f, 0.231f, 0.188f, 1.0f};
constexpr Color kPurpleLight = {0.686f, 0.322f, 0.871f, 1.0f};
constexpr Color kBoxBgLight = {0.961f, 0.961f, 0.965f, 1.0f};
constexpr Color kDividerLight = {0.0f, 0.0f, 0.0f, 0.12f};
constexpr Color kRefLineLight = {0.0f, 0.0f, 0.0f, 0.14f}; // 图表参考线（浅色：黑）

// 当前激活配色（由 theme::Update() 按系统外观填充；绘制函数直接使用这些名字）
// Active palette, refreshed by theme::Update() from the system appearance
extern Color kNavBg, kCardBg, kBorder, kShadow, kRowBg, kRowAltBg, kHeadBg, kSelBg, kText, kSubText,
    kDimText, kAccent, kHoverBg, kTrack, kBlue, kGreen, kSColor, kYellow, kOrange, kRed, kPurple, kBoxBg,
    kDivider, kRefLine;

// 按使用率返回颜色（<50% 绿，<85% 黄，否则红）
// Color by usage: green under 50%, yellow under 85%, red above
inline Color UsageColor(double t)
{
    if (t < 0.50)
        return kGreen;
    if (t < 0.85)
        return kYellow;
    return kRed;
}

// 根据系统深浅色模式刷新当前配色（系统外观读取在 environment.mm）
// Refresh the active palette from the system appearance
namespace theme
{
void Update();
}

// ============================================================================
// 绘制工具 / Drawing helpers
// ============================================================================

// 通用绘制 / 格式化工具：图表、面板、控件层共用，都是自由函数。
// Generic drawing / formatting helpers shared by the chart, panel and widget layers.

// 在矩形内绘制文本，支持左/中/右对齐（0/1/2）并垂直居中
// Draw text inside a rect with horizontal alignment (0=left 1=center 2=right)
void DrawTextInRect(Renderer& r, Rect rc, const std::string& s, float size, Color c, int align = 0);
// 进度条：轨道 + 按比例填充
// Progress bar: track plus proportional fill
void DrawBar(Renderer& r, Rect rect, float t, Color fill, Color track);
// 命中测试：点是否落在矩形内
// Hit test: is the point inside the rect
bool Hit(const Rect& r, float mx, float my);
// 字节数格式化：B / KB / MB / GB / TB
// Format bytes into a human readable string
std::string FormatBytes(double bytes);
// 百分比格式化：保留一位小数并加 %
// Format a percentage with one decimal and a percent sign
std::string FormatPercent(double v);

// ============================================================================
// 控件 / Widgets
// ============================================================================

// —— 极简控件层 ——
// 思路取自 Visual_UI 的 controls/：控件在绘制时**同一帧**就判定悬停与点击，上层只处理
// "被点了"这一件事。于是不再需要"绘制时存命中矩形、下一帧 update 再命中"的两遍耦合，
// 也不需要一堆 hover_xxx_ / xxx_hit_ 成员。
// Minimal widget layer: widgets test the pointer while drawing, so there is no
// draw-then-Hit-next-frame coupling and no per-widget hover/Hit state.

// 一帧的交互上下文：鼠标状态 + 控件序号记账
struct UiFrame
{
    float mx = 0, my = 0;
    bool pressed = false; // 本帧是否刚按下
    bool clicked = false; // 本帧是否有控件被点击（绘制后据此再补一帧）
    int next_id = 0;      // 控件序号（每帧从 0 开始递增）
    int hover_id = -1;    // 本帧鼠标所在控件的序号（-1 = 无）
};

// 单个控件与鼠标的交互结果
struct UiHit
{
    bool hover = false; // 鼠标在本控件上
    bool click = false; // 本帧按下且落在本控件上
};

// 判定控件矩形：登记序号、记录悬停序号、给出 hover/click
UiHit UiTest(UiFrame& ui, Rect box);

// 行内右侧槽位：右对齐 + 垂直居中。
// A right-aligned, vertically centered slot inside a row.
Rect SlotRight(Rect row, float w, float h, float inset = 16.0f);

// —— 控件 ——
// 主按钮：实心强调色 + 阴影，悬停变亮；enabled=false 时绘制禁用态且不参与命中。
// 返回是否被点击
bool DrawButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label, bool enabled = true);
// 次要按钮：描边胶囊，悬停高亮描边；返回是否被点击
bool DrawSecondaryButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label);
// 链接按钮：描边 + 强调色文字，悬停填充强调色；返回是否被点击
bool DrawLinkButton(Renderer& r, UiFrame& ui, Rect box, const std::string& label);
// 分段选项：等分的若干胶囊，选中项强调色；返回被点击的选项下标（-1 = 无）
int DrawSegments(Renderer& r, UiFrame& ui, Rect box, const std::vector<std::string>& labels,
                 int selected);
// 设置行：左侧标签 + 右侧分段选项；返回被点击的选项下标（-1 = 无）
int DrawOptionRow(Renderer& r, UiFrame& ui, Color label_color, Rect row, const std::string& label,
                  const std::vector<std::string>& options, int selected);
// 只读信息行：左侧标签 + 右侧右对齐的值
void DrawInfoRow(Renderer& r, Color label_color, Color value_color, Rect row, const std::string& label,
                 const std::string& value);
// —— 自绘单行文本框（搜索框）——
// 焦点、光标位置、光标闪烁由状态对象持有；文本本身由调用者持有。
// 不依赖任何原生控件：键盘事件来自 input::KeyEvents，剪贴板用 GLFW 自带 API。
// Self-drawn single-line text field: focus/caret/blink live in the state struct, the
// text stays with the caller, and no native control is involved.
struct SearchBoxState
{
    bool focused = false; // 是否获得焦点（点击框内取得，点击别处/回车/Esc 失去）
    int caret = 0;        // 光标位置（UTF-8 字节下标，0..text.size()）
    float blink = 0;      // 光标闪烁计时（秒）
    bool caret_on = true; // 光标当前是否可见
    Rect caret_rect{};    // 本帧光标矩形（绘制时写出，供 IME 候选框定位）
};

// 绘制搜索框（文本/占位符/光标 + 水平滚动）；返回本帧是否被点击（点击即取得焦点）
bool DrawSearchBox(Renderer& r, UiFrame& ui, Rect box, const std::string& text,
                   const std::string& placeholder, SearchBoxState& st);

// 把一帧的键盘事件应用到文本与光标（无焦点时忽略）；返回文本/光标/焦点是否变化
bool SearchBoxApplyKeys(const input::KeyEvents& keys, std::string& text, SearchBoxState& st);

// 推进光标闪烁；返回光标可见性是否翻转（翻转即需要重绘）
bool SearchBoxTick(SearchBoxState& st, float dt);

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
constexpr float kRowH = 46;     // 设置行高
constexpr float kInfoRowH = 34; // 信息行高
constexpr float kSegW = 58;     // 分段选项宽度
constexpr float kSegGap = 6;    // 分段选项间距
constexpr float kSegH = 28;     // 分段选项高度
constexpr float kBtnH = 30;     // 按钮高度

// ============================================================================
// 图表 / Charts
// ============================================================================

// 图表绘制模块：核心方框 / 逻辑核网格 / 面积+折线图 / 参考线网格。
// 持有历史数据的引用，只负责图形绘制，不依赖页面/输入。
// Chart drawing module: core box, logical-core grid, area-line charts and the
// reference grid. Holds a ref to the history and only draws, independent of
// pages / input.
struct Charts
{
    History& hist; // 历史曲线（核/CPU/内存/GPU 采样）

    explicit Charts(History& h) : hist(h) {}

    // 单个核心方框：深色背景 + 边框 + 内部占用曲线（面积 + 折线）
    void DrawCoreBox(Renderer& r, Rect box, int core_index, Color c);
    // 统一逻辑核网格：S / P / E 分组，组间加垂直间隔
    void DrawCoreGrid(Renderer& r, Rect area, int total_cores, int s_cores, int p_cores);
    // 面积 + 折线图：实线 + 线下方低透明填充（右对齐滚动）
    void DrawAreaLine(Renderer& r, Rect box, const std::vector<float>& data, Color line);
    // 速率面积图：按数据最大值归一化高度（用于磁盘读/写速率等非百分比数据）
    void DrawRateLine(Renderer& r, Rect box, const std::vector<float>& data, Color line);
    // 在大方框内画横向百分比参考线（25/50/75%）+ 滚动竖线
    void DrawRefLines(Renderer& r, Rect box, int hist_size);
};

// ============================================================================
// 布局 / Chrome layout
// ============================================================================

// 顶部导航项个数（性能 / 进程 / 设置 / 关于），与 TaskManager::Page 的个数一致
// Number of top nav items, matching the number of TaskManager::Page values
constexpr int kNavCount = 4;

// 布局几何层：集中管理所有区域矩形，直接由窗口宽高与固定间距计算。
// 只根据窗口点尺寸计算分区，不依赖绘制 / 输入 / 系统数据。
// Layout geometry: owns every region rect, derived directly from the window size and
// fixed gaps. It depends only on the window point size, not on drawing / input / data.
struct UiLayout
{
    Rect sidebar; // 顶部导航栏（整条）
    Rect content; // 导航栏下方的内容区
    // 顶栏内的元素（自左向右）：红绿灯留白 / 标题 / 结束进程按钮 / 导航项 / 搜索框
    // Top-bar elements: traffic-light gap, title, end-process button, nav items, search field
    Rect top_title;
    Rect top_endbtn;
    Rect top_search;
    // 顶部导航项：0 性能 / 1 进程 / 2 设置 / 3 关于（顺序与 TaskManager::Page 一致）
    // Top nav items: 0 performance, 1 processes, 2 settings, 3 about
    Rect nav[kNavCount];
    Rect dev_list;               // 性能页设备列表区
    Rect dev_detail;             // 性能页设备详情区
    std::vector<Rect> dev_items; // 设备列表项矩形（用于点击/悬停）

    // 第 index 个导航项的矩形（越界时退回首项，便于安全索引）
    // Rect of nav item `index`, clamped to the first item for safety
    const Rect& NavAt(int index) const
    {
        return nav[(index >= 0 && index < kNavCount) ? index : 0];
    }

    // 根据窗口点尺寸计算所有分区
    // Compute all regions from the window point size
    void Compute(float w, float h);
};
