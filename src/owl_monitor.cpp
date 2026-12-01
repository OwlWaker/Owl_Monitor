#include <algorithm>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

#include "ui_internal.hpp"

static vk_window_lib::WindowBackdropOptions LiquidGlassBackdrop()
{
    return {.material = vk_window_lib::BackdropMaterial::Glass, .corner_radius = kWindowCornerRadius};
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

TaskManager::TaskManager(Window& window) : window_(window), os_version_(OsVersion()), dark_mode_(SystemDarkMode())
{
    SampleCpuInfo(cpu_);
    SampleGpuInfo(gpu_);
    sampler_.SampleOverview(ov_);
    const double now = vk_window_lib::Application::Now();
    performance_deadline_ = now + settings_page_.perf_interval;
    process_deadline_ = now + ProcessRefreshInterval();
}

// Application lifecycle, event updates, and top-level window chrome.
bool TaskManager::Resize(vk_window_lib::Size size)
{
    if (size.width <= 0 || size.height <= 0 || (size.width == layout_size_.width && size.height == layout_size_.height)) return false;

    layout_.Compute(size.width, size.height);
    window_.SetTitlebarRegion({0.0f, 0.0f, layout_.top_search.x - 8.0f, kTitleBarH});
    layout_size_ = size;
    ClampProcessScroll();
    RequestFullRedraw();
    return true;
}

void TaskManager::HandleEvent(const vk_window_lib::WindowEvent& event)
{
    using vk_window_lib::Application;
    using vk_window_lib::MouseButton;
    using vk_window_lib::WindowEventType;

    switch (event.type)
    {
    case WindowEventType::PointerMove: SetPointer(event.position); break;

    case WindowEventType::PointerEnter:
    case WindowEventType::FocusGained:

        if (window_.IsHovered()) SetPointer(window_.GetMousePosition());

        break;

    case WindowEventType::FocusLost:

        SetSearchFocus(false);
        SetPointer(std::nullopt);
        break;

    case WindowEventType::PointerLeave: SetPointer(std::nullopt); break;

    case WindowEventType::MousePress:

        SetPointer(event.position);

        if (event.button == MouseButton::Left) HandleClick(event.position, Application::Now());

        break;

    case WindowEventType::Scroll: UpdateScroll(ScrollDelta(event)); break;
    case WindowEventType::KeyPress:
    case WindowEventType::TextInput: HandleSearchKey(event); break;
    case WindowEventType::Resized: Resize(event.size); break;
    case WindowEventType::Refresh:
    case WindowEventType::FramebufferResized:
    case WindowEventType::ContentScaleChanged:
    case WindowEventType::Restored:
    case WindowEventType::Maximized:
    case WindowEventType::Unmaximized: RequestFullRedraw(); break;
    default: break;
    }
}

void TaskManager::Update(double now)
{
    ApplyEndStep(end_flow_.Tick(now, settings_page_.end_wait, &ProcessExists));

    if (TakeRefreshTick(now, settings_page_.perf_interval, performance_deadline_))
    {
        const double last_mem_total = ov_.mem_total;
        UpdatePerformanceHistory();

        if (page_ == Page::Overview || (page_ == Page::About && last_mem_total != ov_.mem_total)) Invalidate(layout_.content);
        if (page_ == Page::Processes) Invalidate(ProcessTotalRect());
    }

    const bool process_page_visible = page_ == Page::Processes && window_.IsPresentable();
    if (process_page_visible != process_page_visible_)
    {
        process_page_visible_ = process_page_visible;
        process_deadline_ = now;

        if (!process_page_visible_) process_deadline_ += ProcessRefreshInterval();
    }

    if (TakeRefreshTick(now, ProcessRefreshInterval(), process_deadline_)) RefreshProcesses();

    if (SearchBoxTick(processes_page_.search_box, now)) Invalidate(layout_.top_search);
}

bool TaskManager::DrawFrame()
{
    if (!window_.IsPresentable() || layout_size_.width <= 0 || layout_size_.height <= 0) return false;

    const bool dark = SystemDarkMode();
    if (dark != dark_mode_)
    {
        dark_mode_ = dark;
        RequestFullRedraw();
    }

    if (window_.NeedsPresentationRetry()) RequestFullRedraw();

    if (!full_redraw_request_ && !damage_) return true;

    const Palette* theme = &kLightTheme;

    if (dark_mode_) theme = &kDarkTheme;

    Color background = theme->shell;

    if (HasLiquidGlass()) background = theme->glass_shell;

    const auto present = [&](std::optional<RectF> region) {
        Frame frame(window_, *theme, region);

        if (page_ == Page::Processes && frame.Intersects(ProcessListRect())) PrepareProcessIcons(frame);

        DrawContents(frame);
        return frame.Present(background);
    };

    bool submitted = false;

    if (full_redraw_request_)
    {
        submitted = present(std::nullopt);
    }
    else
    {
        submitted = present(damage_);

        if (!submitted && !window_.NeedsPresentationRetry()) submitted = present(std::nullopt);
    }

    if (!submitted || window_.NeedsPresentationRetry())
    {
        RequestFullRedraw();
        return false;
    }

    full_redraw_request_ = false;
    damage_.reset();
    return true;
}

double TaskManager::NextDeadline() const
{
    double deadline = std::min(performance_deadline_, process_deadline_);
    const auto end_check = end_flow_.Deadline(settings_page_.end_wait);

    if (end_check) deadline = std::min(deadline, *end_check);

    if (processes_page_.search_box.focused) deadline = std::min(deadline, processes_page_.search_box.blink_deadline);

    return deadline;
}

// Input dispatch and control state.
void TaskManager::SetPointer(std::optional<vk_window_lib::Point> point)
{
    Hit previous;
    Hit current;

    if (pointer_) previous = HitTest(*pointer_);

    pointer_ = point;

    if (pointer_) current = HitTest(*pointer_);

    if (previous.action == current.action && previous.index == current.index) return;

    if (previous.action != Action::Search) Invalidate(previous.bounds);

    if (current.action != Action::Search) Invalidate(current.bounds);
}

TaskManager::Hit TaskManager::HitTest(vk_window_lib::Point point) const
{
    for (std::size_t index = 0; index < kNavCount; ++index)
    {
        const RectF item = layout_.nav[index];

        if (item.Contains(point.x, point.y)) return {Action::Navigate, item, index};
    }

    switch (page_)
    {
    case Page::Overview: return HitOverview(point);
    case Page::Settings: return HitSettings(point);
    case Page::About: return HitAbout(point);
    case Page::Processes:

        if (layout_.top_search.Contains(point.x, point.y)) return {Action::Search, layout_.top_search};

        if (CanEndProcess() && layout_.end_button.Contains(point.x, point.y)) return {Action::EndProcess, layout_.end_button};

        return HitProcesses(point);
    }
    return {};
}

bool TaskManager::IsHovered(RectF rect) const
{
    return pointer_ && rect.Contains(pointer_->x, pointer_->y);
}

void TaskManager::HandleClick(vk_window_lib::Point point, double now)
{
    const Hit hit = HitTest(point);
    SetSearchFocus(hit.action == Action::Search, now);

    switch (hit.action)
    {
    case Action::None:
    case Action::Search: break;

    case Action::Navigate:
    {

        const Page next = static_cast<Page>(hit.index);

        if (next == page_) break;

        Invalidate(layout_.nav[static_cast<std::size_t>(page_)]);
        Invalidate(hit.bounds);
        Invalidate(layout_.content);
        Invalidate(layout_.top_search);
        page_ = next;
        break;

    }
    case Action::EndProcess: ApplyEndStep(end_flow_.Begin(selected_process_)); break;

    case Action::SelectDevice:
    {

        const Device next = static_cast<Device>(hit.index);

        if (next == overview_dev_) break;

        overview_dev_ = next;
        Invalidate(layout_.content);
        break;

    }
    case Action::SortProcesses:
    case Action::ToggleProcessGroup:
    case Action::SelectProcess: ActivateProcessControl(hit); break;
    case Action::SetPerformanceInterval:
    case Action::SetProcessInterval:
    case Action::SetEndWait:
    case Action::ToggleGlass:
    case Action::ResetSettings: ActivateSettingsControl(hit, now); break;
    case Action::OpenProject: OpenProject(); break;
    }
}

void TaskManager::SetSearchFocus(bool focused, double now)
{
    auto& state = processes_page_.search_box;

    if (!focused && !state.focused) return;

    state.focused = focused;
    if (focused)
    {
        state.caret = static_cast<int>(processes_page_.search_text.size());
        state.caret_on = true;
        state.blink_deadline = now + kCaretBlinkPeriod;
    }
    Invalidate(layout_.top_search);
}

void TaskManager::HandleSearchKey(const vk_window_lib::WindowEvent& event)
{
    auto& page = processes_page_;

    if (!page.search_box.focused) return;

    const auto key = GetEditEvent(event);

    if (!key) return;

    const SearchBoxEdit edit = SearchBoxApplyKey(*key, page.search_text, page.search_box, vk_window_lib::Application::Now());
    if (edit.text_changed)
    {
        page.scroll = 0.0f;
        RebuildProcessTable();
        Invalidate(layout_.process_table);
    }

    if (edit.redraw) Invalidate(layout_.top_search);
}

// Scheduled system sampling.
bool TakeRefreshTick(double now, double interval, double& deadline)
{
    if (now < deadline) return false;

    deadline = now + interval;
    return true;
}

void TaskManager::UpdatePerformanceHistory()
{
    const double sample_time = SampleClockSeconds();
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
            History::PushSmooth(hist_.core_hist[index], {sample_time, static_cast<float>(cores[index])});
            total_utilization += cores[index];
        }

        float average_utilization = 0.0f;
        if (!cores.empty()) average_utilization = static_cast<float>(total_utilization / static_cast<double>(cores.size()));

        History::PushSmooth(hist_.cpu_hist, {sample_time, average_utilization});
    }

    const double gpu_utilization = SampleGpuUtilization();
    hist_.gpu_util_available = gpu_utilization >= 0.0;
    if (hist_.gpu_util_available)
    {
        hist_.gpu_util = static_cast<float>(gpu_utilization);
        History::PushSmooth(hist_.gpu_hist, {sample_time, hist_.gpu_util});
    }
    History::PushSmooth(hist_.disk_read_hist, {sample_time, static_cast<float>(ov_.disk_read_bs)});
    History::PushSmooth(hist_.disk_write_hist, {sample_time, static_cast<float>(ov_.disk_write_bs)});
    History::PushSmooth(hist_.mem_hist, {sample_time, static_cast<float>(ov_.mem_percent)});
}

double TaskManager::ProcessRefreshInterval() const
{
    constexpr double kInactiveProcessIntervalMultiplier = 5.0;

    if (process_page_visible_) return settings_page_.proc_interval;

    return kInactiveProcessIntervalMultiplier * settings_page_.proc_interval;
}

void TaskManager::RefreshProcesses()
{
    if (!sampler_.SampleProcs(procs_)) return;

    if (!app_icons_.empty())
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

    if (selected_process_.IsValid() && !ContainsProcessIdentity(procs_, selected_process_))
    {
        selected_process_ = {};

        if (page_ == Page::Processes) Invalidate(layout_.end_button);
    }

    if (page_ == Page::Processes) Invalidate(layout_.process_table);
}

// Redraw tracking and window chrome.
void TaskManager::RequestFullRedraw()
{
    full_redraw_request_ = true;
    damage_.reset();
}

void TaskManager::Invalidate(RectF rect)
{
    if (full_redraw_request_ || rect.w <= 0.0f || rect.h <= 0.0f) return;

    const float margin = kRedrawMargin;
    const RectF expanded{rect.x - margin, rect.y - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin};
    ExpandDamage(damage_, IntersectRects(expanded, RectF::FromSize(layout_size_.width, layout_size_.height)));
}

void TaskManager::DrawContents(Frame& r) const
{
    if (r.Intersects(layout_.top_title)) DrawTitleBar(r);

    DrawNavigation(r);

    if (page_ == Page::Processes && r.Intersects(layout_.top_search))
    {
        const auto& processes = processes_page_;
        DrawSearchBox(r, layout_.top_search, processes.search_text, Tr("搜索名称或 PID", "Search by name or PID"), processes.search_box);
    }

    if (!r.Intersects(layout_.content)) return;

    r.DrawRoundedRect(layout_.content, kPageCornerRadius, r.palette.page, r.palette.border, 1.0f);
    switch (page_)
    {
    case Page::Overview: DrawOverview(r); break;
    case Page::Processes:

        DrawPageTitle(r, layout_.content, "进程", "Processes");

        if (r.Intersects(layout_.end_button)) DrawEndButton(r);

        if (r.Intersects(layout_.process_table)) DrawProcesses(r);

        break;

    case Page::Settings: DrawSettings(r); break;
    case Page::About: DrawAbout(r); break;
    }
}

void TaskManager::DrawTitleBar(Frame& r) const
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

void TaskManager::DrawNavigation(Frame& r) const
{
    const size_t settings_index = static_cast<size_t>(Page::Settings);
    const float footer_y = layout_.nav[settings_index].y - 9.0f;
    r.DrawLine({14, footer_y}, {layout_.content.x - 14, footer_y}, r.palette.border, 1.0f);

    for (size_t index = 0; index < kNavCount; ++index)
    {
        const RectF& item = layout_.nav[index];

        if (!r.Intersects(item)) continue;

        const Page page = static_cast<Page>(index);
        const bool active = page_ == page;
        Color ink = r.palette.secondary;
        if (active)
        {
            ink = r.palette.accent;
            r.DrawRoundedRect(item, 7, r.palette.selected);
            r.DrawRoundedRect({item.x + 1, item.GetCenterY() - 9, 3, 18}, 1.5f, ink);
        }
        else if (IsHovered(item)) r.DrawRoundedRect(item, 7, r.palette.hover);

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
    RequestFullRedraw();
}

// Native input translation.

constexpr double kWheelStep = 50.0;

static void AppendUtf8(std::string& out, char32_t codepoint)
{
    if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) codepoint = U'\ufffd';

    const unsigned int value = static_cast<unsigned int>(codepoint);
    if (value < 0x80)
    {
        out += static_cast<char>(value);
    }
    else if (value < 0x800)
    {
        out += static_cast<char>(0xC0 | (value >> 6));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
    else if (value < 0x10000)
    {
        out += static_cast<char>(0xE0 | (value >> 12));
        out += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (value >> 18));
        out += static_cast<char>(0x80 | ((value >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (value & 0x3F));
    }
}

double ScrollDelta(const vk_window_lib::WindowEvent& event)
{
    if (event.type != vk_window_lib::WindowEventType::Scroll) return 0.0;

    if (event.precise) return event.scroll.y;

    return event.scroll.y * kWheelStep;
}

std::optional<EditEvent> GetEditEvent(const vk_window_lib::WindowEvent& event)
{
    using vk_window_lib::Key;
    using vk_window_lib::WindowEventType;

    if (event.type == WindowEventType::TextInput && event.codepoint != 0)
    {
        EditEvent edit{EditAction::InsertText};
        AppendUtf8(edit.text, event.codepoint);
        return edit;
    }

    if (event.type != WindowEventType::KeyPress) return std::nullopt;

    switch (event.key)
    {
    case Key::Backspace: return EditEvent{EditAction::Backspace};
    case Key::Delete: return EditEvent{EditAction::Delete};
    case Key::Left:

        if (event.modifiers.super) return EditEvent{EditAction::Home};

        return EditEvent{EditAction::Left};

    case Key::Right:

        if (event.modifiers.super) return EditEvent{EditAction::End};

        return EditEvent{EditAction::Right};

    case Key::Home: return EditEvent{EditAction::Home};
    case Key::End: return EditEvent{EditAction::End};
    case Key::Escape: return EditEvent{EditAction::Escape};
    case Key::Enter: return EditEvent{EditAction::Enter};
    case Key::V:
    {

        if (!event.modifiers.super) return std::nullopt;

        std::string text = ReadClipboardUtf8();

        if (text.empty()) return std::nullopt;

        return EditEvent{EditAction::InsertText, std::move(text)};

    }
    default: return std::nullopt;
    }
}
