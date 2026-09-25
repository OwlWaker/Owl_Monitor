#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "sys/system.hpp"

#include <algorithm>
#include <string>

#if defined(__APPLE__)
// 避免引入 GLFW/Vulkan 头，仅前置声明（实现在 search_field.mm / end_button.mm）
void platform_set_search_field_rect(float x, float y, float w, float h);
void platform_set_search_field_text(const char* text);
void platform_set_search_field_visible(bool visible);
void platform_set_end_button_rect(float x, float y, float w, float h);
void platform_set_end_button_enabled(bool enabled);
void platform_set_end_button_visible(bool visible);
#endif

// 界面语言翻译帮助（由 sys/system.hpp 提供，跟随系统语言）
using ::sys::tr;

namespace {
// 顶部导航项标签（顺序与 TaskManager::Page / UiLayout::nav 一致）
// Top nav labels; the order matches TaskManager::Page and UiLayout::nav
const char* const kNavLabelsZh[kNavCount] = {"性能", "进程", "设置", "关于"};
const char* const kNavLabelsEn[kNavCount] = {"Performance", "Processes", "Settings", "About"};
}

// 页面绘制：顶部导航栏 / 性能页（设备列表 + 详情）/ 进程页（分组列表）/ 设置页 / 关于页。
// Page drawing: navbar, overview page, processes page, settings page and about page.

void TaskManager::draw(Renderer& r) {
    // 同步系统深浅色模式，刷新当前配色（运行中切换也实时跟随）
    theme::update();
    // 先铺满窗口背景，再画顶部导航栏与当前页面
    r.draw_rect(Rect{0, 0, w_, h_}, kNavBg);
    draw_sidebar(r);
    switch (page_) {
        case Page::Overview:  overview_.draw(r);  break;
        case Page::Processes: processes_.draw(r); break;
        case Page::Settings:  settings_.draw(r);  break;
        case Page::About:     about_.draw(r);     break;
    }
}

// 顶部导航栏（Win11 风格）：红绿灯留白 + 标题 + 页面导航项；选中项高亮。
// 导航项内部由 Row 容器排布，无硬编码偏移。
// Top navbar (Win11 style): traffic-light gap, title and the page nav items.
void TaskManager::draw_sidebar(Renderer& r) {
    // 顶部导航栏（横向，自绘标题栏）
    layout_.sidebar = Rect{0, 0, w_, kTopNavH};
    r.draw_rect(layout_.sidebar, kNavBg);
    r.draw_rect(Rect{0, kTopNavH - 1, w_, 1}, kDivider);

    // 顶部栏元素矩形（与 UiLayout::compute 用同一套弹性容器；导航项矩形直接取自布局层）
    fl::Flex f;
    f.dir = fl::Dir::Row;
    f.pad = {0, 4, 8, 4};
    f.gap = 10;
    f.items = {{.size = 72}, {.size = 120}, {.size = 110}, {.flex = 1}, {.size = 220}};
    auto rc = f.layout(layout_.sidebar);
    const Rect title_rc = rc[1], endbtn_rc = rc[2], search_rc = rc[4];

    // sidebar 大框：包住全部导航项，上下各留 2px
    const Rect& first = layout_.nav[0];
    const Rect& last = layout_.nav_at(kNavCount - 1);
    const Rect sb_box{first.x, first.y - 2, last.x + last.w - first.x, first.h + 4};
    r.draw_rounded_rect(sb_box, 12, kCardBg);
    r.draw_rounded_outline(sb_box, 12, kBorder, 1);

    // 红绿灯右侧的"任务管理器"标题
    draw_text_in_rect(r, title_rc, tr("猫头鹰监看器", "Owl Monitor"), 15, kText, 0);
    // 搜索输入框与结束进程按钮：仅进程页显示，性能页隐藏
    if (page_ == Page::Processes) {
        // 搜索输入框：位置交给原生 AppKit 输入框（不再由 C++ 自绘）；记录矩形供其定位。
        search_rect_ = search_rc;
#if defined(__APPLE__)
        platform_set_search_field_rect(search_rc.x, search_rc.y, search_rc.w, search_rc.h);
        platform_set_search_field_text(search_text_.c_str());
#endif
        // 结束进程按钮：位置交给原生 AppKit 按钮（不再由 C++ 自绘）；未选中进程时置灰。
        // 高度比顶部栏小 8px，y 下移 4px 使其垂直居中。
        endbtn_rect_ = endbtn_rc;
#if defined(__APPLE__)
        platform_set_end_button_rect(endbtn_rc.x, endbtn_rc.y + 4, endbtn_rc.w, endbtn_rc.h - 8);
        platform_set_end_button_enabled(sel_pid_ >= 0);
#endif
    }

    // 白色选中矩形：随 nav_anim_ 在导航项之间平滑移动（各项等宽等距，按序号插值即可）
    const Rect& last_nav = layout_.nav_at(kNavCount - 1);
    const float sel_x = first.x + (last_nav.x - first.x) * (nav_anim_ / (float)(kNavCount - 1));
    const float sel_h = kTopNavH - 8;
    const float sel_y = (kTopNavH - sel_h) * 0.5f;
    r.draw_rounded_rect(Rect{sel_x, sel_y, first.w, sel_h}, 16, Color{1.0f, 1.0f, 1.0f, 0.92f});

    // 导航项：仅文字，水平居中；选中项文字用深色（白底可读）
    auto draw_nav = [&](Rect rc, const std::string& label, bool active) {
        fl::Flex nf;
        nf.dir = fl::Dir::Row;
        nf.pad = {8, 0, 8, 0};
        nf.align = fl::Align::Center;
        nf.justify = fl::Justify::Center;
        nf.items = {{.flex = 1, .self = fl::Align::Center}};
        auto in = nf.layout(rc);
        const Color txt = active ? Color{0.12f, 0.12f, 0.13f, 1.0f} : kSubText;
        draw_text_in_rect(r, in[0], label, 14, txt, 1);
    };
    for (int i = 0; i < kNavCount; ++i) {
        draw_nav(layout_.nav[i], tr(kNavLabelsZh[i], kNavLabelsEn[i]), page_index(page_) == i);
    }

#if defined(__APPLE__)
    // 仅进程页显示原生搜索输入框与结束进程按钮，其余页面隐藏
    // Show the native search field / end button only on the processes page.
    platform_set_search_field_visible(page_ == Page::Processes);
    platform_set_end_button_visible(page_ == Page::Processes);
#endif
}




