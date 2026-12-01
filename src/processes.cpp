#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <signal.h>
#include <string>
#include <string_view>
#include <utility>

#include "ui_internal.hpp"

// Process table layout and row formatting.

constexpr float kProcRowH = 35.0f;
constexpr float kGroupH = 34.0f;
static constexpr size_t kColumnCount = static_cast<size_t>(ProcessColumn::Count);
constexpr float kTextCellInset = 9.0f;
constexpr float kMetricCellInset = 4.0f;

static constexpr size_t ColumnIndex(ProcessColumn column)
{
    return static_cast<size_t>(column);
}

static constexpr struct
{
    ProcessColumn column;
    const char* label_zh;
    const char* label_en;
    TextAlign alignment;
    float inset;
} kProcessColumns[kColumnCount]{
    {ProcessColumn::DisplayName, "名称", "Name", TextAlign::Left, kTextCellInset},
    {ProcessColumn::Pid, "PID", "PID", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::ProcessName, "进程名", "Process name", TextAlign::Left, kTextCellInset},
    {ProcessColumn::Cpu, "CPU", "CPU", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::Memory, "内存", "Memory", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::Disk, "磁盘", "Disk", TextAlign::Right, kMetricCellInset},
};

static std::array<RectF, kColumnCount> ColumnRects(const RectF& table, float y)
{
    // Allow for sort arrows and formatted values such as 8888.8% and 1024.0 MB/s.
    constexpr float kPidWidth = 52.0f;
    constexpr float kCpuWidth = 67.0f;
    constexpr float kMemoryWidth = 82.0f;
    constexpr float kDiskWidth = 102.0f;
    constexpr float kFixedWidth = kPidWidth + kCpuWidth + kMemoryWidth + kDiskWidth;
    const float text_width = std::max(0.0f, table.w - 16.0f - kFixedWidth);
    const float name_width = text_width * 0.6f;
    std::array<float, kColumnCount> widths{};
    widths[ColumnIndex(ProcessColumn::DisplayName)] = name_width;
    widths[ColumnIndex(ProcessColumn::Pid)] = kPidWidth;
    widths[ColumnIndex(ProcessColumn::ProcessName)] = text_width - name_width;
    widths[ColumnIndex(ProcessColumn::Cpu)] = kCpuWidth;
    widths[ColumnIndex(ProcessColumn::Memory)] = kMemoryWidth;
    widths[ColumnIndex(ProcessColumn::Disk)] = kDiskWidth;

    std::array<RectF, kColumnCount> out{};
    float x = table.x + 6.0f;
    for (size_t i = 0; i < kColumnCount; ++i)
    {
        out[i] = {x, y, widths[i], kProcRowH};
        x += widths[i];
    }
    return out;
}

static RectF ProcessRowRect(RectF header, std::size_t index)
{
    return {header.x, header.GetBottom() + static_cast<float>(index) * kProcRowH, header.w, kProcRowH};
}

static std::pair<std::size_t, std::size_t> VisibleRows(RectF list, RectF header, std::size_t count)
{
    const float top = header.GetBottom();
    const float limit = static_cast<float>(count);
    const float first = std::clamp(std::floor((list.y - top) / kProcRowH), 0.0f, limit);
    const float end = std::clamp(std::ceil((list.GetBottom() - top) / kProcRowH), first, limit);
    return {static_cast<std::size_t>(first), static_cast<std::size_t>(end)};
}

static RectF InsetCell(RectF cell, float inset = kTextCellInset)
{
    return {cell.x + inset, cell.y, cell.w - 2.0f * inset, cell.h};
}

static void DrawUsageCell(Frame& r, RectF cell, const std::string& label, Color color, double value, double peak)
{
    if (peak > 0.0 && value > 0.0)
    {
        const float strength = (float)std::clamp(value / peak, 0.0, 1.0);
        const float width = (cell.w - 8.0f) * strength;
        r.DrawRoundedRect({cell.x + 3.0f, cell.y + 4.0f, cell.w - 6.0f, cell.h - 8.0f}, 4, WithAlpha(color, 0.08f + strength * 0.20f));

        if (width >= 1.0f)
        {
            r.DrawRoundedRect({cell.x + 4.0f, cell.GetBottom() - 6.0f, width, 2.0f}, 1, WithAlpha(color, 0.66f));
        }
    }
    DrawFittedText(r, InsetCell(cell, kMetricCellInset), label, 13, r.palette.text, TextAlign::Right);
}

static std::string Lower(std::string s)
{
    for (char& ch : s)
    {
        ch = (char)std::tolower((unsigned char)ch);
    }
    return s;
}

static bool MatchesSearch(const ProcInfo& p, const std::string& query)
{
    if (query.empty()) return true;
    return Lower(p.name).find(query) != std::string::npos || Lower(p.display_name).find(query) != std::string::npos ||
           std::to_string(p.identity.pid).find(query) != std::string::npos;
}

static std::string_view DisplayName(const ProcInfo& process)
{
    if (!process.display_name.empty()) return process.display_name;

    return process.name;
}

static double DiskRate(const ProcInfo& process)
{
    return process.disk_read_bs + process.disk_write_bs;
}

ProcessTableData BuildProcessTableData(const std::vector<ProcInfo>& processes, const std::string& search_text)
{
    ProcessTableData table_data;
    const std::string query = Lower(search_text);

    for (size_t index = 0; index < processes.size(); ++index)
    {
        const ProcInfo& process = processes[index];
        const double disk_rate = DiskRate(process);
        table_data.peak_cpu = std::max(table_data.peak_cpu, process.cpu_percent);
        table_data.peak_memory = std::max(table_data.peak_memory, process.mem_bytes);
        table_data.peak_disk_rate = std::max(table_data.peak_disk_rate, disk_rate);
        table_data.total_disk_rate += disk_rate;

        if (!MatchesSearch(process, query)) continue;

        const int process_index = static_cast<int>(index);
        if (process.is_app) table_data.app_indices.push_back(process_index);

        else table_data.background_indices.push_back(process_index);
    }

    return table_data;
}

void TaskManager::ApplySort()
{
    SortProcesses(procs_, processes_page_.sort_column, processes_page_.sort_ascending);
    RebuildProcessTable();
}

void SortProcesses(std::vector<ProcInfo>& processes, ProcessColumn column, bool ascending)
{
    const auto before = [ascending](const auto& left, const auto& right) {
        if (ascending) return left < right;

        return left > right;
    };

    std::sort(processes.begin(), processes.end(), [&](const ProcInfo& left, const ProcInfo& right) {
        switch (column)
        {
        case ProcessColumn::DisplayName: return before(DisplayName(left), DisplayName(right));
        case ProcessColumn::Pid: return before(left.identity.pid, right.identity.pid);
        case ProcessColumn::ProcessName: return before(left.name, right.name);
        case ProcessColumn::Cpu: return before(left.cpu_percent, right.cpu_percent);
        case ProcessColumn::Memory: return before(left.mem_bytes, right.mem_bytes);
        case ProcessColumn::Disk: return before(DiskRate(left), DiskRate(right));
        case ProcessColumn::Count: return false;
        }

        return false;
    });
}

float ApplyProcessListScroll(float scroll, double scroll_delta, float content_h, float view_h)
{
    scroll -= (float)scroll_delta;
    return std::clamp(scroll, 0.0f, std::max(0.0f, content_h - view_h));
}

bool ContainsProcessIdentity(const std::vector<ProcInfo>& processes, ProcessIdentity identity)
{
    return std::any_of(processes.begin(), processes.end(), [&](const ProcInfo& process) { return process.identity == identity; });
}

RectF TaskManager::ProcessListRect() const
{
    const RectF table = layout_.process_table;
    const float top = table.y + 2.0f * kProcRowH;
    return {table.x + 1.0f, top, table.w - 2.0f, table.GetBottom() - top - 6.0f};
}

RectF TaskManager::ProcessTotalRect() const
{
    const RectF table = layout_.process_table;
    return {table.x + 1.0f, table.y + kProcRowH, table.w - 2.0f, kProcRowH};
}

float TaskManager::ProcessListHeight() const
{
    const auto& state = processes_page_;
    const auto& table = state.table;

    if (table.app_indices.empty() && table.background_indices.empty()) return 0.0f;

    std::size_t rows = 0;

    if (state.apps_group_open) rows += table.app_indices.size();

    if (state.background_group_open) rows += table.background_indices.size();

    return 2.0f * kGroupH + static_cast<float>(rows) * kProcRowH;
}

std::array<TaskManager::ProcessGroup, 2> TaskManager::ProcessGroups(RectF list) const
{
    const auto& state = processes_page_;
    const float top = list.y - state.scroll;
    float background = top + kGroupH;

    if (state.apps_group_open) background += static_cast<float>(state.table.app_indices.size()) * kProcRowH;

    return {{
        {{list.x, top, list.w, kGroupH}, state.table.app_indices, state.apps_group_open, Tr("应用", "Apps")},
        {{list.x, background, list.w, kGroupH}, state.table.background_indices, state.background_group_open,
         Tr("后台进程", "Background processes")},
    }};
}

void TaskManager::ClampProcessScroll()
{
    auto& scroll = processes_page_.scroll;
    scroll = ApplyProcessListScroll(scroll, 0.0, ProcessListHeight(), ProcessListRect().h);
}

void TaskManager::RebuildProcessTable()
{
    auto& state = processes_page_;
    state.table = BuildProcessTableData(procs_, state.search_text);
    ClampProcessScroll();
}

void TaskManager::UpdateScroll(double scroll_delta)
{
    if (page_ != Page::Processes || scroll_delta == 0.0) return;

    const RectF list = ProcessListRect();

    if (list.h <= 0.0f) return;

    auto& scroll = processes_page_.scroll;
    const float next = ApplyProcessListScroll(scroll, scroll_delta, ProcessListHeight(), list.h);

    if (next == scroll) return;

    scroll = next;
    Invalidate(list);
}

TaskManager::Hit TaskManager::HitProcesses(vk_window_lib::Point point) const
{
    const RectF table = layout_.process_table;
    const auto columns = ColumnRects(table, table.y);
    for (std::size_t index = 0; index < columns.size(); ++index)
    {
        if (columns[index].Contains(point.x, point.y)) return {Action::SortProcesses, columns[index], index};
    }

    const RectF list = ProcessListRect();

    if (!list.Contains(point.x, point.y) || ProcessListHeight() == 0.0f) return {};

    const auto groups = ProcessGroups(list);
    for (std::size_t index = 0; index < groups.size(); ++index)
    {
        const auto& group = groups[index];
        if (group.header.Contains(point.x, point.y))
        {
            return {Action::ToggleProcessGroup, IntersectRects(group.header, list), index};
        }

        const float row = (point.y - group.header.GetBottom()) / kProcRowH;
        if (group.is_open && row >= 0.0f && row < static_cast<float>(group.process_indices.size()))
        {
            const auto row_index = static_cast<std::size_t>(row);
            return {Action::SelectProcess, IntersectRects(ProcessRowRect(group.header, row_index), list),
                    static_cast<std::size_t>(group.process_indices[row_index])};
        }
    }
    return {};
}

void TaskManager::SelectProcess(std::size_t index)
{
    const ProcessIdentity identity = procs_[index].identity;
    ProcessIdentity next;

    if (identity.IsValid()) next = identity;

    if (next == selected_process_) return;

    selected_process_ = next;
    Invalidate(ProcessListRect());
    Invalidate(layout_.end_button);
}

void TaskManager::ActivateProcessControl(Hit hit)
{
    auto& state = processes_page_;
    switch (hit.action)
    {
    case Action::SortProcesses:
    {

        const ProcessColumn column = kProcessColumns[hit.index].column;
        state.sort_ascending = state.sort_column == column && !state.sort_ascending;
        state.sort_column = column;
        ApplySort();
        Invalidate(layout_.process_table);
        break;

    }
    case Action::ToggleProcessGroup:

        if (hit.index == 0) state.apps_group_open = !state.apps_group_open;

        else state.background_group_open = !state.background_group_open;

        ClampProcessScroll();
        Invalidate(ProcessListRect());
        break;

    case Action::SelectProcess: SelectProcess(hit.index); break;
    default: break;
    }
}

void TaskManager::PrepareProcessIcons(const Frame& frame)
{
    const RectF list = ProcessListRect();
    for (const auto& group : ProcessGroups(list))
    {
        if (!group.is_open) continue;

        const auto [first, end] = VisibleRows(list, group.header, group.process_indices.size());
        for (std::size_t row = first; row < end; ++row)
        {
            if (!frame.Intersects(IntersectRects(ProcessRowRect(group.header, row), list))) continue;

            const auto identity = procs_[group.process_indices[row]].identity;

            if (!identity.IsValid()) continue;

            const auto entry = app_icons_.find(identity.pid);
            if (entry == app_icons_.end() || entry->second.process != identity)
            {
                auto texture = LoadAppIcon(window_, identity.pid);
                app_icons_.insert_or_assign(identity.pid, AppIconCache{identity, std::move(texture)});
            }
        }
    }
}

void TaskManager::DrawProcesses(Frame& r) const
{
    const auto& state = processes_page_;
    const RectF table = layout_.process_table;
    r.DrawRoundedRect(table, 7, r.palette.row, r.palette.border, 1);

    if (r.Intersects({table.x, table.y, table.w, kProcRowH})) DrawProcessHeader(r);

    if (r.Intersects(ProcessTotalRect())) DrawProcessTotalRow(r, state.table.total_disk_rate);

    const RectF list = ProcessListRect();

    if (!r.Intersects(list)) return;

    r.PushScissor(list);
    const float content_h = ProcessListHeight();
    if (content_h == 0.0f)
    {
        const RectF empty{list.x, list.y + 30.0f, list.w, 40.0f};
        const char* label = Tr("没有可显示的进程", "No processes to display");

        if (!state.search_text.empty()) label = Tr("没有找到匹配的进程", "No matching processes");

        DrawTextInRect(r, empty, label, 14, r.palette.secondary, TextAlign::Center);
    }
    else
    {
        for (const auto& group : ProcessGroups(list))
        {
            DrawProcessGroup(r, list, group);
        }

        if (content_h - list.h > 0.5f) DrawProcessScrollBar(r, list, content_h);
    }
    r.PopScissor();
}

void TaskManager::DrawProcessHeader(Frame& r) const
{
    const auto& st = processes_page_;
    const RectF& table = layout_.process_table;
    r.DrawRoundedRect({table.x + 2.0f, table.y + 2.0f, table.w - 4.0f, kProcRowH - 2.0f}, 5, r.palette.header);
    const auto cols = ColumnRects(table, table.y);
    for (size_t index = 0; index < kColumnCount; ++index)
    {
        const auto& column = kProcessColumns[index];
        const RectF cell = cols[index];
        std::string label = Tr(column.label_zh, column.label_en);
        Color ink = r.palette.secondary;
        if (column.column == st.sort_column)
        {
            ink = r.palette.accent;
            if (st.sort_ascending) label += " ↑";

            else label += " ↓";
        }

        if (IsHovered(cell)) r.DrawRoundedRect({cell.x + 2, cell.y + 3, cell.w - 4, cell.h - 5}, 4, r.palette.hover);

        DrawFittedText(r, InsetCell(cell, column.inset), label, 13, ink, column.alignment);
    }
}

void TaskManager::DrawProcessTotalRow(Frame& r, double disk) const
{
    const RectF& table = layout_.process_table;
    const RectF row = ProcessTotalRect();
    r.DrawLine({row.x, row.GetBottom()}, {row.GetRight(), row.GetBottom()}, r.palette.divider, 1.0f);

    float cpu = 0.0f;

    if (!hist_.cpu_hist.empty()) cpu = hist_.cpu_hist.back().value;

    const auto cols = ColumnRects(table, row.y);
    DrawTextInRect(r, InsetCell(cols[ColumnIndex(ProcessColumn::DisplayName)]), Tr("总计", "Total"), 14, r.palette.secondary);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Cpu)], kMetricCellInset), FormatPercent(cpu), 14, r.palette.text,
                   TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Memory)], kMetricCellInset), FormatPercent(ov_.mem_percent), 14,
                   r.palette.text, TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Disk)], kMetricCellInset), FormatBytes(disk) + "/s", 14, r.palette.text,
                   TextAlign::Right);
}

void TaskManager::DrawProcessGroup(Frame& r, RectF list, const ProcessGroup& group) const
{
    const RectF group_bounds = group.header;
    const RectF visible_header = IntersectRects(group_bounds, list);
    if (visible_header.h > 0.0f && r.Intersects(visible_header))
    {
        if (IsHovered(visible_header)) r.DrawRect(group_bounds, r.palette.hover);

        const float cx = group_bounds.x + 17.0f;
        const float cy = group_bounds.GetCenterY();
        if (group.is_open)
        {
            r.DrawLine({cx - 4.0f, cy - 2.0f}, {cx, cy + 2.0f}, r.palette.secondary, 1.4f);
            r.DrawLine({cx, cy + 2.0f}, {cx + 4.0f, cy - 2.0f}, r.palette.secondary, 1.4f);
        }
        else
        {
            r.DrawLine({cx - 2.0f, cy - 4.0f}, {cx + 2.0f, cy}, r.palette.secondary, 1.4f);
            r.DrawLine({cx + 2.0f, cy}, {cx - 2.0f, cy + 4.0f}, r.palette.secondary, 1.4f);
        }

        const RectF label_bounds{group_bounds.x + 30.0f, group_bounds.y, group_bounds.w - 42.0f, group_bounds.h};
        const std::string group_label = std::string(group.label) + " (" + std::to_string(group.process_indices.size()) + ")";
        DrawTextInRect(r, label_bounds, group_label, 14, r.palette.text);
    }
    if (!group.is_open) return;

    const auto [first, end] = VisibleRows(list, group.header, group.process_indices.size());
    for (std::size_t index = first; index < end; ++index)
    {
        const RectF row = ProcessRowRect(group.header, index);
        const RectF visible = IntersectRects(row, list);

        if (r.Intersects(visible)) DrawProcessRow(r, row, procs_[group.process_indices[index]], IsHovered(visible));
    }
}

void TaskManager::DrawProcessRow(Frame& r, RectF row, const ProcInfo& p, bool hovered) const
{
    const RectF& table = layout_.process_table;
    const float y = row.y;
    const auto& table_data = processes_page_.table;
    if (p.identity.IsValid() && p.identity == selected_process_)
    {
        r.DrawRoundedRect({row.x + 3, row.y + 1, row.w - 12, row.h - 2}, 4, r.palette.selected);
        r.DrawRoundedRect({row.x + 3, row.GetCenterY() - 7, 3, 14}, 1.5f, r.palette.accent);
    }
    else if (hovered) r.DrawRect(row, r.palette.hover);

    r.DrawRect({row.x + 8.0f, row.GetBottom() - 1.0f, row.w - 20.0f, 1.0f}, r.palette.divider);
    const auto cols = ColumnRects(table, y);
    const RectF name_cell = InsetCell(cols[ColumnIndex(ProcessColumn::DisplayName)]);
    constexpr float kIconWidth = 17.0f;
    constexpr float kIconGap = 9.0f;
    const RectF icon{name_cell.x, name_cell.GetCenterY() - kIconWidth * 0.5f, kIconWidth, kIconWidth};
    const RectF name{icon.x + kIconWidth + kIconGap, y, name_cell.w - kIconWidth - kIconGap, row.h};

    const auto icon_entry = app_icons_.find(p.identity.pid);
    if (icon_entry != app_icons_.end() && icon_entry->second.process == p.identity && icon_entry->second.texture.IsValid())
    {
        r.DrawTexture(icon, icon_entry->second.texture);
    }
    else
    {
        Color icon_color = r.palette.secondary;

        if (p.is_app) icon_color = r.palette.accent;

        r.DrawRoundedRect(icon, 4, WithAlpha(icon_color, 0.14f));
        r.DrawRoundedOutline({icon.x + 4, icon.y + 5, 9, 7}, 2, icon_color, 1);
    }

    if (p.frontmost) r.DrawCircle({icon.GetRight() - 1, icon.y + 1}, 3.0f, r.palette.green);

    const bool missing = p.name.empty() && p.display_name.empty();
    constexpr const char* na = "N/A";
    std::string_view name_text = p.display_name;

    if (name_text.empty()) name_text = p.name;

    if (missing) name_text = na;

    DrawFittedText(r, name, name_text, 14, r.palette.text);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Pid)], kMetricCellInset), std::to_string(p.identity.pid), 13,
                   r.palette.muted, TextAlign::Right);
    std::string_view process_name = p.name;

    if (process_name.empty()) process_name = na;

    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::ProcessName)]), process_name, 13, r.palette.secondary);

    const double disk = p.disk_read_bs + p.disk_write_bs;
    if (missing)
    {
        for (ProcessColumn column : {ProcessColumn::Cpu, ProcessColumn::Memory, ProcessColumn::Disk})
        {
            DrawTextInRect(r, InsetCell(cols[ColumnIndex(column)], kMetricCellInset), na, 13, r.palette.muted, TextAlign::Right);
        }
    }
    else
    {
        DrawUsageCell(r, cols[ColumnIndex(ProcessColumn::Cpu)], FormatPercent(p.cpu_percent), r.palette.blue, p.cpu_percent,
                      table_data.peak_cpu);
        DrawUsageCell(r, cols[ColumnIndex(ProcessColumn::Memory)], FormatBytes(p.mem_bytes), r.palette.purple, p.mem_bytes,
                      table_data.peak_memory);
        DrawUsageCell(r, cols[ColumnIndex(ProcessColumn::Disk)], FormatBytes(disk) + "/s", r.palette.green, disk,
                      table_data.peak_disk_rate);
    }
}

void TaskManager::DrawProcessScrollBar(Frame& r, RectF list, float content_h) const
{
    const float max_scroll = std::max(0.0f, content_h - list.h);
    constexpr float kTrackWidth = 4.0f;
    const float track_x = list.GetRight() - 10.0f;
    r.DrawRoundedRect(RectF{track_x, list.y, kTrackWidth, list.h}, 2, r.palette.track);
    const float thumb_h = std::max(24.0f, list.h * (list.h / content_h));
    const float thumb_y = list.y + (list.h - thumb_h) * std::min(1.0f, processes_page_.scroll / max_scroll);
    r.DrawRoundedRect(RectF{track_x, thumb_y, kTrackWidth, thumb_h}, 2, r.palette.secondary);
}

// Process termination and its native confirmation sheets.

static std::string ProcessTerminationError(int error)
{
    switch (error)
    {
    case ESRCH: return Tr("目标进程已不存在或身份已变化。", "The target process is no longer available or its identity changed.");
    case EPERM:
    case EACCES: return Tr("没有权限结束该进程。", "Permission was denied while ending the process.");
    default: return std::string(Tr("结束进程失败：", "Failed to end process: ")) + std::strerror(error);
    }
}

static void ShowProcessTerminationError(void* native_window, int error, int pid)
{
    const std::string message = ProcessTerminationError(error) + " (PID " + std::to_string(pid) + ")";
    ErrorSheet(native_window, Tr("无法结束进程", "Unable to end process"), message.c_str());
}

EndProcessFlow::Step EndProcessFlow::Begin(ProcessIdentity selected)
{
    Step step;
    if (stage_ != EndStage::None || !selected.IsValid()) return step;

    end_process_ = selected;
    stage_ = EndStage::Confirm;
    step.request = Request::Confirm;
    return step;
}

EndProcessFlow::Step EndProcessFlow::Confirm(int choice, double now, int (*terminate)(ProcessIdentity, int, int*))
{
    Step step;

    if (stage_ != EndStage::Confirm && stage_ != EndStage::ForceConfirm) return step;

    step.redraw = true;
    if (choice == 1)
    {
        int signal = SIGTERM;

        if (stage_ == EndStage::ForceConfirm) signal = SIGKILL;

        int error = 0;
        if (terminate(end_process_, signal, &error) == 0)
        {
            if (stage_ == EndStage::Confirm)
            {
                stage_ = EndStage::WaitingForExit;
                pending_since_ = now;
                return step;
            }
            step.clear_selection = end_process_;
        }
        else
        {
            if (error == ESRCH) step.clear_selection = end_process_;

            step.request = Request::ShowError;
            step.error = error;
            step.error_pid = end_process_.pid;
        }
    }

    end_process_ = {};
    stage_ = EndStage::None;
    return step;
}

std::optional<double> EndProcessFlow::Deadline(double wait_seconds) const
{
    if (stage_ != EndStage::WaitingForExit) return std::nullopt;

    return pending_since_ + wait_seconds;
}

EndProcessFlow::Step EndProcessFlow::Tick(double now, double wait_seconds, bool (*exists)(ProcessIdentity))
{
    Step step;
    const auto deadline = Deadline(wait_seconds);

    if (!deadline || now < *deadline) return step;

    if (exists(end_process_))
    {
        stage_ = EndStage::ForceConfirm;
        step.request = Request::ForceConfirm;
    }
    else
    {
        step.clear_selection = end_process_;
        step.redraw = true;
        end_process_ = {};
        stage_ = EndStage::None;
    }
    return step;
}

void TaskManager::EndConfirmDone(int choice, void* user)
{
    auto* tm = static_cast<TaskManager*>(user);
    if (!tm) return;

    tm->ApplyEndStep(tm->end_flow_.Confirm(choice, vk_window_lib::Application::Now(), &TerminateProcess));
}

void TaskManager::ApplyEndStep(const EndProcessFlow::Step& step)
{
    if (step.clear_selection.IsValid() && step.clear_selection == selected_process_)
    {
        selected_process_ = {};

        if (page_ == Page::Processes) Invalidate(ProcessListRect());
    }

    if (page_ == Page::Processes && (step.redraw || step.request != EndProcessFlow::Request::None))
    {
        Invalidate(layout_.end_button);
    }

    switch (step.request)
    {
    case EndProcessFlow::Request::None: break;
    case EndProcessFlow::Request::Confirm: ShowEndConfirmation(EndStage::Confirm); break;
    case EndProcessFlow::Request::ForceConfirm: ShowEndConfirmation(EndStage::ForceConfirm); break;
    case EndProcessFlow::Request::ShowError: ShowProcessTerminationError(window_.GetNativeHandle(), step.error, step.error_pid); break;
    }
}

void TaskManager::ShowEndConfirmation(EndStage stage)
{
    const ProcessIdentity process = end_flow_.EndProcess();
    std::string message;

    if (stage == EndStage::ForceConfirm)
    {
        message = std::string(Tr("进程未退出，是否强制结束？", "The process did not exit. Force end?")) + " (PID " +
                  std::to_string(process.pid) + ")";
        ConfirmSheet(window_.GetNativeHandle(), Tr("强制结束", "Force end"), message.c_str(), Tr("强制结束", "Force end"),
                               Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
        return;
    }

    std::string name;
    for (const auto& p : procs_)
    {
        if (p.identity != process) continue;

        name = p.name;
        break;
    }
    message = std::string(Tr("确定要结束进程", "End process")) + " \"" + name + "\" (" + std::to_string(process.pid) + ")?";
    ConfirmSheet(window_.GetNativeHandle(), Tr("结束进程", "End process"), message.c_str(), Tr("结束", "End"),
                           Tr("取消", "Cancel"), &TaskManager::EndConfirmDone, this);
}

bool TaskManager::CanEndProcess() const
{
    return selected_process_.IsValid() && end_flow_.Stage() == EndStage::None;
}

void TaskManager::DrawEndButton(Frame& r) const
{
    const RectF& button = layout_.end_button;
    const bool enabled = CanEndProcess();

    Color fill = r.palette.card;
    Color ink = r.palette.text;

    if (!enabled) ink = WithAlpha(r.palette.muted, 0.60f);

    if (enabled && IsHovered(button)) fill = r.palette.header;

    r.DrawRoundedRect(button, 6, fill, r.palette.border, 1);
    const float x = button.x + 19;
    const float y = button.GetCenterY();
    r.DrawCircleOutline({x, y}, 6.0f, ink, 1.2f);
    r.DrawLine({x - 2.2f, y - 2.2f}, {x + 2.2f, y + 2.2f}, ink, 1.2f);
    r.DrawLine({x - 2.2f, y + 2.2f}, {x + 2.2f, y - 2.2f}, ink, 1.2f);
    DrawTextInRect(r, {button.x + 33, button.y, button.w - 37, button.h}, Tr("结束进程", "End process"), 13, ink);
}
