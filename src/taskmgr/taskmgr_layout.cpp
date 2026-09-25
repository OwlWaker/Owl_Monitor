// 生命周期 / 每帧更新 / 进程页动作。输入部分很薄：点击类交互都已随绘制就地处理
// （见 widgets.hpp），这里只负责跨帧的事情——窗口拖动、滚轮、结束进程流程、数据刷新。
// Lifecycle, per-frame update and process-page actions. Clicks are handled while
// drawing; this file only owns state that spans frames.
#include "taskmgr/taskmgr.hpp"
#include "taskmgr/taskmgr_internal.hpp"
#include "platform/platform.hpp"
#include "types/anim.hpp"

#include <algorithm>
#include <cmath>
#include <signal.h>
#include <string>

namespace {
// 导航选中滑块的平滑速度（时间常数的倒数）
constexpr float kNavSpeed = 14.0f;
// 滚轮一格滚动的像素数
constexpr float kWheelStep = 50.0f;
}

bool TaskManager::init() {
    const bool ok = sampler_.init();
    // 一次性读取 CPU / GPU 硬件信息（核心、缓存、架构等）
    sys::sample_cpu_info(cpu_);
    sys::sample_gpu_info(gpu_);
    // 立即采样一次，让首屏就有进程列表与总体数据（不必等第一个刷新周期）
    sampler_.sample_overview(ov_);
    sampler_.sample_procs(procs_);
    apply_sort();
    return ok;
}

void TaskManager::resize(float width, float height) {
    w_ = width; h_ = height;
    layout();
}

// 布局：由 UiLayout 计算各区域矩形（顶部导航栏 + 内容区 + 性能页分区）
void TaskManager::layout() { layout_.compute(w_, h_); }

// 按当前排序列/方向排序；排序后按选中 PID 重新定位行索引，保证高亮与结束目标一致
void TaskManager::apply_sort() {
    auto& st = processes_page_;
    std::sort(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& a, const sys::ProcInfo& b) {
        int cmp = 0;
        switch (st.sort_col) {
            case 0: case 2: cmp = a.name.compare(b.name); break;
            case 1: cmp = (a.pid < b.pid) ? -1 : (a.pid > b.pid ? 1 : 0); break;
            case 3: cmp = (a.cpu_percent < b.cpu_percent) ? -1 : (a.cpu_percent > b.cpu_percent ? 1 : 0); break;
            case 4: cmp = (a.mem_bytes < b.mem_bytes) ? -1 : (a.mem_bytes > b.mem_bytes ? 1 : 0); break;
            case 5: { const double da = a.disk_read_bs + a.disk_write_bs, db = b.disk_read_bs + b.disk_write_bs; cmp = (da < db) ? -1 : (da > db ? 1 : 0); break; }
        }
        return st.sort_asc ? (cmp < 0) : (cmp > 0);
    });
    if (sel_pid_ >= 0) {
        st.sel_row = -1;
        for (size_t i = 0; i < procs_.size(); ++i)
            if (procs_[i].pid == sel_pid_) { st.sel_row = (int)i; break; }
    }
}

// 选中进程（进程页在绘制时按点击调用）：行索引与 PID 一起更新
void TaskManager::select_process(int index) {
    if (index < 0 || index >= (int)procs_.size()) return;
    processes_page_.sel_row = index;
    sel_pid_ = procs_[index].pid;
}

// 原生搜索输入框文本变化入口：更新关键字并标记需要重绘
void TaskManager::set_search_text(const char* text) {
    const std::string s = text ? text : "";
    if (s != processes_page_.search_text) {
        processes_page_.search_text = s;
        processes_page_.search_changed = true;
    }
}

// ————————————————— 每帧更新的各步骤 —————————————————

// 异步事件：搜索文本变化（原生输入框）、工具启动结果（子进程）、悬停变化（绘制时记账）
bool TaskManager::consume_async_events() {
    bool repaint = false;
    if (processes_page_.search_changed) {
        processes_page_.search_changed = false;
        repaint = true;
    }
    if (redraw_request_) {
        redraw_request_ = false;
        repaint = true;
    }
    if (tool_result_ && tool_result_->finished.load()) {
        std::string error;
        {
            std::lock_guard<std::mutex> lock(tool_result_->mutex);
            error = tool_result_->error;
        }
        tool_status_ = error.empty()
            ? std::string(sys::tr("已让 iTerm 新建窗口执行 123", "Asked iTerm to run 123 in a new window"))
            : std::string(sys::tr("启动失败：", "Failed: ")) + error;
        tool_result_.reset();
        repaint = true;
    }
    return repaint;
}

// 顶部栏按住并移动超过阈值即拖动窗口（系统原生拖动，无标题栏也能拖）
void TaskManager::update_window_drag(float mx, float my, bool mouse_down, bool mouse_pressed) {
    if (mouse_pressed) { press_mx_ = mx; press_my_ = my; dragging_win_ = false; }
    if (mouse_down && !dragging_win_ && hit(layout_.sidebar, mx, my) &&
        (std::fabs(mx - press_mx_) > 3.0f || std::fabs(my - press_my_) > 3.0f)) {
        dragging_win_ = true;
        platform_drag_window(mx, my);
    }
}

// 结束进程：轮询已发 SIGTERM 的进程；超过设置页的等待时间仍存活则弹出"强制结束"确认
// （确认框由平台层以原生 NSAlert 异步弹出，结果经 end_confirm_done 回调）
void TaskManager::update_end_process(float dt) {
    if (pending_pid_ < 0 || end_stage_ != EndStage::None) return;
    pending_timer_ += dt;
    if (pending_timer_ < settings_page_.end_wait) return;
    if (sys::process_exists(pending_pid_)) {
        end_pid_ = pending_pid_;
        end_msg_ = std::string(sys::tr("进程未退出，是否强制结束？", "The process did not exit. Force end?")) +
                   " (PID " + std::to_string(end_pid_) + ")?";
        end_stage_ = EndStage::ForceConfirm;
        platform_confirm_sheet(
            sys::tr("强制结束", "Force end"), end_msg_.c_str(),
            sys::tr("强制结束", "Force end"), sys::tr("取消", "Cancel"),
            &TaskManager::end_confirm_done, this);
        pending_pid_ = -1;
    } else {
        sel_pid_ = -1; processes_page_.sel_row = -1;
        pending_pid_ = -1;
    }
}

// 进程列表滚轮：按内容高度钳制。内容高度与可视高度由面板绘制时记录，
// 这里不再重复计算过滤与几何。
bool TaskManager::update_scroll(double scroll_delta) {
    auto& st = processes_page_;
    if (page_ != Page::Processes || scroll_delta == 0 || st.list_view_h <= 0) return false;
    st.scroll -= (float)scroll_delta * kWheelStep;
    const float max_scroll = std::max(0.0f, st.list_content_h + 2 - st.list_view_h);
    st.scroll = ui::clamp(st.scroll, 0.0f, max_scroll);
    return true;
}

// 导航选中白色滑块：指数平滑趋向当前页面序号（返回动画是否仍在进行）
bool TaskManager::update_nav_animation(float dt) {
    const float target = (float)page_index(page_);
    nav_anim_ = ui::approach(nav_anim_, target, kNavSpeed, dt);
    if (std::fabs(nav_anim_ - target) < 0.001f) {
        nav_anim_ = target;
        return false;
    }
    return true;
}

// 低频刷新：性能页/总体/历史按设置页的间隔；进程列表同理（默认 1 秒 / 2 秒）
bool TaskManager::update_refresh(float dt) {
    bool repaint = false;
    refresh_timer_ += dt;
    if (refresh_timer_ >= settings_page_.perf_interval) {
        refresh_timer_ = 0;
        repaint = true;
        sampler_.sample_overview(ov_);
        // 每核使用率推入历史（平滑；逻辑核数变化时重建缓冲）
        std::vector<double> cores;
        if (sampler_.sample_cores(cores)) {
            if (hist_.core_hist.size() != cores.size()) {
                hist_.core_hist.clear();
                hist_.core_hist.resize(cores.size());
            }
            // 总体 CPU 使用率 = 所有逻辑核平均（单独推入一条历史用于大曲线）
            double cpu_sum = 0;
            for (size_t i = 0; i < cores.size(); ++i) { History::push_smooth(hist_.core_hist[i], (float)cores[i]); cpu_sum += cores[i]; }
            History::push_smooth(hist_.cpu_hist, (float)(cores.empty() ? 0.0 : cpu_sum / (double)cores.size()));
        }
        // GPU 总体使用率（获取失败则沿用上次值）
        const double gu = sys::sample_gpu_utilization();
        if (gu >= 0) hist_.gpu_util = (float)gu;
        History::push_smooth(hist_.gpu_hist, hist_.gpu_util);
        // 磁盘读/写速率（字节/秒，绘制时按最大值归一化）
        History::push_smooth(hist_.disk_read_hist, (float)ov_.disk_read_bs);
        History::push_smooth(hist_.disk_write_hist, (float)ov_.disk_write_bs);
        // 内存占用率与细分（活跃/非活跃/固定/压缩）
        History::push_smooth(hist_.mem_hist, (float)ov_.mem_percent);
        const float mt = (float)std::max(1.0, ov_.mem_total);
        History::push_smooth(hist_.mem_app_hist,        (float)(ov_.mem_app / mt * 100.0));
        History::push_smooth(hist_.mem_wired_hist,      (float)(ov_.mem_wired / mt * 100.0));
        History::push_smooth(hist_.mem_compressed_hist, (float)(ov_.mem_compressed / mt * 100.0));
        History::push_smooth(hist_.mem_cached_hist,     (float)(ov_.mem_cached / mt * 100.0));
        // 累计采样次数 +1：竖线网格随每次采样往左推进一个数据点宽度
        ++hist_.sample_total;
    }
    proc_timer_ += dt;
    if (proc_timer_ >= settings_page_.proc_interval) {
        proc_timer_ = 0;
        repaint = true;
        sampler_.sample_procs(procs_);
        apply_sort();
        // 选中的进程若已退出/被结束则清除选中（用 PID 判断，避免索引错位）
        if (sel_pid_ >= 0) {
            bool found = false;
            for (auto& p : procs_) if (p.pid == sel_pid_) { found = true; break; }
            if (!found) { sel_pid_ = -1; processes_page_.sel_row = -1; }
        }
    }
    return repaint;
}

// 每帧更新：只做跨帧的事，点击类交互已在绘制时处理
bool TaskManager::update(float mx, float my, bool mouse_down, bool mouse_pressed,
                         double scroll_delta, float dt) {
    bool repaint = consume_async_events();
    update_window_drag(mx, my, mouse_down, mouse_pressed);
    update_end_process(dt);
    if (update_scroll(scroll_delta)) repaint = true;
    if (update_nav_animation(dt)) repaint = true;
    if (update_refresh(dt)) repaint = true;
    return repaint;
}

// 原生确认 sheet 回调（主线程）：根据用户选择继续结束进程流程
void TaskManager::end_confirm_done(int choice, void* user) {
    TaskManager* tm = static_cast<TaskManager*>(user);
    if (!tm) return;
    if (tm->end_stage_ == EndStage::Confirm) {
        if (choice == 1) {
            int err = 0;
            sys::terminate_process(tm->end_pid_, SIGTERM, &err);
            if (err == 0) { tm->pending_pid_ = tm->end_pid_; tm->pending_timer_ = 0; }
            else { tm->sel_pid_ = -1; tm->processes_page_.sel_row = -1; }
        }
        tm->end_pid_ = -1;
        tm->end_stage_ = EndStage::None;
    } else if (tm->end_stage_ == EndStage::ForceConfirm) {
        if (choice == 1) sys::terminate_process(tm->end_pid_, SIGKILL);
        tm->end_pid_ = -1;
        tm->pending_pid_ = -1;
        tm->sel_pid_ = -1; tm->processes_page_.sel_row = -1;
        tm->end_stage_ = EndStage::None;
    }
}

// 原生结束进程按钮点击：进程页且已选中进程、无进行中流程时，弹出原生确认框
void TaskManager::on_end_button_clicked() {
    if (page_ != Page::Processes) return;
    if (end_stage_ != EndStage::None) return;
    if (sel_pid_ < 0) return;
    std::string nm;
    for (auto& p : procs_) if (p.pid == sel_pid_) { nm = p.name; break; }
    end_pid_ = sel_pid_;
    end_msg_ = std::string(sys::tr("确定要结束进程", "End process")) + " \"" + nm + "\" (" + std::to_string(sel_pid_) + ")?";
    end_stage_ = EndStage::Confirm;
    platform_confirm_sheet(
        sys::tr("结束进程", "End process"), end_msg_.c_str(),
        sys::tr("结束", "End"), sys::tr("取消", "Cancel"),
        &TaskManager::end_confirm_done, this);
}
