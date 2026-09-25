#include "taskmgr/panels.hpp"
#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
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
constexpr float kSegH = 28;          // 分段选项高度（必须显式给交叉轴尺寸，见下方说明）
constexpr float kBtnH = 30;          // 卡内按钮高度
constexpr float kCardGap = 14;       // 卡片之间的垂直间距

// 注意：fl::Flex 里子项的交叉轴尺寸只在 self != Stretch 时取自 item.cross。
// 行内容器若设了 align = Center/Start/End，子项默认 self 是 Stretch、cross 是 0，
// 算出来就是**高度为 0 的矩形**（文字仍能画出来，但填充/描边/命中测试全失效）。
// 因此需要真实高度的项（按钮、分段选项）必须显式写 .self = Center 与 .cross = 高度。
// Items needing a real height must set .self and .cross explicitly.

// 颜色向白色靠近（用于按钮悬停高亮）
Color lighten(Color c, float t) {
    return Color{c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}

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
    f.dir = fl::Dir::Row;   // align 保持 Stretch：两个子项都占满行高，文字垂直居中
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

// —— Bill 工具目录 ——
// Bill/ 里放着 iTerm.app 与一个待运行的可执行文件 123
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
                return ec ? dir / kBillDir : normalized;   // 归一化后的路径更利于状态栏显示
            }
            dir = dir.parent_path();
        }
    }
    return {};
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
    // 四张卡片（刷新 / 进程结束 / 外观 / 工具）+ 底部“恢复默认设置”按钮
    const auto boxes = layout_cards(content,
        {card_height(2, kRowH), card_height(2, kRowH), card_height(1, kRowH),
         card_height(2, kRowH), 32}, card_w);

    // 卡片标题
    auto card_title = [&](Rect rc, const char* zh, const char* en) {
        draw_text_in_rect(r, rc, tr(zh, en), 15, kSubText, 0);
    };

    // 设置行：左侧标签 + 右侧分段选项；每个选项的矩形登记为命中区（供 update 消费）
    auto option_row = [&](Rect row, int row_id, const char* zh, const char* en,
                          const float* options, int count, float value) {
        fl::Flex rf;
        rf.dir = fl::Dir::Row;
        rf.items = {fl::Item{.flex = 1},   // 标签占满行高
                    fl::Item{.size = (float)count * kSegW + (float)(count - 1) * kSegGap,
                             .cross = kSegH, .self = fl::Align::Center}};   // 选项组：固定高度
        const auto rc = rf.layout(row);
        draw_text_in_rect(r, rc[0], tr(zh, en), 14, kText, 0);

        fl::Flex sf;
        sf.dir = fl::Dir::Row;   // align 默认 Stretch：每个胶囊占满 kSegH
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

    // ===== 卡片 4：工具（用 Bill/iTerm.app 执行 Bill/123）=====
    draw_card(r, boxes[3]);
    {
        const auto rows = card_rows(boxes[3], 2, kRowH);
        card_title(rows[0], "工具", "Tools");
        r.set_scissor(boxes[3]);
        // 第 1 行：标签 + “运行”按钮（实心强调色 + 阴影，悬停更亮）
        fl::Flex rf;
        rf.dir = fl::Dir::Row;
        rf.items = {fl::Item{.flex = 1},
                    fl::Item{.size = 104, .cross = kBtnH, .self = fl::Align::Center}};
        const auto rc = rf.layout(rows[1]);
        draw_text_in_rect(r, rc[0], tr("用 iTerm 运行 123", "Run 123 in iTerm"), 14, kText, 0);
        const Rect btn = rc[1];
        r.draw_shadow(Rect{btn.x, btn.y + 1, btn.w, btn.h}, 8, kShadow, 5);
        r.draw_rounded_rect(btn, 8, tm.hover_tool_run_ ? lighten(kAccent, 0.18f) : kAccent);
        draw_text_in_rect(r, btn, tr("运行", "Run"), 13, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
        tm.tool_run_rect_ = btn;
        // 第 2 行：上次运行结果；没有结果时显示 Bill 目录的实际路径（找不到则标红提示）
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

    // ===== 恢复默认设置 =====
    {
        const Rect btn = boxes[4];
        r.draw_rounded_rect(btn, 8, tm.hover_reset_ ? kHoverBg : kCardBg);
        r.draw_rounded_outline(btn, 8, tm.hover_reset_ ? kAccent : kBorder, 1);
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
        const auto rc = f.layout(Rect{content.x + kPagePadX, y, card_w, kBtnH});
        const Rect btn = rc[1];
        // 链接按钮：描边胶囊 + 强调色文字，悬停变成实心强调色（明确的可点观感）
        if (tm.hover_about_link_) {
            r.draw_rounded_rect(btn, 8, kAccent);
            draw_text_in_rect(r, btn, "github.com/OwlWaker/Owl_Monitor", 12, Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
        } else {
            r.draw_rounded_rect(btn, 8, kCardBg);
            r.draw_rounded_outline(btn, 8, kAccent, 1);
            draw_text_in_rect(r, btn, "github.com/OwlWaker/Owl_Monitor", 12, kAccent, 1);
        }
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

// 运行 Bill 目录里的工具：让 Bill/iTerm.app 新建窗口执行 Bill/123。
// 启动在子进程里异步完成（不阻塞主循环），结果由 update() 轮询后写回卡片的状态文字。
// Run the Bill tool; the launch happens asynchronously and update() polls the result.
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
