#include "taskmgr/panels.hpp"
#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "taskmgr/widgets.hpp"
#include "platform/iterm_runner.hpp"
#include "platform/platform.hpp"
#include "sys/system.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include <mach-o/dyld.h>

// 界面语言翻译帮助（由 sys/system.hpp 提供，跟随系统语言）
using ::sys::tr;

// 设置页 / 关于页面板：卡片化布局，全部由 widgets 的卡片与行控件绘制，
// 悬停与点击在同帧判定（见 widgets.hpp），交互结果直接落到 TaskManager 的状态上。
// Settings / About panels, built from the widget layer; interaction happens in-frame.

namespace {

// 应用版本：CMake 在配置期用 git describe 注入（见 CMakeLists.txt）
// App version, injected by CMake from git describe at configure time
#ifndef OWL_VERSION
#define OWL_VERSION "dev"
#endif

// 项目主页：关于页的链接按钮用系统浏览器打开它
// Project home page, opened by the about page's link button
constexpr const char* kProjectUrl = "https://github.com/OwlWaker/Owl_Monitor";

// —— 设置项：可选项表（下标即选项顺序）——
// Setting option tables
constexpr float kRefreshOptions[] = {0.5f, 1.0f, 2.0f, 5.0f};   // 性能页/历史刷新间隔（秒）
constexpr float kProcOptions[]    = {1.0f, 2.0f, 5.0f, 10.0f};  // 进程列表刷新间隔（秒）
constexpr float kEndOptions[]     = {1.0f, 2.0f, 5.0f, 10.0f};  // 结束进程等待退出时间（秒）
constexpr int kOptionCount = 4;

// 秒数格式化：小于 1 秒保留一位小数
// Format seconds, keeping one decimal below 1 s
std::string fmt_seconds(float v) {
    char buf[16];
    if (v < 1.0f) std::snprintf(buf, sizeof buf, "%.1f", (double)v);
    else std::snprintf(buf, sizeof buf, "%.0f", (double)v);
    return std::string(buf) + tr("秒", " s");
}

// 当前值在选项表里最接近的下标
// Index of the option closest to the current value
int option_index(const float* options, float value) {
    int best = 0;
    for (int i = 1; i < kOptionCount; ++i)
        if (std::fabs(options[i] - value) < std::fabs(options[best] - value)) best = i;
    return best;
}

// 选项标签（例如 "0.5 秒" / "0.5 s"）
// Option labels, e.g. "0.5 秒" / "0.5 s"
std::vector<std::string> option_labels(const float* options) {
    std::vector<std::string> out;
    out.reserve(kOptionCount);
    for (int i = 0; i < kOptionCount; ++i) out.push_back(fmt_seconds(options[i]));
    return out;
}

// —— Bill 工具目录 ——
// Bill/ 里放着 iTerm.app 与待运行的可执行文件 123（打包时随包放进 Resources）
// The Bill folder holds iTerm.app plus the executable to run
constexpr const char* kBillDir = "Bill";
constexpr const char* kBillApp = "iTerm.app";
constexpr const char* kBillTool = "123";

// 定位 Bill 目录，候选起点按优先级排列：
//   1) .app/Contents/Resources（package_dmg.sh 会把 Bill 放进 app 资源，包里自带）
//   2) 可执行文件所在目录及其上级（开发时是 target/.. 即仓库根；也是 Bill 与 .app 并列的情况）
//   3) 当前工作目录及其上级
// 每个起点先看自己下面，再逐级向上最多 6 层。
// Locate the Bill folder: the .app Resources first, then upwards from the executable and
// the working directory, so both the raw binary and the packaged app find it.
std::filesystem::path find_bill_dir() {
    std::vector<std::filesystem::path> starts;
    std::filesystem::path exe_dir;
    char exe_path[PATH_MAX] = {0};
    uint32_t exe_size = sizeof(exe_path);
    if (_NSGetExecutablePath(exe_path, &exe_size) == 0) {
        std::error_code ec;
        const auto resolved = std::filesystem::canonical(exe_path, ec);
        if (!ec) exe_dir = resolved.parent_path();
    }
    if (!exe_dir.empty()) {
        starts.push_back(exe_dir / ".." / "Resources");  // .app 内的 Bill
        starts.push_back(exe_dir);
    }
    std::error_code cwd_ec;
    const auto cwd = std::filesystem::current_path(cwd_ec);
    if (!cwd_ec) starts.push_back(cwd);

    for (const auto& start : starts) {
        std::filesystem::path dir = start;
        for (int depth = 0; depth < 6 && !dir.empty(); ++depth) {
            if (std::filesystem::exists(dir / kBillDir / kBillApp)) {
                std::error_code ec;
                const auto normalized = std::filesystem::weakly_canonical(dir / kBillDir, ec);
                return ec ? dir / kBillDir : normalized;   // 归一化后的路径更利于显示
            }
            dir = dir.parent_path();
        }
    }
    return {};
}

} // namespace

// ——————————————————————————— 设置页 ———————————————————————————
// Settings page

void SettingsPanel::draw(Renderer& r, UiFrame& ui) {
    TaskManager& tm = owner_;
    const Rect content = tm.layout_.content;
    DrawPageTitle(r, content, "设置", "Settings");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    // 四张卡片（刷新 / 进程结束 / 外观 / 工具）+ 底部“恢复默认设置”按钮
    const auto boxes = LayoutCards(content,
        {CardHeight(2, kRowH), CardHeight(2, kRowH), CardHeight(1, kRowH),
         CardHeight(2, kRowH), 32}, card_w);

    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        draw_text_in_rect(r, rc, tr(zh, en), 15, kSubText, 0);
    };

    // ===== 卡片 1：刷新间隔 =====
    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 2, kRowH);
        card_title(rows[0], "刷新", "Refresh");
        r.set_scissor(boxes[0]);
        const int perf = DrawOptionRow(r, ui, kText, rows[1], tr("性能页刷新间隔", "Performance refresh"),
                                       option_labels(kRefreshOptions),
                                       option_index(kRefreshOptions, tm.settings_page_.perf_interval));
        if (perf >= 0) {   // 新间隔从点击时刻重新计
            tm.settings_page_.perf_interval = kRefreshOptions[perf];
            tm.refresh_timer_ = 0;
        }
        const int proc = DrawOptionRow(r, ui, kText, rows[2], tr("进程列表刷新间隔", "Process list refresh"),
                                       option_labels(kProcOptions),
                                       option_index(kProcOptions, tm.settings_page_.proc_interval));
        if (proc >= 0) {
            tm.settings_page_.proc_interval = kProcOptions[proc];
            tm.proc_timer_ = 0;
        }
        r.clear_scissor();
    }

    // ===== 卡片 2：结束进程行为 =====
    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 2, kRowH);
        card_title(rows[0], "进程结束", "End process");
        r.set_scissor(boxes[1]);
        const int wait = DrawOptionRow(r, ui, kText, rows[1], tr("等待退出时间", "Wait before force quit"),
                                       option_labels(kEndOptions),
                                       option_index(kEndOptions, tm.settings_page_.end_wait));
        if (wait >= 0) tm.settings_page_.end_wait = kEndOptions[wait];
        draw_text_in_rect(r, rows[2], tr("结束后先请求正常退出；超过该时间仍未退出则提示强制结束。",
                                         "A normal quit is requested first; if the process is still running after this wait, force-quitting is offered."),
                          12, kDimText, 0);
        r.clear_scissor();
    }

    // ===== 卡片 3：外观（主题跟随系统，运行中实时切换）=====
    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 1, kRowH);
        card_title(rows[0], "外观", "Appearance");
        DrawInfoRow(r, kText, kSubText, rows[1], tr("主题", "Theme"),
                    theme::system_dark_mode() ? tr("跟随系统（当前：深色）", "Follow system (currently dark)")
                                              : tr("跟随系统（当前：浅色）", "Follow system (currently light)"));
    }

    // ===== 卡片 4：工具（用 Bill/iTerm.app 执行 Bill/123）=====
    DrawCard(r, boxes[3]);
    {
        const auto rows = CardRows(boxes[3], 2, kRowH);
        card_title(rows[0], "工具", "Tools");
        r.set_scissor(boxes[3]);
        draw_text_in_rect(r, rows[1], tr("用 iTerm 运行 123", "Run 123 in iTerm"), 14, kText, 0);
        if (DrawButton(r, ui, SlotRight(rows[1], 104, kBtnH), tr("运行", "Run"))) tm.run_bill_tool();
        // 第二行：上次运行结果；没有结果时显示 Bill 目录的实际路径（找不到则标红）
        const std::filesystem::path bill = find_bill_dir();
        if (!tm.tool_status_.empty()) {
            draw_text_in_rect(r, rows[2], tm.tool_status_, 12, kSubText, 0);
        } else if (bill.empty()) {
            draw_text_in_rect(r, rows[2], tr("未找到 Bill 文件夹（应与可执行文件同仓库）",
                                             "Bill folder not found next to the executable"),
                              12, kRed, 0);
        } else {
            draw_text_in_rect(r, rows[2], bill.string(), 12, kDimText, 0);
        }
        r.clear_scissor();
    }

    // ===== 恢复默认设置（性能 1 秒 / 进程 2 秒 / 等待 2 秒）=====
    if (DrawSecondaryButton(r, ui, boxes[4], tr("恢复默认设置", "Reset to defaults"))) {
        tm.settings_page_ = TaskManager::SettingsPageState{};
        tm.refresh_timer_ = 0;
        tm.proc_timer_ = 0;
    }
}

// ——————————————————————————— 关于页 ———————————————————————————
// About page

void AboutPanel::draw(Renderer& r, UiFrame& ui) {
    TaskManager& tm = owner_;
    const Rect content = tm.layout_.content;
    DrawPageTitle(r, content, "关于", "About");

    const float card_w = std::min(content.w - kPagePadX * 2, kMaxCardW);
    const auto boxes = LayoutCards(content,
        {CardHeight(4, kInfoRowH), CardHeight(3, kInfoRowH), CardHeight(5, kInfoRowH)}, card_w);

    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        draw_text_in_rect(r, rc, tr(zh, en), 15, kSubText, 0);
    };

    // ===== 卡片 1：应用信息 =====
    DrawCard(r, boxes[0]);
    {
        const auto rows = CardRows(boxes[0], 4, kInfoRowH);
        card_title(rows[0], "应用信息", "Application");
        DrawInfoRow(r, kText, kSubText, rows[1], tr("名称", "Name"), tr("猫头鹰监看器", "Owl Monitor"));
        DrawInfoRow(r, kText, kSubText, rows[2], tr("版本", "Version"), std::string("v") + OWL_VERSION);
        DrawInfoRow(r, kText, kSubText, rows[3], tr("许可", "License"), "MIT");
    }

    // ===== 卡片 2：技术栈 =====
    DrawCard(r, boxes[1]);
    {
        const auto rows = CardRows(boxes[1], 3, kInfoRowH);
        card_title(rows[0], "技术栈", "Tech stack");
        DrawInfoRow(r, kText, kSubText, rows[1], tr("渲染后端", "Renderer"),
                    tr("Metal（MSL 运行时编译）", "Metal (MSL compiled at runtime)"));
        DrawInfoRow(r, kText, kSubText, rows[2], tr("窗口与输入", "Windowing"),
                    tr("GLFW 3.4（NO_API + CAMetalLayer）", "GLFW 3.4 (NO_API + CAMetalLayer)"));
        DrawInfoRow(r, kText, kSubText, rows[3], tr("语言与 UI", "Language & UI"),
                    tr("C++20 / Objective-C++，自研即时模式绘制 + 控件层",
                       "C++20 / Objective-C++, custom immediate-mode UI with a widget layer"));
    }

    // ===== 卡片 3：运行环境 =====
    DrawCard(r, boxes[2]);
    {
        const auto rows = CardRows(boxes[2], 5, kInfoRowH);
        card_title(rows[0], "运行环境", "Environment");
        const sys::CpuInfo& cpu = tm.cpu_;
        const sys::GpuInfo& gpu = tm.gpu_;
        DrawInfoRow(r, kText, kSubText, rows[1], tr("系统", "System"), sys::os_version());
        DrawInfoRow(r, kText, kSubText, rows[2], tr("芯片", "Chip"),
                    cpu.model.empty() ? tr("未知", "Unknown") : cpu.model);
        DrawInfoRow(r, kText, kSubText, rows[3], tr("物理 / 逻辑核心", "Physical / logical cores"),
                    std::to_string(cpu.physical) + " / " + std::to_string(cpu.logical));
        DrawInfoRow(r, kText, kSubText, rows[4], tr("物理内存", "Memory"), fmt_bytes(tm.ov_.mem_total));
        DrawInfoRow(r, kText, kSubText, rows[5], tr("图形", "Graphics"),
                    gpu.name.empty() ? tr("未知", "Unknown") : gpu.name);
    }

    // ===== 项目主页链接（点击用系统默认浏览器打开）=====
    {
        const float w = std::min(320.0f, card_w - 8.0f);
        const Rect btn{content.x + kPagePadX + card_w - w,
                       boxes[2].y + boxes[2].h + kCardGap, w, kBtnH};
        if (DrawLinkButton(r, ui, btn, "github.com/OwlWaker/Owl_Monitor")) tm.open_about_link();
    }
}

// ————————————————————— 设置页的工具动作 —————————————————————
// Tool actions owned by TaskManager

// 运行 Bill 目录里的工具：让 Bill/iTerm.app 新建窗口执行 Bill/123。
// 启动在子进程里异步完成（不阻塞主循环），结果由 update() 轮询后写回状态文字。
void TaskManager::run_bill_tool() {
    const std::filesystem::path bill = find_bill_dir();
    if (bill.empty()) {
        tool_status_ = tr("未找到 Bill 文件夹", "Bill folder not found");
        return;
    }
    const std::filesystem::path app = bill / kBillApp;
    const std::filesystem::path tool = bill / kBillTool;
    if (!std::filesystem::exists(app)) {
        tool_status_ = std::string(tr("未找到 iTerm：", "iTerm not found: ")) + app.string();
        return;
    }
    if (!std::filesystem::exists(tool)) {
        tool_status_ = std::string(tr("未找到可执行文件：", "Executable not found: ")) + tool.string();
        return;
    }
    // 命令用双引号包住，兼容含空格的路径（AppleScript 字符串在桥里再转义）
    const std::string command = "\"" + tool.string() + "\"";
    auto result = std::make_shared<ToolResult>();
    tool_result_ = result;   // 主线程与后台线程各持一份引用，回调期间状态不会被销毁
    tool_status_ = tr("正在启动 iTerm…（首次会请求“自动化”授权）",
                      "Starting iTerm... (first run asks for Automation permission)");
    platform_run_command_in_iterm(app.string(), command, [result](std::string error) {
        {
            std::lock_guard<std::mutex> lock(result->mutex);
            result->error = std::move(error);
        }
        result->finished.store(true);
    });
}

// 用系统默认浏览器打开项目主页
void TaskManager::open_about_link() { platform_open_url(kProjectUrl); }
