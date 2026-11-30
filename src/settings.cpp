#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "ui_internal.hpp"
#include "platform.hpp"

using sys::Tr;

// Settings controls and application information.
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
