#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include "ui_internal.hpp"
#include "platform.hpp"

namespace owl_detail
{
struct ProcessTableData
{
    std::vector<int> app_indices;
    std::vector<int> background_indices;
    double peak_cpu = 0;
    double peak_memory = 0;
    double peak_disk_rate = 0;
    double total_disk_rate = 0;
};
}

using sys::Tr;
using owl_detail::ProcessColumn;
using owl_detail::ProcessTableData;

// Process table layout and row formatting.
namespace
{
constexpr float kProcRowH = 35.0f;
constexpr float kGroupH = 34.0f;
constexpr size_t kColumnCount = static_cast<size_t>(ProcessColumn::Count);
constexpr float kTextCellInset = 9.0f;
constexpr float kMetricCellInset = 4.0f;

constexpr size_t ColumnIndex(ProcessColumn column)
{
    return static_cast<size_t>(column);
}

struct ProcessColumnSpec
{
    ProcessColumn column;
    const char* label_zh;
    const char* label_en;
    TextAlign alignment;
    float inset;
};

constexpr std::array<ProcessColumnSpec, kColumnCount> kProcessColumns{{
    {ProcessColumn::DisplayName, "名称", "Name", TextAlign::Left, kTextCellInset},
    {ProcessColumn::Pid, "PID", "PID", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::ProcessName, "进程名", "Process name", TextAlign::Left, kTextCellInset},
    {ProcessColumn::Cpu, "CPU", "CPU", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::Memory, "内存", "Memory", TextAlign::Right, kMetricCellInset},
    {ProcessColumn::Disk, "磁盘", "Disk", TextAlign::Right, kMetricCellInset},
}};

std::array<RectF, kColumnCount> ColumnRects(const RectF& table, float y)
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

RectF InsetCell(RectF cell, float inset = kTextCellInset)
{
    return {cell.x + inset, cell.y, cell.w - 2.0f * inset, cell.h};
}

void DrawUsageCell(Frame& r, RectF cell, const std::string& label, Color color, double value, double peak)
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

std::string Lower(std::string s)
{
    for (char& ch : s)
    {
        ch = (char)std::tolower((unsigned char)ch);
    }
    return s;
}

bool MatchesSearch(const sys::ProcInfo& p, const std::string& query)
{
    if (query.empty()) return true;
    return Lower(p.name).find(query) != std::string::npos || Lower(p.display_name).find(query) != std::string::npos ||
           std::to_string(p.identity.pid).find(query) != std::string::npos;
}

std::string_view DisplayName(const sys::ProcInfo& process)
{
    if (!process.display_name.empty()) return process.display_name;

    return process.name;
}

double DiskRate(const sys::ProcInfo& process)
{
    return process.disk_read_bs + process.disk_write_bs;
}

ProcessTableData BuildProcessTableData(const std::vector<sys::ProcInfo>& processes, const std::string& search_text)
{
    ProcessTableData table_data;
    const std::string query = Lower(search_text);

    for (size_t index = 0; index < processes.size(); ++index)
    {
        const sys::ProcInfo& process = processes[index];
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
}

void TaskManager::ApplySort()
{
    const ProcessColumn sort_column = processes_page_.sort_column;
    const bool sort_ascending = processes_page_.sort_ascending;
    const auto before = [sort_ascending](const auto& left, const auto& right) {
        if (sort_ascending) return left < right;

        return left > right;
    };

    std::sort(procs_.begin(), procs_.end(), [&](const sys::ProcInfo& left, const sys::ProcInfo& right) {
        switch (sort_column)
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

void TaskManager::DrawProcesses(Frame& r, UiFrame& ui)
{
    auto& st = processes_page_;
    const RectF& table = layout_.process_table;
    r.DrawRoundedRect(table, 7, r.palette.row, r.palette.border, 1);
    DrawProcessHeader(r, ui);
    const ProcessTableData table_data = BuildProcessTableData(procs_, st.search_text);
    DrawProcessTotalRow(r, table_data.total_disk_rate);

    const float list_top = table.y + 2.0f * kProcRowH;
    const RectF list{table.x + 1.0f, list_top, table.w - 2.0f, table.GetBottom() - list_top - 6.0f};
    r.PushScissor(list);

    const bool over_list = list.Contains(ui.mx, ui.my);
    st.list_view_h = list.h;
    if (table_data.app_indices.empty() && table_data.background_indices.empty())
    {
        st.list_content_h = 0.0f;
        st.scroll = 0.0f;
        const RectF empty{list.x, list.y + 30.0f, list.w, 40.0f};
        const char* label = Tr("没有可显示的进程", "No processes to display");

        if (!st.search_text.empty()) label = Tr("没有找到匹配的进程", "No matching processes");

        DrawTextInRect(r, empty, label, 14, r.palette.secondary, TextAlign::Center);
        r.PopScissor();
        return;
    }

    size_t shown = 0;

    if (st.apps_group_open) shown += table_data.app_indices.size();

    if (st.background_group_open) shown += table_data.background_indices.size();

    const float content_h = kProcRowH * (float)shown + 2.0f * kGroupH;
    st.list_content_h = content_h;
    st.scroll = std::clamp(st.scroll, 0.0f, std::max(0.0f, content_h - list.h));
    float y = list.y - st.scroll;

    const ProcessGroup apps_group{.process_indices = table_data.app_indices, .is_open = st.apps_group_open, .label = Tr("应用", "Apps")};
    const ProcessGroup background_group{.process_indices = table_data.background_indices,
                                        .is_open = st.background_group_open,
                                        .label = Tr("后台进程", "Background processes")};
    DrawProcessGroup(r, ui, list, over_list, y, apps_group, table_data);
    DrawProcessGroup(r, ui, list, over_list, y, background_group, table_data);

    if (content_h - list.h > 0.5f) DrawProcessScrollBar(r, list, content_h);

    r.PopScissor();
}

void TaskManager::DrawProcessHeader(Frame& r, UiFrame& ui)
{
    auto& st = processes_page_;
    const RectF& table = layout_.process_table;
    r.DrawRoundedRect({table.x + 2.0f, table.y + 2.0f, table.w - 4.0f, kProcRowH - 2.0f}, 5, r.palette.header);
    const auto cols = ColumnRects(table, table.y);
    for (size_t index = 0; index < kColumnCount; ++index)
    {
        const ProcessColumnSpec& column = kProcessColumns[index];
        const RectF cell = cols[index];
        const UiHit hit = UiTest(ui, cell);
        std::string label = Tr(column.label_zh, column.label_en);
        Color ink = r.palette.secondary;
        if (column.column == st.sort_column)
        {
            ink = r.palette.accent;
            if (st.sort_ascending) label += " ↑";

            else label += " ↓";
        }

        if (hit.hover) r.DrawRoundedRect({cell.x + 2, cell.y + 3, cell.w - 4, cell.h - 5}, 4, r.palette.hover);

        DrawFittedText(r, InsetCell(cell, column.inset), label, 13, ink, column.alignment);

        if (hit.click)
        {
            st.sort_ascending = st.sort_column == column.column && !st.sort_ascending;
            st.sort_column = column.column;
            ApplySort();
        }
    }
}

void TaskManager::DrawProcessTotalRow(Frame& r, double disk)
{
    const RectF& table = layout_.process_table;
    const RectF row{table.x + 1.0f, table.y + kProcRowH, table.w - 2.0f, kProcRowH};
    r.DrawLine({row.x, row.GetBottom()}, {row.GetRight(), row.GetBottom()}, r.palette.divider, 1.0f);

    float cpu = 0.0f;

    if (!hist_.cpu_hist.empty()) cpu = hist_.cpu_hist.back();

    const auto cols = ColumnRects(table, row.y);
    DrawTextInRect(r, InsetCell(cols[ColumnIndex(ProcessColumn::DisplayName)]), Tr("总计", "Total"), 14, r.palette.secondary);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Cpu)], kMetricCellInset), FormatPercent(cpu), 14, r.palette.text,
                   TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Memory)], kMetricCellInset), FormatPercent(ov_.mem_percent), 14,
                   r.palette.text, TextAlign::Right);
    DrawFittedText(r, InsetCell(cols[ColumnIndex(ProcessColumn::Disk)], kMetricCellInset), FormatBytes(disk) + "/s", 14, r.palette.text,
                   TextAlign::Right);
}

void TaskManager::DrawProcessGroup(Frame& r, UiFrame& ui, RectF list, bool pointer_over_list, float& y, const ProcessGroup& group_data,
                                   const ProcessTableData& table_data)
{
    const RectF group_bounds{list.x, y, list.w, kGroupH};
    if (group_bounds.GetBottom() > list.y && group_bounds.y < list.GetBottom())
    {
        UiHit hit{};

        if (pointer_over_list) hit = UiTest(ui, group_bounds);

        if (hit.click) group_data.is_open = !group_data.is_open;

        if (hit.hover) r.DrawRect(group_bounds, r.palette.hover);

        const float cx = group_bounds.x + 17.0f;
        const float cy = group_bounds.GetCenterY();
        if (group_data.is_open)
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
        const std::string group_label = std::string(group_data.label) + " (" + std::to_string(group_data.process_indices.size()) + ")";
        DrawTextInRect(r, label_bounds, group_label, 14, r.palette.text);
    }
    y += kGroupH;

    if (!group_data.is_open) return;

    for (int index : group_data.process_indices)
    {
        if (y + kProcRowH > list.y && y < list.GetBottom())
        {
            DrawProcessRow(r, ui, procs_[index], index, y, pointer_over_list, table_data);
        }
        y += kProcRowH;
    }
}

void TaskManager::DrawProcessRow(Frame& r, UiFrame& ui, const sys::ProcInfo& p, int index, float y, bool pointer_over_list,
                                 const ProcessTableData& table_data)
{
    const RectF& table = layout_.process_table;
    const RectF row{table.x + 1.0f, y, table.w - 2.0f, kProcRowH};
    UiHit hit{};

    if (pointer_over_list) hit = UiTest(ui, row);

    if (hit.click) SelectProcess(index);

    if (p.identity.IsValid() && p.identity == selected_process_)
    {
        r.DrawRoundedRect({row.x + 3, row.y + 1, row.w - 12, row.h - 2}, 4, r.palette.selected);
        r.DrawRoundedRect({row.x + 3, row.GetCenterY() - 7, 3, 14}, 1.5f, r.palette.accent);
    }
    else if (hit.hover) r.DrawRect(row, r.palette.hover);

    r.DrawRect({row.x + 8.0f, row.GetBottom() - 1.0f, row.w - 20.0f, 1.0f}, r.palette.divider);
    const auto cols = ColumnRects(table, y);
    const RectF name_cell = InsetCell(cols[ColumnIndex(ProcessColumn::DisplayName)]);
    constexpr float kIconWidth = 17.0f;
    constexpr float kIconGap = 9.0f;
    const RectF icon{name_cell.x, name_cell.GetCenterY() - kIconWidth * 0.5f, kIconWidth, kIconWidth};
    const RectF name{icon.x + kIconWidth + kIconGap, y, name_cell.w - kIconWidth - kIconGap, row.h};

    auto icon_entry = app_icons_.find(p.identity.pid);
    if (p.identity.IsValid() && (icon_entry == app_icons_.end() || icon_entry->second.process != p.identity))
    {
        vk_window_lib::Texture icon_texture = platform::LoadAppIcon(window_, p.identity.pid);
        icon_entry = app_icons_.insert_or_assign(p.identity.pid, AppIconCache{p.identity, std::move(icon_texture)}).first;
    }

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

void TaskManager::DrawProcessScrollBar(Frame& r, RectF list, float content_h)
{
    const float max_scroll = std::max(0.0f, content_h - list.h);
    constexpr float kTrackWidth = 4.0f;
    const float track_x = list.GetRight() - 10.0f;
    r.DrawRoundedRect(RectF{track_x, list.y, kTrackWidth, list.h}, 2, r.palette.track);
    const float thumb_h = std::max(24.0f, list.h * (list.h / content_h));
    const float thumb_y = list.y + (list.h - thumb_h) * std::min(1.0f, processes_page_.scroll / max_scroll);
    r.DrawRoundedRect(RectF{track_x, thumb_y, kTrackWidth, thumb_h}, 2, r.palette.secondary);
}
