// task_manager.cpp - 任务管理器：状态、更新、整帧绘制与顶部导航栏。
// Task manager: state, per-frame update, frame drawing and the top bar.

#include "owl_monitor_internal.hpp"

#include <algorithm>
#include <cmath>
#include <signal.h>
#include <string>

using ::sys::Tr;

// 生命周期 / 每帧更新 / 进程页动作。输入部分很薄：点击类交互都已随绘制就地处理
// （见 ui.hpp 的控件一节），这里只负责跨帧的事情——窗口拖动、滚轮、结束进程流程、数据刷新。
// Lifecycle, per-frame update and process-page actions. Clicks are handled while
// drawing; this file only owns state that spans frames.


namespace
{
// 导航选中滑块的平滑速度（时间常数的倒数）
constexpr float kNavSpeed = 14.0f;
// 滚轮一格滚动的像素数
constexpr float kWheelStep = 50.0f;
}

// 构造即完成一次性读取与首屏快照：采样器在构造函数里已预热，这里只取第一份数据
// Construction performs the one-shot reads and the first snapshot; the sampler warms itself up
TaskManager::TaskManager(platform::Window& window) : window_(window)
{
    // 一次性读取 CPU / GPU 硬件信息（核心、缓存、架构等）
    sys::SampleCpuInfo(cpu_);
    sys::SampleGpuInfo(gpu_);
    // 立即采样一次，让首屏就有进程列表与总体数据（不必等第一个刷新周期）
    sampler_.SampleOverview(ov_);
    sampler_.SampleProcs(procs_);
    ApplySort();
}

void TaskManager::Resize(float width, float height)
{
    w_ = width;
    h_ = height;
    Layout();
}

// 布局：由 UiLayout 计算各区域矩形（顶部导航栏 + 内容区 + 性能页分区）
void TaskManager::Layout()
{
    layout_.Compute(w_, h_);
}

// 按当前排序列/方向排序；排序后按选中 PID 重新定位行索引，保证高亮与结束目标一致
void TaskManager::ApplySort()
{
    auto& st = processes_page_;
    std::sort(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& a, const sys::ProcInfo& b) {
        int cmp = 0;
        switch (st.sort_col)
        {
        // 第 0 列「名称」按应用显示名排序，没有显示名时退回可执行名
        // Column 0 sorts by app display name, falling back to the executable name
        case 0: {
            const std::string& na = a.display_name.empty() ? a.name : a.display_name;
            const std::string& nb = b.display_name.empty() ? b.name : b.display_name;
            cmp = na.compare(nb);
            break;
        }
        case 2:
            cmp = a.name.compare(b.name);
            break;
        case 1:
            cmp = (a.pid < b.pid) ? -1 : (a.pid > b.pid ? 1 : 0);
            break;
        case 3:
            cmp = (a.cpu_percent < b.cpu_percent) ? -1 : (a.cpu_percent > b.cpu_percent ? 1 : 0);
            break;
        case 4:
            cmp = (a.mem_bytes < b.mem_bytes) ? -1 : (a.mem_bytes > b.mem_bytes ? 1 : 0);
            break;
        case 5: {
            const double da = a.disk_read_bs + a.disk_write_bs, db = b.disk_read_bs + b.disk_write_bs;
            cmp = (da < db) ? -1 : (da > db ? 1 : 0);
            break;
        }
        }
        return st.sort_asc ? (cmp < 0) : (cmp > 0);
    });
    if (sel_pid_ >= 0)
    {
        st.sel_row = -1;
        for (size_t i = 0; i < procs_.size(); ++i)
            if (procs_[i].pid == sel_pid_)
            {
                st.sel_row = (int)i;
                break;
            }
    }
}

// 选中进程（进程页在绘制时按点击调用）：行索引与 PID 一起更新
void TaskManager::SelectProcess(int index)
{
    if (index < 0 || index >= (int)procs_.size())
        return;
    processes_page_.sel_row = index;
    sel_pid_ = procs_[index].pid;
}

// ————————————————— 每帧更新的各步骤 —————————————————

// 本帧的补帧请求：悬停/点击在绘制期间记账，下一帧再画一次让状态生效
// Redraw request recorded while drawing; the loop paints one more frame
bool TaskManager::ConsumeAsyncEvents()
{
    if (!redraw_request_)
        return false;
    redraw_request_ = false;
    return true;
}

// 顶部栏按住并移动超过阈值即拖动窗口（系统原生拖动，无标题栏也能拖）
void TaskManager::UpdateWindowDrag(float mx, float my, bool mouse_down, bool mouse_pressed)
{
    if (mouse_pressed)
    {
        press_mx_ = mx;
        press_my_ = my;
        dragging_win_ = false;
    }
    if (mouse_down && !dragging_win_ && Hit(layout_.sidebar, mx, my) &&
        (std::fabs(mx - press_mx_) > 3.0f || std::fabs(my - press_my_) > 3.0f))
    {
        dragging_win_ = true;
        window_.Drag(mx, my);
    }
}

// 结束进程：轮询已发 SIGTERM 的进程；超过设置页的等待时间仍存活则弹出"强制结束"确认
// （确认框由平台层以原生 NSAlert 异步弹出，结果经 EndConfirmDone 回调）
void TaskManager::UpdateEndProcess(float dt)
{
    if (pending_pid_ < 0 || end_stage_ != EndStage::None)
        return;
    pending_timer_ += dt;
    if (pending_timer_ < settings_page_.end_wait)
        return;
    if (sys::ProcessExists(pending_pid_))
    {
        end_pid_ = pending_pid_;
        end_msg_ =
            std::string(sys::Tr("进程未退出，是否强制结束？", "The process did not exit. Force end?")) +
            " (PID " + std::to_string(end_pid_) + ")?";
        end_stage_ = EndStage::ForceConfirm;
        platform::ConfirmSheet(window_.NativeHandle(), sys::Tr("强制结束", "Force end"),
                               end_msg_.c_str(), sys::Tr("强制结束", "Force end"),
                               sys::Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
        pending_pid_ = -1;
    }
    else
    {
        sel_pid_ = -1;
        processes_page_.sel_row = -1;
        pending_pid_ = -1;
        redraw_request_ = true; // 选中被清除 → 自绘结束按钮要变回禁用态
    }
}

// 进程列表滚轮：按内容高度钳制。内容高度与可视高度由面板绘制时记录，
// 这里不再重复计算过滤与几何。
bool TaskManager::UpdateScroll(double scroll_delta)
{
    auto& st = processes_page_;
    if (page_ != Page::Processes || scroll_delta == 0 || st.list_view_h <= 0)
        return false;
    st.scroll -= (float)scroll_delta * kWheelStep;
    const float max_scroll = std::max(0.0f, st.list_content_h - st.list_view_h);
    st.scroll = ui::Clamp(st.scroll, 0.0f, max_scroll);
    return true;
}

// 导航选中白色滑块：指数平滑趋向当前页面序号（返回动画是否仍在进行）
bool TaskManager::UpdateNavAnimation(float dt)
{
    const float target = (float)PageIndex(page_);
    nav_anim_ = ui::Approach(nav_anim_, target, kNavSpeed, dt);
    if (std::fabs(nav_anim_ - target) < 0.001f)
    {
        nav_anim_ = target;
        return false;
    }
    return true;
}

// 低频刷新：性能页/总体/历史按设置页的间隔；进程列表同理（默认 1 秒 / 2 秒）
bool TaskManager::UpdateRefresh(float dt)
{
    bool repaint = false;
    refresh_timer_ += dt;
    if (refresh_timer_ >= settings_page_.perf_interval)
    {
        refresh_timer_ = 0;
        repaint = true;
        sampler_.SampleOverview(ov_);
        // 每核使用率推入历史（平滑；逻辑核数变化时重建缓冲）
        std::vector<double> cores;
        if (sampler_.SampleCores(cores))
        {
            if (hist_.core_hist.size() != cores.size())
            {
                hist_.core_hist.clear();
                hist_.core_hist.resize(cores.size());
            }
            // 总体 CPU 使用率 = 所有逻辑核平均（单独推入一条历史用于大曲线）
            double cpu_sum = 0;
            for (size_t i = 0; i < cores.size(); ++i)
            {
                History::PushSmooth(hist_.core_hist[i], (float)cores[i]);
                cpu_sum += cores[i];
            }
            History::PushSmooth(hist_.cpu_hist,
                                (float)(cores.empty() ? 0.0 : cpu_sum / (double)cores.size()));
        }
        // GPU 总体使用率（获取失败则沿用上次值）
        const double gu = sys::SampleGpuUtilization();
        if (gu >= 0)
            hist_.gpu_util = (float)gu;
        History::PushSmooth(hist_.gpu_hist, hist_.gpu_util);
        // 磁盘读/写速率（字节/秒，绘制时按最大值归一化）
        History::PushSmooth(hist_.disk_read_hist, (float)ov_.disk_read_bs);
        History::PushSmooth(hist_.disk_write_hist, (float)ov_.disk_write_bs);
        // 内存占用率（内存构成卡片直接用 ov_ 的当前值，不需要历史曲线）
        History::PushSmooth(hist_.mem_hist, (float)ov_.mem_percent);
        // 累计采样次数 +1：竖线网格随每次采样往左推进一个数据点宽度
        ++hist_.sample_total;
    }
    proc_timer_ += dt;
    if (proc_timer_ >= settings_page_.proc_interval)
    {
        proc_timer_ = 0;
        repaint = true;
        sampler_.SampleProcs(procs_);
        ApplySort();
        // 选中的进程若已退出/被结束则清除选中（用 PID 判断，避免索引错位）
        if (sel_pid_ >= 0)
        {
            bool found = false;
            for (auto& p : procs_)
                if (p.pid == sel_pid_)
                {
                    found = true;
                    break;
                }
            if (!found)
            {
                sel_pid_ = -1;
                processes_page_.sel_row = -1;
            }
        }
    }
    return repaint;
}

// 每帧更新：只做跨帧的事，点击类交互已在绘制时处理
bool TaskManager::Update(float mx, float my, bool mouse_down, bool mouse_pressed, double scroll_delta,
                         const input::KeyEvents& keys, float dt)
{
    bool repaint = ConsumeAsyncEvents();
    UpdateWindowDrag(mx, my, mouse_down, mouse_pressed);
    UpdateEndProcess(dt);
    if (UpdateScroll(scroll_delta))
        repaint = true;
    if (UpdateNavAnimation(dt))
        repaint = true;
    if (UpdateRefresh(dt))
        repaint = true;
    // 自绘搜索框：先把本帧键盘事件落到文本/光标上，再推进光标闪烁
    // Self-drawn search box: apply this frame's keys, then tick the caret blink
    if (SearchBoxApplyKeys(keys, processes_page_.search_text, processes_page_.search_box))
        repaint = true;
    if (SearchBoxTick(processes_page_.search_box, dt))
        repaint = true;
    return repaint;
}

// 原生确认 sheet 回调（主线程）：根据用户选择继续结束进程流程
void TaskManager::EndConfirmDone(int choice, void* user)
{
    TaskManager* tm = static_cast<TaskManager*>(user);
    if (!tm)
        return;
    if (tm->end_stage_ == EndStage::Confirm)
    {
        if (choice == 1)
        {
            int err = 0;
            sys::TerminateProcess(tm->end_pid_, SIGTERM, &err);
            if (err == 0)
            {
                tm->pending_pid_ = tm->end_pid_;
                tm->pending_timer_ = 0;
            }
            else
            {
                tm->sel_pid_ = -1;
                tm->processes_page_.sel_row = -1;
            }
        }
        tm->end_pid_ = -1;
        tm->end_stage_ = EndStage::None;
    }
    else if (tm->end_stage_ == EndStage::ForceConfirm)
    {
        if (choice == 1)
            sys::TerminateProcess(tm->end_pid_, SIGKILL);
        tm->end_pid_ = -1;
        tm->pending_pid_ = -1;
        tm->sel_pid_ = -1;
        tm->processes_page_.sel_row = -1;
        tm->end_stage_ = EndStage::None;
    }
    // sheet 回调发生在绘制之外：选中状态可能已变（按钮的可用态要跟着变），主动补一帧
    tm->redraw_request_ = true;
}

// 结束进程按钮（自绘）点击：进程页且已选中进程、无进行中流程时，弹出原生确认框
void TaskManager::OnEndButtonClicked()
{
    if (page_ != Page::Processes)
        return;
    if (end_stage_ != EndStage::None)
        return;
    if (sel_pid_ < 0)
        return;
    std::string nm;
    for (auto& p : procs_)
        if (p.pid == sel_pid_)
        {
            nm = p.name;
            break;
        }
    end_pid_ = sel_pid_;
    end_msg_ = std::string(sys::Tr("确定要结束进程", "End process")) + " \"" + nm + "\" (" +
               std::to_string(sel_pid_) + ")?";
    end_stage_ = EndStage::Confirm;
    platform::ConfirmSheet(window_.NativeHandle(), sys::Tr("结束进程", "End process"), end_msg_.c_str(),
                           sys::Tr("结束", "End"), sys::Tr("取消", "Cancel"),
                           &TaskManager::EndConfirmDone, this);
}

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
