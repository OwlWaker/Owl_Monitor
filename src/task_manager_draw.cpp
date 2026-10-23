// task_manager_draw.cpp - 整帧绘制与导航栏（仿 visual_ui 的一职责一文件）

#include "owl_monitor_internal.hpp"

#include <string>

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）
using ::sys::Tr;

namespace
{
// 顶部导航项标签（顺序与 TaskManager::Page / UiLayout::nav 一致）
// Top nav labels; the order matches TaskManager::Page and UiLayout::nav
const char* const kNavLabelsZh[kNavCount] = {"性能", "进程", "设置", "关于"};
const char* const kNavLabelsEn[kNavCount] = {"Performance", "Processes", "Settings", "About"};
}

// 绘制：铺背景 → 顶部导航栏 → 当前页面。交互由各页面在绘制时就地判定（单遍）。
// Draw the frame: background, navbar, then the current page. Panels Hit-test in-frame.

void TaskManager::Draw(Renderer& r, UiFrame& ui)
{
    // 同步系统深浅色模式，刷新当前配色（运行中切换也实时跟随）
    theme::Update();
    r.DrawRect(Rect{0, 0, w_, h_}, kNavBg);
    search_box_clicked_ = false; // 本帧搜索框是否被点击（用于下面的失焦判定）
    DrawNavBar(r, ui);
    switch (page_)
    {
    case Page::Overview:
        overview_panel_.Draw(r, ui);
        break;
    case Page::Processes:
        processes_panel_.Draw(r, ui);
        break;
    case Page::Settings:
        settings_panel_.Draw(r, ui);
        break;
    case Page::About:
        about_panel_.Draw(r, ui);
        break;
    }
    // 搜索框失焦：切到了别的页面，或本帧的点击落在搜索框以外的地方
    // The search box loses focus when another page is shown or something else is clicked
    if (processes_page_.search_box.focused &&
        (page_ != Page::Processes || (ui.clicked && !search_box_clicked_)))
    {
        processes_page_.search_box.focused = false;
        redraw_request_ = true;
    }
    // 悬停控件变化（鼠标移到别的控件上）或本帧发生过点击 → 请求再画一帧：
    // 悬停高亮才会跟手，原生控件的可用态/选项高亮也才能反映刚点击后的新状态。
    // Hover change or any click asks for one more frame.
    if (ui.hover_id != last_hover_id_ || ui.clicked)
    {
        last_hover_id_ = ui.hover_id;
        redraw_request_ = true;
    }
}

// 顶部导航栏（Win11 风格）：四个导航项 + 会滑动的白色选中块 + 原生控件的对齐。
// Top navbar: four items, the sliding selection pill, and the native control alignment.
void TaskManager::DrawNavBar(Renderer& r, UiFrame& ui)
{
    layout_.sidebar = Rect{0, 0, w_, kTopNavH};
    r.DrawRect(layout_.sidebar, kNavBg);
    r.DrawRect(Rect{0, kTopNavH - 1, w_, 1}, kDivider);

    // 导航容器背景（包住四个导航项，上下各留 2px）
    const Rect& first = layout_.nav[0];
    const Rect& last = layout_.NavAt(kNavCount - 1);
    const Rect sb_box{first.x, first.y - 2, last.x + last.w - first.x, first.h + 4};
    r.DrawRoundedRect(sb_box, 12, kCardBg);
    r.DrawRoundedOutline(sb_box, 12, kBorder, 1);

    // 白色选中块：各项等宽等距，按序号在本帧的导航项位置之间插值
    const float sel_x = first.x + (last.x - first.x) * (nav_anim_ / (float)(kNavCount - 1));
    const float sel_h = kTopNavH - 8;
    r.DrawRoundedRect(Rect{sel_x, (kTopNavH - sel_h) * 0.5f, first.w, sel_h}, 16,
                      Color{1.0f, 1.0f, 1.0f, 0.92f});

    // 标题
    DrawTextInRect(r, layout_.top_title, Tr("猫头鹰监看器", "Owl Monitor"), 15, kText, 0);

    // 导航项：文字居中，选中项用深色（白底可读）；点击即切页
    for (int i = 0; i < kNavCount; ++i)
    {
        const Rect& rc = layout_.nav[i];
        if (UiTest(ui, rc).click)
            page_ = (Page)i;
        const bool active = (PageIndex(page_) == i);
        DrawTextInRect(r, rc, Tr(kNavLabelsZh[i], kNavLabelsEn[i]), 14,
                       active ? Color{0.12f, 0.12f, 0.13f, 1.0f} : kSubText, 1);
    }

    // 自绘搜索框与结束进程按钮：只在进程页显示（整页重绘，切页时自然消失）
    // Self-drawn search box and end-process button, shown on the processes page only
    if (page_ == Page::Processes)
    {
        DrawSearchField(r, ui);
        DrawEndButton(r, ui);
    }
}

// 自绘搜索框：位置来自布局，文本编辑在 Update() 里应用
// Self-drawn search box; its text editing is applied in Update()
void TaskManager::DrawSearchField(Renderer& r, UiFrame& ui)
{
    auto& st = processes_page_;
    if (DrawSearchBox(r, ui, layout_.top_search, st.search_text,
                      Tr("搜索名称、发布者或 PID", "Search name, publisher or PID"), st.search_box))
        search_box_clicked_ = true;
    // 把光标矩形交给输入法：中文候选框会贴着光标显示（不可见锚点视图，不参与绘制）
    // Hand the caret rect to the IME so the candidate box follows the caret
    const Rect& cr = st.search_box.caret_rect;
    window_.SetImeRect(cr.x, cr.y, cr.w, cr.h);
}

// 自绘结束进程按钮：未选中进程时置灰禁用（禁用态不参与命中，也点不动）
// Self-drawn end-process button; greyed out and non-interactive while nothing is selected
void TaskManager::DrawEndButton(Renderer& r, UiFrame& ui)
{
    // 比顶部栏矮 4px 并下移 2px，使其在顶栏里垂直居中
    const Rect btn{layout_.top_endbtn.x, layout_.top_endbtn.y + 2, layout_.top_endbtn.w,
                   layout_.top_endbtn.h - 4};
    if (DrawButton(r, ui, btn, Tr("结束进程", "End process"), sel_pid_ >= 0))
        OnEndButtonClicked();
}
