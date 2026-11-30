#include <algorithm>
#include <array>
#include <signal.h>
#include <unordered_set>
#include <utility>

#include "ui_internal.hpp"
#include "platform.hpp"

using sys::Tr;

vk_window_lib::WindowBackdropOptions LiquidGlassBackdrop()
{
    return {.material = vk_window_lib::BackdropMaterial::Glass, .corner_radius = kWindowCornerRadius};
}

TaskManager::TaskManager(Window& window) : window_(window), os_version_(sys::OsVersion())
{
    sys::SampleCpuInfo(cpu_);
    sys::SampleGpuInfo(gpu_);
    sampler_.SampleOverview(ov_);
    sampler_.SampleProcs(procs_);
    ApplySort();
}

// Application lifecycle, event updates, and top-level window chrome.
bool TaskManager::Resize(vk_window_lib::Size size)
{
    if (size.width <= 0 || size.height <= 0 || (size.width == layout_size_.width && size.height == layout_size_.height)) return false;

    layout_.Compute(size.width, size.height);
    window_.SetTitlebarRegion({0.0f, 0.0f, layout_.top_search.x - 8.0f, kTitleBarH});
    layout_size_ = size;
    return true;
}

void TaskManager::SelectProcess(int index)
{
    if (index >= 0 && index < (int)procs_.size() && procs_[index].identity.IsValid()) selected_process_ = procs_[index].identity;

    else selected_process_ = {};
}

void TaskManager::UpdateEndProcess(float dt)
{
    if (!pending_process_.IsValid() || end_stage_ != EndStage::None) return;
    pending_timer_ += dt;
    if (pending_timer_ < settings_page_.end_wait) return;
    if (sys::ProcessExists(pending_process_))
    {
        end_process_ = pending_process_;
        std::string message = Tr("进程未退出，是否强制结束？", "The process did not exit. Force end?");
        end_msg_ = message + " (PID " + std::to_string(end_process_.pid) + ")";
        end_stage_ = EndStage::ForceConfirm;
        platform::ConfirmSheet(window_.GetNativeHandle(), Tr("强制结束", "Force end"), end_msg_.c_str(), Tr("强制结束", "Force end"),
                               Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
    }
    else
    {
        selected_process_ = {};
        redraw_request_ = true;
    }
    pending_process_ = {};
}

bool TaskManager::UpdateScroll(double scroll_delta)
{
    auto& st = processes_page_;
    if (page_ != Page::Processes || scroll_delta == 0 || st.list_view_h <= 0) return false;

    st.scroll -= (float)scroll_delta;
    st.scroll = std::clamp(st.scroll, 0.0f, std::max(0.0f, st.list_content_h - st.list_view_h));
    return true;
}

bool TaskManager::UpdateRefresh(float dt)
{
    bool repaint = false;
    refresh_timer_ += dt;
    if (refresh_timer_ >= settings_page_.perf_interval)
    {
        refresh_timer_ = 0;
        repaint = true;
        UpdatePerformanceHistory();
    }

    proc_timer_ += dt;
    if (proc_timer_ >= settings_page_.proc_interval)
    {
        proc_timer_ = 0;
        repaint = true;
        RefreshProcesses();
    }
    return repaint;
}

void TaskManager::UpdatePerformanceHistory()
{
    sampler_.SampleOverview(ov_);

    std::vector<double> cores;
    if (sampler_.SampleCores(cores))
    {
        if (hist_.core_hist.size() != cores.size())
        {
            hist_.core_hist.clear();
            hist_.core_hist.resize(cores.size());
        }

        double total_utilization = 0.0;
        for (size_t index = 0; index < cores.size(); ++index)
        {
            History::PushSmooth(hist_.core_hist[index], static_cast<float>(cores[index]));
            total_utilization += cores[index];
        }

        float average_utilization = 0.0f;
        if (!cores.empty()) average_utilization = static_cast<float>(total_utilization / static_cast<double>(cores.size()));

        History::PushSmooth(hist_.cpu_hist, average_utilization);
    }

    const double gpu_utilization = sys::SampleGpuUtilization();
    if (gpu_utilization >= 0.0) hist_.gpu_util = static_cast<float>(gpu_utilization);

    History::PushSmooth(hist_.gpu_hist, hist_.gpu_util);
    History::PushSmooth(hist_.disk_read_hist, static_cast<float>(ov_.disk_read_bs));
    History::PushSmooth(hist_.disk_write_hist, static_cast<float>(ov_.disk_write_bs));
    History::PushSmooth(hist_.mem_hist, static_cast<float>(ov_.mem_percent));
}

void TaskManager::RefreshProcesses()
{
    if (sampler_.SampleProcs(procs_) && !app_icons_.empty())
    {
        std::unordered_set<int> active_pids;
        active_pids.reserve(procs_.size());
        for (const auto& process : procs_)
        {
            active_pids.insert(process.identity.pid);
        }
        std::erase_if(app_icons_, [&](const auto& entry) { return !active_pids.contains(entry.first); });
    }

    ApplySort();

    if (selected_process_.IsValid() &&
        std::none_of(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& process) { return process.identity == selected_process_; }))
    {
        selected_process_ = {};
    }
}

bool TaskManager::Update(double scroll_delta, const input::KeyEvents& keys, float dt)
{
    bool repaint = redraw_request_;
    redraw_request_ = false;
    UpdateEndProcess(dt);
    repaint |= UpdateScroll(scroll_delta);
    repaint |= UpdateRefresh(dt);
    if (SearchBoxApplyKeys(keys, processes_page_.search_text, processes_page_.search_box))
    {
        if (!keys.typed.empty() || keys.backspace || keys.del || keys.escape) processes_page_.scroll = 0.0f;

        repaint = true;
    }
    repaint |= SearchBoxTick(processes_page_.search_box, dt);
    return repaint;
}

void TaskManager::EndConfirmDone(int choice, void* user)
{
    auto* tm = static_cast<TaskManager*>(user);
    if (!tm) return;
    if (tm->end_stage_ == EndStage::Confirm && choice == 1)
    {
        int err = 0;
        if (sys::TerminateProcess(tm->end_process_, SIGTERM, &err) == 0)
        {
            tm->pending_process_ = tm->end_process_;
            tm->pending_timer_ = 0;
        }
        else
        {
            tm->selected_process_ = {};
        }
    }
    else if (tm->end_stage_ == EndStage::ForceConfirm)
    {
        if (choice == 1) sys::TerminateProcess(tm->end_process_, SIGKILL);
        tm->pending_process_ = {};
        tm->selected_process_ = {};
    }
    tm->end_process_ = {};
    tm->end_stage_ = EndStage::None;

    tm->redraw_request_ = true;
}

void TaskManager::OnEndButtonClicked()
{
    if (page_ != Page::Processes || end_stage_ != EndStage::None || !selected_process_.IsValid()) return;
    std::string name;
    for (const auto& p : procs_)
    {
        if (p.identity != selected_process_) continue;

        name = p.name;
        break;
    }
    end_process_ = selected_process_;
    end_msg_ = std::string(Tr("确定要结束进程", "End process")) + " \"" + name + "\" (" + std::to_string(end_process_.pid) + ")?";
    end_stage_ = EndStage::Confirm;
    platform::ConfirmSheet(window_.GetNativeHandle(), Tr("结束进程", "End process"), end_msg_.c_str(), Tr("结束", "End"),
                           Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
}

bool TaskManager::DrawFrame(UiFrame ui)
{
    if (!window_.IsPresentable() || layout_size_.width <= 0 || layout_size_.height <= 0) return false;

    const Palette* theme = &kLightTheme;

    if (sys::SystemDarkMode()) theme = &kDarkTheme;

    Frame frame(window_, *theme);
    bool clicked = false;
    if (ui.pressed)
    {
        const bool search_clicked = DrawContents(frame, ui);
        clicked = ui.clicked;
        if (processes_page_.search_box.focused && !search_clicked)
        {
            processes_page_.search_box.focused = false;
            redraw_request_ = true;
        }
    }

    // Prepare resources using the same UI state and hover position that will be drawn.
    UiFrame paint{ui.mx, ui.my};
    frame.Prepare();
    DrawContents(frame, paint);

    if (paint.hover_id != last_hover_id_ || clicked)
    {
        last_hover_id_ = paint.hover_id;
        redraw_request_ = true;
    }

    Color background = theme->shell;

    if (HasLiquidGlass()) background = theme->glass_shell;

    if (!frame.BeginDrawing(background)) return false;

    try
    {
        UiFrame drawing{ui.mx, ui.my};
        DrawContents(frame, drawing);
    }
    catch (...)
    {
        window_.CancelDrawing();
        throw;
    }
    window_.Present();
    return true;
}

bool TaskManager::DrawContents(Frame& r, UiFrame& ui)
{
    DrawTitleBar(r);
    DrawNavigation(r, ui);
    r.DrawRoundedRect(layout_.content, kPageCornerRadius, r.palette.page, r.palette.border, 1.0f);
    bool search_clicked = false;
    switch (page_)
    {
    case Page::Overview: overview_panel_.Draw(r, ui); break;
    case Page::Processes:

        search_clicked = DrawSearchField(r, ui);
        DrawPageTitle(r, layout_.content, "进程", "Processes");
        DrawEndButton(r, ui);
        processes_panel_.Draw(r, ui);
        break;

    case Page::Settings: settings_panel_.Draw(r, ui); break;
    case Page::About: about_panel_.Draw(r, ui); break;
    }
    return search_clicked;
}

void TaskManager::DrawTitleBar(Frame& r)
{
    const RectF& title = layout_.top_title;
    const float x = title.x;
    const float y = title.GetCenterY() - 9.0f;
    r.DrawRoundedRect({x, y, 18, 18}, 5, r.palette.accent);
    r.DrawLine({x + 3, y + 12}, {x + 7, y + 8}, r.palette.on_accent, 1.4f);
    r.DrawLine({x + 7, y + 8}, {x + 11, y + 11}, r.palette.on_accent, 1.4f);
    r.DrawLine({x + 11, y + 11}, {x + 15, y + 5}, r.palette.on_accent, 1.4f);
    DrawTextInRect(r, {x + 27, title.y, title.w - 27, title.h}, Tr("猫头鹰监看器", "Owl Monitor"), 14, r.palette.text);
}

void TaskManager::DrawNavigation(Frame& r, UiFrame& ui)
{
    constexpr std::array<Page, kNavCount> pages{Page::Overview, Page::Processes, Page::Settings, Page::About};
    const size_t settings_index = static_cast<size_t>(Page::Settings);
    const float footer_y = layout_.nav[settings_index].y - 9.0f;
    r.DrawLine({14, footer_y}, {layout_.content.x - 14, footer_y}, r.palette.border, 1.0f);

    std::array<UiHit, kNavCount> hits;
    for (size_t index = 0; index < pages.size(); ++index)
    {
        hits[index] = UiTest(ui, layout_.nav[index]);

        if (hits[index].click) page_ = pages[index];
    }

    for (size_t index = 0; index < pages.size(); ++index)
    {
        const Page page = pages[index];
        const RectF& item = layout_.nav[index];
        const bool active = page_ == page;
        Color ink = r.palette.secondary;
        if (active)
        {
            ink = r.palette.accent;
            r.DrawRoundedRect(item, 7, r.palette.selected);
            r.DrawRoundedRect({item.x + 1, item.GetCenterY() - 9, 3, 18}, 1.5f, ink);
        }
        else if (hits[index].hover) r.DrawRoundedRect(item, 7, r.palette.hover);

        float x = item.x + 23;
        const float y = item.GetCenterY();

        if (layout_.compact_nav) x = item.GetCenterX();

        switch (page)
        {
        case Page::Overview:

            r.DrawRoundedOutline({x - 8, y - 7, 16, 14}, 3, ink, 1.35f);
            r.DrawLine({x - 5, y + 3}, {x - 2, y}, ink, 1.35f);
            r.DrawLine({x - 2, y}, {x + 1, y + 2}, ink, 1.35f);
            r.DrawLine({x + 1, y + 2}, {x + 5, y - 3}, ink, 1.35f);
            break;

        case Page::Processes:

            for (float dy : {-5.0f, 0.0f, 5.0f})
            {
                r.DrawCircle({x - 6, y + dy}, 1, ink);
                r.DrawLine({x - 2, y + dy}, {x + 7, y + dy}, ink, 1.35f);
            }
            break;

        case Page::Settings:

            r.DrawLine({x - 7, y - 5}, {x + 7, y - 5}, ink, 1.35f);
            r.DrawLine({x - 7, y + 5}, {x + 7, y + 5}, ink, 1.35f);
            r.DrawLine({x - 2, y - 8}, {x - 2, y - 2}, ink, 1.65f);
            r.DrawLine({x + 3, y + 2}, {x + 3, y + 8}, ink, 1.65f);
            break;

        case Page::About:

            r.DrawCircleOutline({x, y}, 7, ink, 1.35f);
            r.DrawCircle({x, y - 3}, 0.9f, ink);
            r.DrawLine({x, y}, {x, y + 3}, ink, 1.35f);
            break;
        }

        if (!layout_.compact_nav)
        {
            DrawTextInRect(r, {item.x + 43, item.y, item.w - 43, item.h}, Tr(kNavLabelsZh[index], kNavLabelsEn[index]), 14, ink);
        }
    }
}

bool TaskManager::DrawSearchField(Frame& r, UiFrame& ui)
{
    auto& st = processes_page_;
    return DrawSearchBox(r, ui, layout_.top_search, st.search_text, Tr("搜索名称或 PID", "Search by name or PID"), st.search_box);
}

void TaskManager::DrawEndButton(Frame& r, UiFrame& ui)
{
    const RectF& button = layout_.end_button;
    const bool enabled = selected_process_.IsValid() && end_stage_ == EndStage::None;
    UiHit hit{};

    if (enabled) hit = UiTest(ui, button);

    Color fill = r.palette.card;
    Color ink = r.palette.text;

    if (!enabled) ink = WithAlpha(r.palette.muted, 0.60f);

    if (hit.hover) fill = r.palette.header;

    r.DrawRoundedRect(button, 6, fill, r.palette.border, 1);
    const float x = button.x + 19;
    const float y = button.GetCenterY();
    r.DrawCircleOutline({x, y}, 6.0f, ink, 1.2f);
    r.DrawLine({x - 2.2f, y - 2.2f}, {x + 2.2f, y + 2.2f}, ink, 1.2f);
    r.DrawLine({x - 2.2f, y + 2.2f}, {x + 2.2f, y - 2.2f}, ink, 1.2f);
    DrawTextInRect(r, {button.x + 33, button.y, button.w - 37, button.h}, Tr("结束进程", "End process"), 13, ink);

    if (hit.click) OnEndButtonClicked();
}

bool TaskManager::HasLiquidGlass() const
{
    return window_.GetBackdrop().material == vk_window_lib::BackdropMaterial::Glass;
}

void TaskManager::SetLiquidGlass(bool enabled)
{
    if (enabled == HasLiquidGlass()) return;

    vk_window_lib::WindowBackdropOptions backdrop;

    if (enabled) backdrop = LiquidGlassBackdrop();

    window_.SetBackdrop(backdrop);
    redraw_request_ = true;
}

vk_window_lib::WindowOptions CreateWindowOptions()
{
    const RectF area = vk_window_lib::Application::GetPrimaryWorkArea();

    vk_window_lib::WindowOptions options;
    options.size_limits = {.min_width = 800, .min_height = 600};
    options.width = std::clamp((int)(area.w - 80.0f), options.size_limits.min_width, 1160);
    options.height = std::clamp((int)(area.h - 80.0f), options.size_limits.min_height, 760);
    options.title = Tr("猫头鹰监看器", "Owl Monitor");
    options.position = vk_window_lib::Point{area.GetCenterX() - options.width * 0.5f, area.GetCenterY() - options.height * 0.5f};
    options.visible = false;
    options.backdrop = LiquidGlassBackdrop();
    options.font.font_config = {.atlas_size = 2048, .max_size_caches = 16};
    options.font.font_initialization = vk_window_lib::FontInitialization::Eager;
    return options;
}
