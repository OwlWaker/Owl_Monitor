#include "taskmgr/panels.hpp"
#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "platform/platform.hpp"
#include "sys/system.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// 界面语言翻译帮助（由 sys/system.hpp 提供，跟随系统语言）
using ::sys::tr;

// 设置页 / 关于页面板：卡片化布局，全部由弹性容器（fl::Flex）推导，不写死坐标偏移。
// Settings / About panels: card-based pages laid out by flex containers.

namespace {

// 应用版本：CMake 在配置期用 git describe 注入（见 CMakeLists.txt）
// App version, injected by CMake from git describe at configure time
#ifndef OWL_VERSION
#define OWL_VERSION "dev"
#endif

// 项目主页：关于页的链接按钮用系统浏览器打开它
// Project home page, opened by the about page's link button
constexpr const char* kProjectUrl = "https://github.com/OwlWaker/Owl_Monitor";

// —— 尺寸常量 ——
// Layout constants for both pages
constexpr float kPagePadX = 24;      // 内容区左右留白
constexpr float kPagePadY = 16;      // 内容区上下留白
constexpr float kPageTitleH = 46;    // 页面大标题高度
constexpr float kMaxCardW = 760;     // 卡片最大宽度（更宽的窗口下卡片不拉伸）
constexpr float kCardPadX = 16;      // 卡片左右内边距
constexpr float kCardPadY = 12;      // 卡片上下内边距
constexpr float kCardTitleH = 30;    // 卡片标题行高
constexpr float kRowH = 46;          // 设置行高
constexpr float kInfoRowH = 34;      // 关于页信息行高
constexpr float kSegW = 58;          // 分段选项宽度
constexpr float kSegGap = 6;         // 分段选项间距
constexpr float kCardGap = 14;       // 卡片之间的垂直间距

// —— 设置项定义：row 下标与 TaskManager::apply_setting 一一对应 ——
// Setting rows; the index matches the row id handed to TaskManager::apply_setting
constexpr float kRefreshOptions[] = {0.5f, 1.0f, 2.0f, 5.0f};   // 0：性能页/历史刷新间隔（秒）
constexpr float kProcOptions[]    = {1.0f, 2.0f, 5.0f, 10.0f};  // 1：进程列表刷新间隔（秒）
constexpr float kEndOptions[]     = {1.0f, 2.0f, 5.0f, 10.0f};  // 2：结束进程等待退出时间（秒）
constexpr int kRefreshCount = 4, kProcCount = 4, kEndCount = 4;

// 秒数格式化：小于 1 秒保留一位小数
// Format seconds, keeping one decimal below 1 s
std::string fmt_seconds(float v) {
    char buf[16];
    if (v < 1.0f) std::snprintf(buf, sizeof buf, "%.1f", (double)v);
    else std::snprintf(buf, sizeof buf, "%.0f", (double)v);
    return std::string(buf) + tr("秒", "s");
}

// 当前值在选项表里最接近的下标
// Index of the option closest to the current value
int option_index(const float* options, int count, float value) {
    int best = 0;
    for (int i = 1; i < count; ++i)
        if (std::fabs(options[i] - value) < std::fabs(options[best] - value)) best = i;
    return best;
}

// 卡片高度：标题行 + rows 个数据行 + 上下内边距
// Card height: title row + data rows + vertical padding
float card_height(int rows, float row_h) {
    return kCardTitleH + (float)rows * row_h + kCardPadY * 2;
}

// 一张卡片：圆角背景 + 1px 描边
// One card: rounded background plus a hairline border
void draw_card(Renderer& r, Rect box) {
    r.draw_rounded_rect(box, 10, kCardBg);
    r.draw_rounded_outline(box, 10, kBorder, 1);
}

// 卡片内部的行矩形：第 0 行是卡片标题，其后是数据行
// Row rects inside a card; row 0 is the card title
std::vector<Rect> card_rows(const Rect& card, int rows, float row_h) {
    fl::Flex f;
    f.dir = fl::Dir::Column;
    f.pad = {kCardPadX, kCardPadY, kCardPadX, kCardPadY};
    f.items.push_back(fl::Item{.size = kCardTitleH});
    for (int i = 0; i < rows; ++i) f.items.push_back(fl::Item{.size = row_h});
    return f.layout(card);
}

// 只读信息行：左侧标签，右侧右对齐的数值
// Read-only info row: label on the left, right-aligned value on the right
void draw_info_row(Renderer& r, Rect row, const std::string& label, const std::string& value) {
    fl::Flex f;
    f.dir = fl::Dir::Row;
    f.align = fl::Align::Center;
    f.items = {fl::Item{.flex = 1}, fl::Item{.size = 300}};
    const auto rc = f.layout(row);
    draw_text_in_rect(r, rc[0], label, 14, kText, 0);
    draw_text_in_rect(r, rc[1], value, 13, kSubText, 2);
}

// 页面大标题（与性能页的标题字号一致）+ 返回本次可用的卡片宽度
// Page title, matching the performance page's title size
void draw_page_title(Renderer& r, const Rect& content, const char* zh, const char* en) {
    draw_text_in_rect(r, Rect{content.x + kPagePadX, content.y + kPagePadY,
                              content.w - kPagePadX * 2, kPageTitleH}, tr(zh, en), 36, kText, 0);
}

// 卡片列：顶部与标题对齐，宽度上限 kMaxCardW
// The card column: starts below the title, capped at kMaxCardW
std::vector<Rect> layout_cards(const Rect& content, const std::vector<float>& heights, float card_w) {
    fl::Flex col;
    col.dir = fl::Dir::Column;
    col.pad = {kPagePadX, kPagePadY + kPageTitleH, kPagePadX, kPagePadY};
    col.gap = kCardGap;
    col.align = fl::Align::Start;
    for (float h : heights) col.items.push_back(fl::Item{.size = h, .cross = card_w});
    return col.layout(content);
}

} // namespace

// ——————————————————————————— 设置页 ———————————————————————————
// Settings page

void SettingsPanel::draw(Renderer& r) {
    TaskManager& tm = owner_;
    tm.setting_hits_.clear();
    const Rect content = tm.layout_.content;
    draw_page_title(r, content, "设置", "Settings");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    // 三张卡片（刷新 / 进程结束 / 外观）+ 底部“恢复默认设置”按钮
    const auto boxes = layout_cards(content,
        {card_height(2, kRowH), card_height(2, kRowH), card_height(1, kRowH), 32}, card_w);

    // 卡片标题
    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        draw_text_in_rect(r, rc, tr(zh, en), 15, kSubText, 0);
    };

    // 设置行：左侧标签 + 右侧分段选项；每个选项的矩形登记为命中区（供 update 消费）
    auto option_row = [&](Rect row, int row_id, const char* zh, const char* en,
                          const float* options, int count, float value) {
        fl::Flex rf;
        rf.dir = fl::Dir::Row;
        rf.align = fl::Align::Center;
        rf.items = {fl::Item{.flex = 1}, fl::Item{.size = (float)count * kSegW + (float)(count - 1) * kSegGap}};
        const auto rc = rf.layout(row);
        draw_text_in_rect(r, rc[0], tr(zh, en), 14, kText, 0);

        fl::Flex sf;
        sf.dir = fl::Dir::Row;
        sf.gap = kSegGap;
        for (int i = 0; i < count; ++i) sf.items.push_back(fl::Item{.size = kSegW});
        const auto segs = sf.layout(rc[1]);
        const int sel = option_index(options, count, value);
        for (int i = 0; i < count; ++i) {
            const bool active = (i == sel);
            const int hit_index = (int)tm.setting_hits_.size();
            const bool hover = (hit_index == tm.hover_setting_);
            if (active) {
                r.draw_rounded_rect(segs[i], 6, kAccent);
            } else {
                r.draw_rounded_rect(segs[i], 6, hover ? kHoverBg : kTrack);
                r.draw_rounded_outline(segs[i], 6, kBorder, 1);
            }
            draw_text_in_rect(r, segs[i], fmt_seconds(options[i]), 13,
                              active ? Color{1.0f, 1.0f, 1.0f, 1.0f} : kText, 1);
            tm.setting_hits_.push_back({segs[i], row_id, i});
        }
    };

    // ===== 卡片 1：刷新间隔 =====
    draw_card(r, boxes[0]);
    {
        const auto rows = card_rows(boxes[0], 2, kRowH);
        card_title(rows[0], "刷新", "Refresh");
        r.set_scissor(boxes[0]);
        option_row(rows[1], 0, "性能页刷新间隔", "Performance refresh", kRefreshOptions, kRefreshCount, tm.perf_interval_);
        option_row(rows[2], 1, "进程列表刷新间隔", "Process list refresh", kProcOptions, kProcCount, tm.proc_interval_);
        r.clear_scissor();
    }

    // ===== 卡片 2：结束进程行为 =====
    draw_card(r, boxes[1]);
    {
        const auto rows = card_rows(boxes[1], 2, kRowH);
        card_title(rows[0], "进程结束", "End process");
        r.set_scissor(boxes[1]);
        option_row(rows[1], 2, "等待退出时间", "Wait before force quit", kEndOptions, kEndCount, tm.end_wait_);
        draw_text_in_rect(r, rows[2], tr("结束后先请求正常退出；超过该时间仍未退出则提示强制结束。",
                                         "A normal quit is requested first; if the process is still running after this wait, force-quitting is offered."),
                          12, kDimText, 0);
        r.clear_scissor();
    }

    // ===== 卡片 3：外观（主题跟随系统，运行中实时切换）=====
    draw_card(r, boxes[2]);
    {
        const auto rows = card_rows(boxes[2], 1, kRowH);
        card_title(rows[0], "外观", "Appearance");
        draw_info_row(r, rows[1], tr("主题", "Theme"),
                      theme::system_dark_mode() ? tr("跟随系统（当前：深色）", "Follow system (currently dark)")
                                                : tr("跟随系统（当前：浅色）", "Follow system (currently light)"));
    }

    // ===== 恢复默认设置 =====
    {
        const Rect btn = boxes[3];
        r.draw_rounded_rect(btn, 8, tm.hover_reset_ ? kHoverBg : kTrack);
        r.draw_rounded_outline(btn, 8, kBorder, 1);
        draw_text_in_rect(r, btn, tr("恢复默认设置", "Reset to defaults"), 13, kText, 1);
        tm.reset_rect_ = btn;
    }
}

// ——————————————————————————— 关于页 ———————————————————————————
// About page

void AboutPanel::draw(Renderer& r) {
    TaskManager& tm = owner_;
    const Rect content = tm.layout_.content;
    draw_page_title(r, content, "关于", "About");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    // 三张卡片：应用信息 / 技术栈 / 运行环境
    const auto boxes = layout_cards(content,
        {card_height(4, kInfoRowH), card_height(3, kInfoRowH), card_height(5, kInfoRowH)}, card_w);

    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        draw_text_in_rect(r, rc, tr(zh, en), 15, kSubText, 0);
    };

    // ===== 卡片 1：应用信息 =====
    draw_card(r, boxes[0]);
    {
        const auto rows = card_rows(boxes[0], 4, kInfoRowH);
        card_title(rows[0], "应用信息", "Application");
        draw_info_row(r, rows[1], tr("名称", "Name"), tr("猫头鹰监看器", "Owl Monitor"));
        draw_info_row(r, rows[2], tr("版本", "Version"), std::string("v") + OWL_VERSION);
        draw_info_row(r, rows[3], tr("许可", "License"), "MIT");
    }

    // ===== 卡片 2：技术栈 =====
    draw_card(r, boxes[1]);
    {
        const auto rows = card_rows(boxes[1], 3, kInfoRowH);
        card_title(rows[0], "技术栈", "Tech stack");
        draw_info_row(r, rows[1], tr("渲染后端", "Renderer"), tr("Metal（MSL 运行时编译）", "Metal (MSL compiled at runtime)"));
        draw_info_row(r, rows[2], tr("窗口与输入", "Windowing"), tr("GLFW 3.4（NO_API + CAMetalLayer）", "GLFW 3.4 (NO_API + CAMetalLayer)"));
        draw_info_row(r, rows[3], tr("语言与 UI", "Language & UI"), tr("C++20 / Objective-C++，自研即时模式绘制",
                                                                        "C++20 / Objective-C++, custom immediate-mode UI"));
    }

    // ===== 卡片 3：运行环境（一次性读取的硬件信息 + 实时内存）=====
    draw_card(r, boxes[2]);
    {
        const auto rows = card_rows(boxes[2], 5, kInfoRowH);
        card_title(rows[0], "运行环境", "Environment");
        const sys::CpuInfo& cpu = tm.cpu_;
        const sys::GpuInfo& gpu = tm.gpu_;
        draw_info_row(r, rows[1], tr("系统", "System"), sys::os_version());
        draw_info_row(r, rows[2], tr("芯片", "Chip"), cpu.model.empty() ? tr("未知", "Unknown") : cpu.model);
        draw_info_row(r, rows[3], tr("物理 / 逻辑核心", "Physical / logical cores"),
                      std::to_string(cpu.physical) + " / " + std::to_string(cpu.logical));
        draw_info_row(r, rows[4], tr("物理内存", "Memory"), fmt_bytes(tm.ov_.mem_total));
        draw_info_row(r, rows[5], tr("图形", "Graphics"), gpu.name.empty() ? tr("未知", "Unknown") : gpu.name);
    }

    // ===== 项目主页链接按钮（点击用系统浏览器打开）=====
    {
        // 链接按钮放在最后一张卡片下方，右对齐显示仓库地址
        fl::Flex f;
        f.dir = fl::Dir::Row;
        f.items = {fl::Item{.flex = 1},
                   fl::Item{.size = std::min(320.0f, card_w - 8.0f)}};
        const float y = boxes[2].y + boxes[2].h + kCardGap;
        const auto rc = f.layout(Rect{content.x + kPagePadX, y, card_w, 30});
        const Rect btn = rc[1];
        r.draw_rounded_rect(btn, 8, tm.hover_about_link_ ? kHoverBg : kTrack);
        r.draw_rounded_outline(btn, 8, kBorder, 1);
        draw_text_in_rect(r, btn, "github.com/OwlWaker/Owl_Monitor", 12, kText, 1);
        tm.about_link_rect_ = btn;
    }
}

// ————————————————————— 设置项的应用逻辑 —————————————————————
// Applying settings

// 应用某个选项：row/option 来自设置页选项的命中矩形（见 SettingsPanel::draw）
void TaskManager::apply_setting(int row, int option) {
    switch (row) {
        case 0: if (option >= 0 && option < kRefreshCount) perf_interval_ = kRefreshOptions[option]; break;
        case 1: if (option >= 0 && option < kProcCount)    proc_interval_  = kProcOptions[option];    break;
        case 2: if (option >= 0 && option < kEndCount)     end_wait_       = kEndOptions[option];     break;
        default: break;
    }
    // 计时器归零：新间隔从点击时刻重新计，避免修改后仍等旧间隔
    // Restart the timers so the new interval takes effect right away
    refresh_timer_ = 0.0f;
    proc_timer_ = 0.0f;
}

// 恢复默认设置（性能 1 秒 / 进程 2 秒 / 等待 2 秒）
void TaskManager::reset_settings() {
    perf_interval_ = 1.0f;
    proc_interval_ = 2.0f;
    end_wait_ = 2.0f;
    refresh_timer_ = 0.0f;
    proc_timer_ = 0.0f;
}

// 用系统默认浏览器打开项目主页
void TaskManager::open_about_link() { platform_open_url(kProjectUrl); }
