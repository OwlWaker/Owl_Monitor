// settings_page.cpp - 设置页（仿 visual_ui 的一职责一文件）

#include "owl_monitor_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using ::sys::Tr;

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）

// 设置页面板：卡片化布局，全部由 widgets 的卡片与行控件绘制，
// 悬停与点击在同帧判定（见 ui.hpp 的控件一节），交互结果直接落到 TaskManager 的状态上。
// Settings panel, built from the widget layer; interaction happens in-frame.

namespace
{

// —— 设置项：可选项表（下标即选项顺序）——
// Setting option tables
constexpr float kRefreshOptions[] = {0.5f, 1.0f, 2.0f, 5.0f}; // 性能页/历史刷新间隔（秒）
constexpr float kProcOptions[] = {1.0f, 2.0f, 5.0f, 10.0f};   // 进程列表刷新间隔（秒）
constexpr float kEndOptions[] = {1.0f, 2.0f, 5.0f, 10.0f};    // 结束进程等待退出时间（秒）
constexpr int kOptionCount = 4;

// 秒数格式化：小于 1 秒保留一位小数
// Format seconds, keeping one decimal below 1 s
std::string FormatSeconds(float v)
{
    char buf[16];
    if (v < 1.0f)
        std::snprintf(buf, sizeof buf, "%.1f", (double)v);
    else
        std::snprintf(buf, sizeof buf, "%.0f", (double)v);
    return std::string(buf) + Tr("秒", " s");
}

// 当前值在选项表里最接近的下标
// Index of the option closest to the current value
int OptionIndex(const float* options, float value)
{
    int best = 0;
    for (int i = 1; i < kOptionCount; ++i)
        if (std::fabs(options[i] - value) < std::fabs(options[best] - value))
            best = i;
    return best;
}

// 选项标签（例如 "0.5 秒" / "0.5 s"）
// Option labels, e.g. "0.5 秒" / "0.5 s"
std::vector<std::string> OptionLabels(const float* options)
{
    std::vector<std::string> out;
    out.reserve(kOptionCount);
    for (int i = 0; i < kOptionCount; ++i)
        out.push_back(FormatSeconds(options[i]));
    return out;
}

} // namespace

// ——————————————————————————— 设置页 ———————————————————————————
// Settings page

void SettingsPanel::Draw(Renderer& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    const Rect content = tm.layout_.content;
    DrawPageTitle(r, content, "设置", "Settings");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    // 三张卡片（刷新 / 进程结束 / 外观）+ 底部“恢复默认设置”按钮
    const auto boxes = LayoutCards(
        content, {CardHeight(2, kRowH), CardHeight(2, kRowH), CardHeight(1, kRowH), 32}, card_w);

    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        DrawTextInRect(r, rc, Tr(zh, en), 15, kSubText, 0);
    };

    // ===== 卡片 1：刷新间隔 =====
    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 2, kRowH);
        card_title(rows[0], "刷新", "Refresh");
        r.SetScissor(boxes[0]);
        const int perf =
            DrawOptionRow(r, ui, kText, rows[1], Tr("性能页刷新间隔", "Performance refresh"),
                          OptionLabels(kRefreshOptions),
                          OptionIndex(kRefreshOptions, tm.settings_page_.perf_interval));
        if (perf >= 0)
        { // 新间隔从点击时刻重新计
            tm.settings_page_.perf_interval = kRefreshOptions[perf];
            tm.refresh_timer_ = 0;
        }
        const int proc = DrawOptionRow(
            r, ui, kText, rows[2], Tr("进程列表刷新间隔", "Process list refresh"),
            OptionLabels(kProcOptions), OptionIndex(kProcOptions, tm.settings_page_.proc_interval));
        if (proc >= 0)
        {
            tm.settings_page_.proc_interval = kProcOptions[proc];
            tm.proc_timer_ = 0;
        }
        r.ClearScissor();
    }

    // ===== 卡片 2：结束进程行为 =====
    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 2, kRowH);
        card_title(rows[0], "进程结束", "End process");
        r.SetScissor(boxes[1]);
        const int wait = DrawOptionRow(
            r, ui, kText, rows[1], Tr("等待退出时间", "Wait before force quit"),
            OptionLabels(kEndOptions), OptionIndex(kEndOptions, tm.settings_page_.end_wait));
        if (wait >= 0)
            tm.settings_page_.end_wait = kEndOptions[wait];
        DrawTextInRect(r, rows[2],
                       Tr("结束后先请求正常退出；超过该时间仍未退出则提示强制结束。",
                          "A normal quit is requested first; if the process is still running after this "
                          "wait, force-quitting is offered."),
                       12, kDimText, 0);
        r.ClearScissor();
    }

    // ===== 卡片 3：外观（主题跟随系统，运行中实时切换）=====
    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 1, kRowH);
        card_title(rows[0], "外观", "Appearance");
        DrawInfoRow(r, kText, kSubText, rows[1], Tr("主题", "Theme"),
                    sys::SystemDarkMode()
                        ? Tr("跟随系统（当前：深色）", "Follow system (currently dark)")
                        : Tr("跟随系统（当前：浅色）", "Follow system (currently light)"));
    }

    // ===== 恢复默认设置（性能 1 秒 / 进程 2 秒 / 等待 2 秒）=====
    if (DrawSecondaryButton(r, ui, boxes[3], Tr("恢复默认设置", "Reset to defaults")))
    {
        tm.settings_page_ = TaskManager::SettingsPageState{};
        tm.refresh_timer_ = 0;
        tm.proc_timer_ = 0;
    }
}
