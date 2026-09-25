#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "taskmgr/widgets.hpp"
#include "sys/system.hpp"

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

// 绘制：铺背景 → 顶部导航栏 → 当前页面。交互由各页面在绘制时就地判定（单遍）。
// Draw the frame: background, navbar, then the current page. Panels hit-test in-frame.

void TaskManager::draw(Renderer& r, UiFrame& ui) {
    // 同步系统深浅色模式，刷新当前配色（运行中切换也实时跟随）
    theme::update();
    r.draw_rect(Rect{0, 0, w_, h_}, kNavBg);
    draw_navbar(r, ui);
    switch (page_) {
        case Page::Overview:  overview_panel_.draw(r, ui);  break;
        case Page::Processes: processes_panel_.draw(r, ui); break;
        case Page::Settings:  settings_panel_.draw(r, ui);  break;
        case Page::About:     about_panel_.draw(r, ui);     break;
    }
    // 悬停控件变化（鼠标移到别的控件上）或本帧发生过点击 → 请求再画一帧：
    // 悬停高亮才会跟手，原生控件的可用态/选项高亮也才能反映刚点击后的新状态。
    // Hover change or any click asks for one more frame.
    if (ui.hover_id != last_hover_id_ || ui.clicked) {
        last_hover_id_ = ui.hover_id;
        redraw_request_ = true;
    }
}

// 顶部导航栏（Win11 风格）：四个导航项 + 会滑动的白色选中块 + 原生控件的对齐。
// Top navbar: four items, the sliding selection pill, and the native control alignment.
void TaskManager::draw_navbar(Renderer& r, UiFrame& ui) {
    layout_.sidebar = Rect{0, 0, w_, kTopNavH};
    r.draw_rect(layout_.sidebar, kNavBg);
    r.draw_rect(Rect{0, kTopNavH - 1, w_, 1}, kDivider);

    // 导航容器背景（包住四个导航项，上下各留 2px）
    const Rect& first = layout_.nav[0];
    const Rect& last = layout_.nav_at(kNavCount - 1);
    const Rect sb_box{first.x, first.y - 2, last.x + last.w - first.x, first.h + 4};
    r.draw_rounded_rect(sb_box, 12, kCardBg);
    r.draw_rounded_outline(sb_box, 12, kBorder, 1);

    // 白色选中块：各项等宽等距，按序号在本帧的导航项位置之间插值
    const float sel_x = first.x + (last.x - first.x) * (nav_anim_ / (float)(kNavCount - 1));
    const float sel_h = kTopNavH - 8;
    r.draw_rounded_rect(Rect{sel_x, (kTopNavH - sel_h) * 0.5f, first.w, sel_h}, 16,
                        Color{1.0f, 1.0f, 1.0f, 0.92f});

    // 标题
    draw_text_in_rect(r, layout_.top_title, tr("猫头鹰监看器", "Owl Monitor"), 15, kText, 0);

    // 导航项：文字居中，选中项用深色（白底可读）；点击即切页
    for (int i = 0; i < kNavCount; ++i) {
        const Rect& rc = layout_.nav[i];
        if (UiTest(ui, rc).click) page_ = (Page)i;
        const bool active = (page_index(page_) == i);
        draw_text_in_rect(r, rc, tr(kNavLabelsZh[i], kNavLabelsEn[i]), 14,
                          active ? Color{0.12f, 0.12f, 0.13f, 1.0f} : kSubText, 1);
    }

#if defined(__APPLE__)
    // 原生搜索框与结束按钮只在进程页显示，位置每帧与布局对齐
    const bool on_processes = (page_ == Page::Processes);
    if (on_processes) {
        processes_page_.search_rect = layout_.top_search;
        processes_page_.end_btn_rect = layout_.top_endbtn;
        platform_set_search_field_rect(layout_.top_search.x, layout_.top_search.y,
                                       layout_.top_search.w, layout_.top_search.h);
        platform_set_search_field_text(processes_page_.search_text.c_str());
        // 结束按钮比顶部栏矮 8px 并下移 4px，使其垂直居中
        platform_set_end_button_rect(layout_.top_endbtn.x, layout_.top_endbtn.y + 4,
                                     layout_.top_endbtn.w, layout_.top_endbtn.h - 8);
        platform_set_end_button_enabled(sel_pid_ >= 0);
    }
    platform_set_search_field_visible(on_processes);
    platform_set_end_button_visible(on_processes);
#endif
}
