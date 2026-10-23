// about_page.cpp - 关于页（仿 visual_ui 的一职责一文件）

#include "owl_monitor_internal.hpp"

#include <algorithm>
#include <string>
#include <vector>

using ::sys::Tr;

// 应用版本：CMake 在配置期用 git describe 注入（见 CMakeLists.txt）
// App version, injected by CMake from git describe at configure time
#ifndef OWL_VERSION
#define OWL_VERSION "dev"
#endif

namespace
{
// 项目主页：关于页的链接按钮用系统浏览器打开它
// Project home page, opened by the about page's link button
constexpr const char* kProjectUrl = "https://github.com/OwlWaker/Owl_Monitor";
}

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）

// 关于页面板：应用信息 / 技术栈 / 运行环境 三张卡片 + 项目主页链接。
// About panel: application info, tech stack, environment and the project link.

void AboutPanel::Draw(Renderer& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    const Rect content = tm.layout_.content;
    DrawPageTitle(r, content, "关于", "About");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    const auto boxes = LayoutCards(
        content, {CardHeight(4, kInfoRowH), CardHeight(3, kInfoRowH), CardHeight(5, kInfoRowH)}, card_w);

    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        DrawTextInRect(r, rc, Tr(zh, en), 15, kSubText, 0);
    };

    // ===== 卡片 1：应用信息 =====
    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 4, kInfoRowH);
        card_title(rows[0], "应用信息", "Application");
        DrawInfoRow(r, kText, kSubText, rows[1], Tr("名称", "Name"), Tr("猫头鹰监看器", "Owl Monitor"));
        DrawInfoRow(r, kText, kSubText, rows[2], Tr("版本", "Version"), std::string("v") + OWL_VERSION);
        DrawInfoRow(r, kText, kSubText, rows[3], Tr("许可", "License"), "MIT");
    }

    // ===== 卡片 2：技术栈 =====
    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 3, kInfoRowH);
        card_title(rows[0], "技术栈", "Tech stack");
        DrawInfoRow(r, kText, kSubText, rows[1], Tr("渲染后端", "Renderer"),
                    Tr("visual_ui（Vulkan / MoltenVK）", "visual_ui (Vulkan / MoltenVK)"));
        DrawInfoRow(r, kText, kSubText, rows[2], Tr("窗口与输入", "Windowing"),
                    Tr("GLFW 3.4（NO_API + CAMetalLayer）", "GLFW 3.4 (NO_API + CAMetalLayer)"));
        DrawInfoRow(r, kText, kSubText, rows[3], Tr("语言与 UI", "Language & UI"),
                    Tr("C++20 / Objective-C++，自研即时模式绘制 + 控件层",
                       "C++20 / Objective-C++, custom immediate-mode UI with a widget layer"));
    }

    // ===== 卡片 3：运行环境 =====
    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 5, kInfoRowH);
        card_title(rows[0], "运行环境", "Environment");
        const sys::CpuInfo& cpu = tm.cpu_;
        const sys::GpuInfo& gpu = tm.gpu_;
        DrawInfoRow(r, kText, kSubText, rows[1], Tr("系统", "System"), sys::OsVersion());
        DrawInfoRow(r, kText, kSubText, rows[2], Tr("芯片", "Chip"),
                    cpu.model.empty() ? Tr("未知", "Unknown") : cpu.model);
        DrawInfoRow(r, kText, kSubText, rows[3], Tr("物理 / 逻辑核心", "Physical / logical cores"),
                    std::to_string(cpu.physical) + " / " + std::to_string(cpu.logical));
        DrawInfoRow(r, kText, kSubText, rows[4], Tr("物理内存", "Memory"),
                    FormatBytes(tm.ov_.mem_total));
        DrawInfoRow(r, kText, kSubText, rows[5], Tr("图形", "Graphics"),
                    gpu.name.empty() ? Tr("未知", "Unknown") : gpu.name);
    }

    // ===== 项目主页链接（点击用系统默认浏览器打开）=====
    {
        const float w = std::min(320.0f, card_w - 8.0f);
        const Rect btn{content.x + kPagePadX + card_w - w, boxes[2].y + boxes[2].h + kCardGap, w, kBtnH};
        if (DrawLinkButton(r, ui, btn, "github.com/OwlWaker/Owl_Monitor"))
            tm.OpenAboutLink();
    }
}

// 用系统默认浏览器打开项目主页
void TaskManager::OpenAboutLink()
{
    platform::OpenUrl(kProjectUrl);
}
