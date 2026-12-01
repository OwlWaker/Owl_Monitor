#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "ui_internal.hpp"

// Overview layout and device-specific detail cards.

constexpr float kMiniPadX = 3.0f;
constexpr float kMiniPadY = 4.0f;
constexpr float kStatLabelH = 20.0f;
constexpr float kStatValueH = 26.0f;
constexpr float kStatGap = 2.0f;
constexpr float kStatRowGap = 8.0f;
constexpr float kMemRowH = 56.0f;
static constexpr size_t kDeviceCount = static_cast<size_t>(Device::Count);

static auto OverviewColumns(const RectF& content)
{
    struct PageColumns
    {
        RectF list;
        RectF detail;
    };

    constexpr float kListWidth = 193.0f;
    constexpr float kGap = 22.0f;
    const float x = content.x + kPagePadX;
    const float y = content.y + kPagePadY + kPageTitleH + 4.0f;
    const float width = content.w - kPagePadX * 2.0f;
    const float height = content.GetBottom() - y - 20.0f;
    return PageColumns{{x, y, kListWidth, height}, {x + kListWidth + kGap, y, std::max(0.0f, width - kListWidth - kGap), height}};
}

static RectF DeviceItem(const RectF& list, size_t index)
{
    constexpr float kGap = 6.0f;
    constexpr float kHeight = 70.0f;
    return {list.x, list.y + static_cast<float>(index) * (kHeight + kGap), list.w, kHeight};
}

static auto DetailColumn(const RectF& rc)
{
    struct DetailColumnRects
    {
        RectF label;
        RectF usage;
        RectF sub_label;
        RectF bar;
        RectF stats;
    };

    constexpr float kPadX = 4.0f;
    constexpr float kPadTop = 6.0f;
    constexpr float kLabelH = 20.0f;
    constexpr float kLabelGap = 4.0f;
    constexpr float kSubLabelH = 18.0f;
    constexpr float kSubLabelGap = 4.0f;
    constexpr float kBarH = 28.0f;
    constexpr float kBarGap = 18.0f;
    constexpr float kUsageGap = 26.0f;
    const float x = rc.x + kPadX;
    const float width = std::max(0.0f, rc.w - kPadX * 2.0f);
    float y = rc.y + kPadTop;

    DetailColumnRects out;
    out.label = RectF{x, y, width, kLabelH};
    y += kLabelH + kLabelGap;
    const float fixed_below = kSubLabelH + kSubLabelGap + kBarH + kBarGap + 3.0f * kMemRowH + kUsageGap;
    out.usage = RectF{x, y, width, std::max(0.0f, rc.GetBottom() - y - fixed_below)};
    y = out.usage.y + out.usage.h + kUsageGap;
    out.sub_label = RectF{x, y, width, kSubLabelH};
    y += kSubLabelH + kSubLabelGap;
    out.bar = RectF{x, y, width, kBarH};
    y += kBarH + kBarGap;
    out.stats = RectF{x, y, width, 3.0f * kMemRowH};
    return out;
}

static RectF EqualCell(const RectF& row, int index, int count)
{
    const float cell_width = row.w / (float)count;
    return RectF{row.x + (float)index * cell_width, row.y, cell_width, row.h};
}

static void DrawStatCell(Frame& r, RectF cell, const std::string& label, const std::string& value)
{
    DrawFittedText(r, {cell.x, cell.y, cell.w - 6, kStatLabelH}, label, 12, r.palette.muted);
    DrawFittedText(r, {cell.x, cell.y + kStatLabelH + kStatGap, cell.w - 6, kStatValueH}, value, 19, r.palette.text);
}

static void DrawStatRow(Frame& r, RectF row, const std::string& label_a, const std::string& value_a, const std::string& label_b,
                 const std::string& value_b)
{
    DrawStatCell(r, EqualCell(row, 0, 2), label_a, value_a);
    DrawStatCell(r, EqualCell(row, 1, 2), label_b, value_b);
}

struct ChartTimes
{
    double first = 0.0;
    double last = 0.0;
};

static ChartTimes HistoryTimes(const History& history)
{
    if (history.mem_hist.empty()) return {};

    return {history.mem_hist.front().time, history.mem_hist.back().time};
}

static void DrawChartLabels(Frame& r, RectF box, ChartTimes times, const std::string& peak)
{
    DrawTextInRect(r, {box.GetRight() - 122, box.y - 20, 122, 18}, peak, 12, r.palette.muted, TextAlign::Right);

    const double duration = times.last - times.first;
    if (duration > 0.0)
    {
        char history[32];
        std::snprintf(history, sizeof(history), "%.1f%s", duration, Tr(" 秒", " s"));
        DrawTextInRect(r, {box.x, box.GetBottom() + 2, 100, 16}, history, 11, r.palette.muted);
    }

    DrawTextInRect(r, {box.GetRight() - 30, box.GetBottom() + 2, 30, 16}, "0", 11, r.palette.muted, TextAlign::Right);
}

constexpr float kChartPadX = 2.0f;
constexpr float kChartPadY = 2.0f;

static void DrawLineChart(Frame& r, RectF box, const History::Series& data, ChartTimes times, Color line, float max_value = 100.0f)
{
    const float w = box.w - kChartPadX * 2;
    const float max_h = box.h - kChartPadY * 2;
    const auto first = std::lower_bound(data.begin(), data.end(), times.first,
                                        [](const History::Sample& sample, double time) { return sample.time < time; });

    if (first == data.end() || w <= 0.0f || max_h <= 0.0f) return;

    if (max_value <= 0.0f) max_value = 1.0f;

    const float x0 = box.x + kChartPadX;
    const float bottom = box.GetBottom() - kChartPadY;
    const double duration = times.last - times.first;
    const auto to_point = [&](const History::Sample& sample) {
        float x = x0 + w;

        if (duration > 0.0) x = x0 + w * static_cast<float>((sample.time - times.first) / duration);

        return vk_window_lib::Point{x, bottom - std::clamp(sample.value / max_value, 0.0f, 1.0f) * max_h};
    };
    const auto first_point = to_point(*first);
    auto next = first + 1;
    if (next == data.end())
    {
        r.DrawCircle(first_point, 1.0f, line);
        return;
    }

    auto left = first_point;
    auto right = to_point(*next);
    const float last_x = to_point(data.back()).x;
    const Color fill = WithAlpha(line, 0.16f);
    for (float x = first_point.x; x < last_x; x += 1.0f)
    {
        while (x >= right.x && next + 1 != data.end())
        {
            left = right;
            ++next;
            right = to_point(*next);
        }

        const float y = std::lerp(left.y, right.y, (x - left.x) / (right.x - left.x));

        if (y < bottom) r.DrawRect(RectF{x, y, std::min(1.0f, last_x - x), bottom - y}, fill);
    }

    auto previous = first_point;
    for (auto sample = first + 1; sample != data.end(); ++sample)
    {
        const auto point = to_point(*sample);
        r.DrawLine(previous, point, line, 1.35f);
        previous = point;
    }
}

static void DrawRefLines(Frame& r, RectF box)
{
    const float x0 = box.x + kChartPadX;
    const float line_w = box.w - kChartPadX * 2;
    const float y0 = box.y + kChartPadY;
    const float h = box.h - kChartPadY * 2;
    if (line_w < 1.0f || h <= 0.0f) return;

    const float bottom = box.GetBottom() - kChartPadY;
    for (int p = 25; p <= 75; p += 25)
    {
        r.DrawRect(RectF{x0, bottom - (float)p * 0.01f * h, line_w, 1}, r.palette.grid);
    }

    const int columns = std::clamp((int)(line_w / 40), 2, 12);
    for (int i = 1; i < columns; ++i)
    {
        r.DrawRect({x0 + line_w * (float)i / (float)columns, y0, 1, h}, r.palette.grid);
    }
}

static void DrawCoreBox(Frame& r, RectF box, const History::Series* series, ChartTimes times, Color c)
{
    r.DrawRoundedRect(box, 4, r.palette.plot);

    if (series)
    {
        DrawRefLines(r, box);
        DrawLineChart(r, box, *series, times, c);
    }
    r.DrawRoundedOutline(box, 4, WithAlpha(c, 0.45f), 1);
}

static void DrawCoreGrid(Frame& r, RectF area, const std::vector<History::Series>& history, ChartTimes times,
                         int s_cores, int p_cores, int e_cores)
{
    const int total_cores = s_cores + p_cores + e_cores;

    if (total_cores <= 0 || area.w <= 0.0f || area.h <= 0.0f) return;

    constexpr float kGap = 5.0f;
    constexpr float kLevelGap = 8.0f;

    struct Group
    {
        int count;
        Color color;
    };
    const Group groups[] = {{s_cores, r.palette.purple}, {p_cores, r.palette.accent}, {e_cores, r.palette.green}};
    const int max_columns = std::max({s_cores, p_cores, e_cores});
    int group_count = 0;
    for (const Group& group : groups)
    {
        if (group.count > 0) ++group_count;
    }

    float box = 0.0f;
    int per_row = 1;
    for (int columns = 1; columns <= max_columns; ++columns)
    {
        int rows = 0;
        for (const Group& group : groups)
        {
            rows += (group.count + columns - 1) / columns;
        }
        const float bw = (area.w - (float)(columns - 1) * kGap) / (float)columns;
        const float gaps = (float)(rows - group_count) * kGap + (float)(group_count - 1) * kLevelGap;
        const float bh = (area.h - gaps) / (float)rows;
        const float candidate = std::min({bw, bh, 72.0f});
        if (candidate >= box)
        {
            box = candidate;
            per_row = columns;
        }
    }

    if (box < 6.0f) return;

    float y = area.y;
    std::size_t index = 0;
    for (const Group& group : groups)
    {
        if (group.count == 0) continue;

        int remain = group.count;
        while (remain > 0)
        {
            const int count = std::min(per_row, remain);
            float x = area.x;
            for (int i = 0; i < count; ++i, ++index)
            {
                const History::Series* series = nullptr;

                if (index < history.size()) series = &history[index];

                DrawCoreBox(r, RectF{x, y, box, box}, series, times, group.color);
                x += box + kGap;
            }
            remain -= count;
            y += box + kGap;
        }
        y += kLevelGap - kGap;
    }
}

static void DrawChartBlock(Frame& r, RectF box, const History::Series& data, ChartTimes times, Color color, const std::string& peak)
{
    r.DrawRoundedRect(box, 5, r.palette.plot);
    DrawRefLines(r, box);
    DrawLineChart(r, box, data, times, color);
    r.DrawRoundedOutline(box, 5, r.palette.border, 1);
    DrawChartLabels(r, box, times, peak);
}

static History::Series DiskTotalSeries(const History& hist)
{
    // Each disk sample adds a read and a write value at the same time.
    History::Series out = hist.disk_read_hist;
    for (size_t i = 0; i < out.size(); ++i)
    {
        out[i].value += hist.disk_write_hist[i].value;
    }
    return out;
}

static float SeriesMax(const History::Series& a, const History::Series& b = {})
{
    float max_value = 0.0f;
    for (const auto& sample : a)
    {
        max_value = std::max(max_value, sample.value);
    }
    for (const auto& sample : b)
    {
        max_value = std::max(max_value, sample.value);
    }
    return max_value;
}

TaskManager::Hit TaskManager::HitOverview(vk_window_lib::Point point) const
{
    const RectF list = OverviewColumns(layout_.content).list;
    for (std::size_t index = 0; index < kDeviceCount; ++index)
    {
        const RectF item = DeviceItem(list, index);

        if (item.Contains(point.x, point.y)) return {Action::SelectDevice, item, index};
    }
    return {};
}

void TaskManager::DrawOverview(Frame& r) const
{
    const RectF& content = layout_.content;
    const auto columns = OverviewColumns(content);
    DrawPageTitle(r, content, "性能", "Performance");

    if (r.Intersects(columns.list)) DrawDeviceList(r, columns.list);

    const RectF& detail = columns.detail;
    r.DrawLine({detail.x - 11, detail.y}, {detail.x - 11, detail.GetBottom()}, r.palette.divider, 1);

    if (!r.Intersects(detail)) return;

    const Device dev = overview_dev_;
    std::string_view label;
    std::string value;
    switch (dev)
    {
    case Device::Cpu:

        label = "CPU";
        value = cpu_.model;
        break;

    case Device::Memory:

        label = Tr("内存", "Memory");
        value = FormatBytes(ov_.mem_total);
        break;

    case Device::Disk:

        label = Tr("磁盘", "Disk");
        value = FormatBytes(ov_.disk_total);
        break;

    default:

        label = "GPU";
        value = gpu_.name;
        break;
    }
    DrawTextInRect(r, {detail.x + 4, detail.y, detail.w, 39}, label, 25, r.palette.text);
    const float value_w = detail.w * 0.62f;
    DrawFittedText(r, {detail.GetRight() - value_w - 4, detail.y + 2, value_w, 39}, value, 14, r.palette.secondary, TextAlign::Right);
    const RectF body{detail.x, detail.y + 42, detail.w, detail.h - 42};
    switch (dev)
    {
    case Device::Cpu: DrawCpuDetail(r, body); break;
    case Device::Memory: DrawMemoryDetail(r, body); break;
    case Device::Disk: DrawDiskDetail(r, body); break;
    default: DrawGpuDetail(r, body); break;
    }
}

void TaskManager::DrawDeviceList(Frame& r, RectF list) const
{
    struct DeviceSummary
    {
        Device device;
        const char* label_zh;
        const char* label_en;
        double value;
        bool is_rate;
    };

    const auto& hist = hist_;
    const auto& ov = ov_;
    const auto times = HistoryTimes(hist);

    float cpu_now = 0.0f;
    if (!hist.cpu_hist.empty()) cpu_now = hist.cpu_hist.back().value;
    const std::array<DeviceSummary, kDeviceCount> devices{{
        {Device::Cpu, "CPU", "CPU", cpu_now, false},
        {Device::Memory, "内存", "Memory", ov.mem_percent, false},
        {Device::Disk, "磁盘", "Disk", ov.disk_read_bs + ov.disk_write_bs, true},
        {Device::Gpu, "GPU", "GPU", hist.gpu_util, false},
    }};

    for (size_t index = 0; index < devices.size(); ++index)
    {
        const DeviceSummary& device = devices[index];
        const RectF item = DeviceItem(list, index);
        if (!r.Intersects(item)) continue;

        const bool selected = overview_dev_ == device.device;
        if (selected)
        {
            r.DrawRoundedRect(item, 7, r.palette.selected, r.palette.border, 1);
            r.DrawRoundedRect({item.x + 1, item.GetCenterY() - 11, 3, 22}, 1.5f, r.palette.accent);
        }
        else if (IsHovered(item)) r.DrawRoundedRect(item, 7, r.palette.hover, r.palette.border, 1);

        else r.DrawRoundedRect(item, 7, r.palette.card, r.palette.border, 1);

        constexpr float kItemPadX = 12.0f;
        constexpr float kItemPadY = 9.0f;
        constexpr float kThumbWidth = 67.0f;
        constexpr float kThumbHeight = 50.0f;
        constexpr float kItemGap = 10.0f;
        const RectF thumb{item.x + kItemPadX, item.y + kItemPadY, kThumbWidth, kThumbHeight};
        const RectF text_col{thumb.x + kThumbWidth + kItemGap, item.y + kItemPadY, std::max(0.0f, item.w - kItemPadX * 2.0f - kThumbWidth - kItemGap),
                             std::max(0.0f, item.h - kItemPadY * 2.0f)};
        r.DrawRoundedRect(thumb, 6, r.palette.plot, r.palette.border, 1);

        const RectF mini{thumb.x + kMiniPadX, thumb.y + kMiniPadY, thumb.w - kMiniPadX * 2.0f, thumb.h - kMiniPadY * 2.0f};
        switch (device.device)
        {
        case Device::Cpu: DrawLineChart(r, mini, hist.cpu_hist, times, r.palette.blue); break;
        case Device::Memory: DrawLineChart(r, mini, hist.mem_hist, times, r.palette.purple); break;
        case Device::Disk:
        {

            const auto disk = DiskTotalSeries(hist);
            DrawLineChart(r, mini, disk, times, r.palette.green, SeriesMax(disk));
            break;

        }
        default: DrawLineChart(r, mini, hist.gpu_hist, times, r.palette.orange); break;
        }

        Color name_text = r.palette.secondary;
        if (selected) name_text = r.palette.text;
        DrawTextInRect(r, RectF{text_col.x, text_col.y, text_col.w, 22}, Tr(device.label_zh, device.label_en), 15, name_text);

        std::string value_text = FormatPercent(device.value);
        if (device.device == Device::Gpu && !hist.gpu_util_available) value_text = "—";
        if (device.is_rate) value_text = FormatBytes(device.value) + "/s";
        DrawFittedText(r, {text_col.x, text_col.y + 24, text_col.w, 20}, value_text, 15, r.palette.text);
    }
}

void TaskManager::DrawCpuDetail(Frame& r, RectF rc) const
{
    const auto& cpu = cpu_;
    const auto& ov = ov_;
    const auto& hist = hist_;
    const auto times = HistoryTimes(hist);

    const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
    const float stats_height = 2.0f * stat_cell_h + kStatRowGap;
    const float x = rc.x + 4.0f;
    const float width = std::max(0.0f, rc.w - 8.0f);
    const RectF label_row{x, rc.y + 6, width, 20};
    const RectF stats{x, rc.GetBottom() - stats_height, width, stats_height};
    const float chart_y = label_row.GetBottom() + 3.0f;
    const float chart_h = std::max(0.0f, stats.y - chart_y - 53.0f) * 0.55f;
    const RectF chart{x, chart_y, width, chart_h};
    const RectF core_label_row{x, chart.GetBottom() + 23.0f, width, 20};
    const float grid_top = core_label_row.GetBottom() + 4.0f;
    const RectF grid{x, grid_top, width, std::max(0.0f, stats.y - grid_top - 10.0f)};

    DrawTextInRect(r, label_row, Tr("CPU 总体利用率", "Overall CPU utilization"), 13, r.palette.muted);
    DrawChartBlock(r, chart, hist.cpu_hist, times, r.palette.blue, "100%");
    DrawTextInRect(r, core_label_row, Tr("逻辑处理器", "Logical processors"), 13, r.palette.muted);
    DrawCoreGrid(r, grid, hist.core_hist, times, cpu.s_cores, cpu.p_cores, cpu.e_cores);

    auto cell_at = [&](int row, int column) {
        const RectF row_rc{stats.x, stats.y + (float)row * (stat_cell_h + kStatRowGap), stats.w, stat_cell_h};
        return EqualCell(row_rc, column, 4);
    };
    float cpu_utilization = 0.0f;
    if (!hist.cpu_hist.empty()) cpu_utilization = hist.cpu_hist.back().value;
    DrawStatCell(r, cell_at(0, 0), Tr("利用率", "Utilization"), FormatPercent(cpu_utilization));
    DrawStatCell(r, cell_at(0, 1), Tr("核心", "Cores"), std::to_string(cpu.physical));
    DrawStatCell(r, cell_at(0, 2), Tr("逻辑处理器", "Logical processors"), std::to_string(cpu.logical));
    DrawStatCell(r, cell_at(0, 3), Tr("进程", "Processes"), std::to_string(ov.proc_count));

    std::string core_label;
    std::string core_count;
    auto append_core = [&](int n, const char* tag) {
        if (n <= 0) return;
        if (!core_label.empty())
        {
            core_label += " / ";
            core_count += " / ";
        }
        core_label += tag;
        core_count += std::to_string(n);
    };
    append_core(cpu.s_cores, "S");
    append_core(cpu.p_cores, "P");
    append_core(cpu.e_cores, "E");
    core_label += Tr(" 核", " cores");
    DrawStatCell(r, cell_at(1, 0), Tr("L1 缓存", "L1 cache"), FormatBytes(cpu.cache.l1d));
    std::string l2 = "—";
    if (cpu.cache.l2 > 0) l2 = FormatBytes(cpu.cache.l2);
    DrawStatCell(r, cell_at(1, 1), Tr("L2 缓存", "L2 cache"), l2);

    std::string l3 = "—";
    if (cpu.cache.l3 > 0) l3 = FormatBytes(cpu.cache.l3);
    DrawStatCell(r, cell_at(1, 2), Tr("L3 缓存", "L3 cache"), l3);
    DrawStatCell(r, cell_at(1, 3), core_label, core_count);
}

void TaskManager::DrawMemoryDetail(Frame& r, RectF rc) const
{
    const auto& ov = ov_;
    const auto& hist = hist_;
    const auto c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("内存使用", "Memory usage"), 13, r.palette.muted);
    DrawChartBlock(r, c.usage, hist.mem_hist, HistoryTimes(hist), r.palette.purple, FormatBytes(ov.mem_total));

    DrawTextInRect(r, c.sub_label, Tr("内存构成", "Memory composition"), 13, r.palette.muted);
    r.DrawRoundedRect(c.bar, 3, r.palette.track);
    const double parts[] = {ov.mem_app, ov.mem_wired, ov.mem_compressed, ov.mem_cached};
    const Color colors[] = {r.palette.accent, r.palette.blue, r.palette.purple, r.palette.green};
    const double total = parts[0] + parts[1] + parts[2] + parts[3];
    float x = c.bar.x;
    for (int i = 0; i < 4; ++i)
    {
        float w = 0.0f;
        if (total > 0.0) w = c.bar.w * (float)(parts[i] / total);
        if (w > 1.0f) r.DrawRect(RectF{x, c.bar.y, w, c.bar.h}, colors[i]);
        x += w;
    }
    r.DrawRoundedOutline(c.bar, 3, r.palette.border, 1);

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    DrawStatRow(r, row(0), Tr("已使用 (已压缩)", "In use (compressed)"), Tr("可用", "Available"),
                FormatBytes(ov.mem_used) + " (" + FormatBytes(ov.mem_compressed) + ")", FormatBytes(std::max(0.0, ov.mem_total - ov.mem_used)));
    DrawStatRow(r, row(1), Tr("已提交", "Committed"), Tr("已缓存文件", "Cached files"),
                FormatBytes(ov.mem_used + ov.mem_cached) + " / " + FormatBytes(ov.mem_total), FormatBytes(ov.mem_cached));
    DrawStatRow(r, row(2), Tr("App 内存", "App memory"), Tr("联动内存", "Wired memory"), FormatBytes(ov.mem_app), FormatBytes(ov.mem_wired));
}

void TaskManager::DrawDiskDetail(Frame& r, RectF rc) const
{
    const auto& ov = ov_;
    const auto& hist = hist_;
    const auto times = HistoryTimes(hist);
    const auto c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("磁盘使用", "Disk usage"), 13, r.palette.muted);
    const float max_rate = SeriesMax(hist.disk_read_hist, hist.disk_write_hist);
    r.DrawRoundedRect(c.usage, 5, r.palette.plot);
    DrawRefLines(r, c.usage);
    DrawLineChart(r, c.usage, hist.disk_read_hist, times, r.palette.green, max_rate);
    DrawLineChart(r, c.usage, hist.disk_write_hist, times, r.palette.yellow, max_rate);
    r.DrawRoundedOutline(c.usage, 5, r.palette.border, 1);
    DrawChartLabels(r, c.usage, times, FormatBytes(max_rate) + "/s");

    DrawTextInRect(r, c.sub_label, Tr("读 / 写速率", "Read / Write rate"), 13, r.palette.muted);
    const double read = ov.disk_read_bs;
    const double write = ov.disk_write_bs;
    r.DrawRoundedRect(c.bar, 3, r.palette.track);
    if (read + write > 0.01)
    {
        const float split = (float)(read / (read + write));
        r.DrawRect(RectF{c.bar.x, c.bar.y, c.bar.w * split, c.bar.h}, r.palette.green);
        r.DrawRect(RectF{c.bar.x + c.bar.w * split, c.bar.y, c.bar.w * (1.0f - split), c.bar.h}, r.palette.yellow);
    }
    r.DrawRoundedOutline(c.bar, 3, r.palette.border, 1);

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    std::string read_text = FormatBytes(ov.disk_read_bs) + "/s";
    std::string write_text = FormatBytes(ov.disk_write_bs) + "/s";
    DrawStatRow(r, row(0), Tr("读速率", "Read"), Tr("写速率", "Write"), read_text, write_text);
    DrawStatRow(r, row(1), Tr("总速率", "Total"), Tr("容量", "Capacity"), FormatBytes(ov.disk_read_bs + ov.disk_write_bs) + "/s",
                FormatBytes(ov.disk_total));
    DrawStatRow(r, row(2), Tr("已用", "Used"), Tr("可用", "Available"), FormatBytes(std::max(0.0, ov.disk_total - ov.disk_free)),
                FormatBytes(ov.disk_free));
}

void TaskManager::DrawGpuDetail(Frame& r, RectF rc) const
{
    const auto& ov = ov_;
    const auto& gpu = gpu_;
    const auto& hist = hist_;
    const auto c = DetailColumn(rc);

    DrawTextInRect(r, c.label, Tr("GPU 使用", "GPU usage"), 13, r.palette.muted);
    DrawChartBlock(r, c.usage, hist.gpu_hist, HistoryTimes(hist), r.palette.orange, "100%");

    std::string arch = Tr("架构 · ", "Architecture · ") + gpu.arch;
    if (gpu.cores > 0) arch += std::string(Tr(" · 核心 × ", " · Cores × ")) + std::to_string(gpu.cores);
    DrawTextInRect(r, c.sub_label, arch, 13, r.palette.muted);

    r.DrawRoundedRect(c.bar, 3, r.palette.track, r.palette.border, 1);
    if (gpu.mem_bytes > 0.0)
    {
        const double frac = std::min(1.0, gpu.mem_bytes / std::max(1.0, ov.mem_total));
        r.DrawRect(RectF{c.bar.x, c.bar.y, c.bar.w * (float)frac, c.bar.h}, r.palette.orange);
    }

    auto row = [&](int index) { return RectF{c.stats.x, c.stats.y + (float)index * kMemRowH, c.stats.w, kStatLabelH + kStatGap + kStatValueH}; };
    std::string gpu_core_count = "—";
    if (gpu.cores > 0) gpu_core_count = std::to_string(gpu.cores);
    std::string gpu_utilization = "—";

    if (hist.gpu_util_available) gpu_utilization = FormatPercent(hist.gpu_util);

    DrawStatRow(r, row(0), Tr("利用率", "Utilization"), Tr("核心", "Cores"), gpu_utilization, gpu_core_count);
    DrawStatRow(r, row(1), Tr("架构", "Architecture"), Tr("显存 / 统一内存", "VRAM / Unified memory"), gpu.arch, FormatBytes(gpu.mem_bytes));
    DrawStatRow(r, row(2), Tr("名称", "Name"), Tr("图形接口", "Graphics API"), gpu.name, "Vulkan / MoltenVK");
}
