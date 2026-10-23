// overview_page.cpp - 性能页（仿 visual_ui 的一职责一文件）

#include "owl_monitor_internal.hpp"

#include <algorithm>
#include <string>
#include <vector>

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）
using ::sys::Tr;

namespace
{
// 详情列的五个水平分区：标签 / 大图 / 次标签 / 构成条 / 统计区。
// 列宽都是 rc 宽度减去左右内边距，行高是固定常量，大图吃掉剩余高度。
// The five horizontal bands of a detail column: label, chart, sub-label, bar and stats.
// The width is rc minus fixed padding; heights are constants and the chart takes the rest.
struct DetailColumnRects
{
    Rect label;
    Rect usage;
    Rect sub_label;
    Rect bar;
    Rect stats;
};

DetailColumnRects DetailColumn(const Rect& rc, float usage_margin_bottom)
{
    constexpr float kPadLeft = 4.0f;
    constexpr float kPadTop = 6.0f;
    constexpr float kPadRight = 4.0f;
    constexpr float kLabelHeight = 20.0f;
    constexpr float kLabelGap = 4.0f;
    constexpr float kSubLabelHeight = 18.0f;
    constexpr float kSubLabelGap = 4.0f;
    constexpr float kBarHeight = 28.0f;
    constexpr float kBarGap = 18.0f;
    const float x = rc.x + kPadLeft;
    const float width = std::max(0.0f, rc.w - kPadLeft - kPadRight);
    float y = rc.y + kPadTop;

    DetailColumnRects out;
    out.label = Rect{x, y, width, kLabelHeight};
    y += kLabelHeight + kLabelGap;
    const float fixed_below =
        kSubLabelHeight + kSubLabelGap + kBarHeight + kBarGap + (float)(3 * kMemRowH);
    out.usage = Rect{x, y, width, std::max(0.0f, (rc.y + rc.h) - y - fixed_below - usage_margin_bottom)};
    y = out.usage.y + out.usage.h + usage_margin_bottom;
    out.sub_label = Rect{x, y, width, kSubLabelHeight};
    y += kSubLabelHeight + kSubLabelGap;
    out.bar = Rect{x, y, width, kBarHeight};
    y += kBarHeight + kBarGap;
    out.stats = Rect{x, y, width, (float)(3 * kMemRowH)};
    return out;
}

// 把一行等分成 count 格，取第 index 格
// Split a row into equal cells and return cell index
Rect EqualCell(const Rect& row, int index, int count)
{
    if (count <= 0)
        return row;
    const float cell_width = row.w / (float)count;
    return Rect{row.x + (float)index * cell_width, row.y, cell_width, row.h};
}
} // namespace

// 性能页面板：设备列表 + 选中设备详情。
// Overview panel: device list plus the selected device detail.

void OverviewPanel::Draw(Renderer& r, UiFrame& ui)
{
    int& dev_sel_ = owner_.overview_page_.dev;
    auto& cpu_ = owner_.cpu_;
    auto& ov_ = owner_.ov_;
    auto& gpu_ = owner_.gpu_;
    auto& layout_ = owner_.layout_;

    // 无标题栏：设备列表直接绘制；详情区顶部自绘设备名小标题
    DrawDeviceList(r, ui);
    std::string dev_title = dev_sel_ == 0   ? cpu_.model
                            : dev_sel_ == 1 ? FormatBytes(ov_.mem_total)
                            : dev_sel_ == 2 ? Tr("磁盘", "Disk")
                                            : gpu_.name;
    DrawTextInRect(r, Rect{layout_.dev_detail.x, layout_.dev_detail.y, layout_.dev_detail.w, 40},
                   dev_title, 36, kText, 0);
    DrawDeviceDetail(r, Rect{layout_.dev_detail.x, layout_.dev_detail.y + 36, layout_.dev_detail.w,
                             layout_.dev_detail.h - 36});
}

void OverviewPanel::DrawDeviceList(Renderer& r, UiFrame& ui)
{
    auto& hist_ = owner_.hist_;
    auto& ov_ = owner_.ov_;
    auto& layout_ = owner_.layout_;
    int& dev_sel_ = owner_.overview_page_.dev;
    auto& charts_ = owner_.charts_;

    const char* names[4] = {"CPU", Tr("内存", "Memory"), Tr("磁盘", "Disk"), "GPU"};
    // CPU 当前值：取所有逻辑核平均；无数据则显示 0
    double cpu_t = 0;
    if (!hist_.core_hist.empty())
    {
        double sum = 0;
        int n = 0;
        for (auto& c : hist_.core_hist)
        {
            if (!c.empty())
            {
                sum += c.back();
                ++n;
            }
        }
        if (n)
            cpu_t = sum / n;
    }
    const double mem_t = ov_.mem_percent;
    const double disk_t = ov_.disk_read_bs + ov_.disk_write_bs; // 磁盘总速率（B/s）
    const double gpu_t = hist_.gpu_util;
    const double cur[4] = {cpu_t, mem_t, disk_t, gpu_t};

    for (int i = 0; i < 4; ++i)
    {
        const Rect it = layout_.dev_items[i];
        // 单遍交互：点击就在这一帧落到状态上
        if (UiTest(ui, it).click)
            dev_sel_ = i;
        const bool sel = (i == dev_sel_);
        if (sel)
            r.DrawRoundedRect(it, 8, kSelBg);
        if (sel)
            r.DrawRoundedRectEx(Rect{it.x, it.y + 8, 3, it.h - 16}, 1.5f, 1.5f, 1.5f, 1.5f, kAccent);

        // 项内几何：左右 12 / 上下 9，缩略图 88×52，右侧文字列占剩余宽度
        // Item geometry: 12-point side / 9-point vertical padding, 88x52 thumbnail, text fills
        constexpr float kItemPadX = 12.0f;
        constexpr float kItemPadY = 9.0f;
        constexpr float kThumbWidth = 88.0f;
        constexpr float kThumbHeight = 52.0f;
        constexpr float kItemGap = 12.0f;
        const Rect thumb{it.x + kItemPadX, it.y + kItemPadY, kThumbWidth, kThumbHeight};
        const Rect text_col{thumb.x + kThumbWidth + kItemGap, it.y + kItemPadY,
                            std::max(0.0f, it.w - kItemPadX * 2.0f - kThumbWidth - kItemGap),
                            std::max(0.0f, it.h - kItemPadY * 2.0f)};
        r.DrawRoundedRect(thumb, 6, kBoxBg);
        r.DrawRoundedOutline(thumb, 6, kBorder, 1);
        // 缩略图内迷你曲线：图元内边距（命名常量）
        const Rect mini{thumb.x + kMiniPadX, thumb.y + kMiniPadY, thumb.w - kMiniPadX * 2,
                        thumb.h - kMiniPadY * 2};
        if (i == 0)
        {
            // CPU 迷你曲线：整合所有逻辑核历史为总体
            std::vector<float> agg;
            if (!hist_.core_hist.empty())
            {
                const size_t n = hist_.core_hist[0].size();
                agg.resize(n, 0);
                int cnt = 0;
                for (auto& ch : hist_.core_hist)
                {
                    if ((int)ch.size() != (int)n)
                        continue;
                    for (size_t k = 0; k < n; ++k)
                        agg[k] += ch[k];
                    ++cnt;
                }
                if (cnt > 1)
                    for (auto& v : agg)
                        v /= (float)cnt;
            }
            charts_.DrawAreaLine(r, mini, agg, kBlue);
        }
        else if (i == 1)
        {
            charts_.DrawAreaLine(r, mini, hist_.mem_hist, kPurple);
        }
        else if (i == 2)
        {
            // 磁盘迷你曲线：读 + 写速率合并
            std::vector<float> dsum;
            const size_t n = std::max(hist_.disk_read_hist.size(), hist_.disk_write_hist.size());
            dsum.resize(n, 0);
            for (size_t k = 0; k < hist_.disk_read_hist.size(); ++k)
                dsum[k] += hist_.disk_read_hist[k];
            for (size_t k = 0; k < hist_.disk_write_hist.size(); ++k)
                dsum[k] += hist_.disk_write_hist[k];
            charts_.DrawRateLine(r, mini, dsum, kGreen);
        }
        else
        {
            charts_.DrawAreaLine(r, mini, hist_.gpu_hist, kOrange);
        }

        // 右侧文字列：设备名 22 点高，空 3 点，当前值 20 点高
        // Text column: 22-point name, 3-point gap, 20-point current value
        const Rect name_rc{text_col.x, text_col.y, text_col.w, 22.0f};
        const Rect value_rc{text_col.x, text_col.y + 25.0f, text_col.w, 20.0f};
        DrawTextInRect(r, name_rc, names[i], 15, sel ? kText : kSubText, 0);
        // 磁盘项显示速率，其余显示百分比
        DrawTextInRect(r, value_rc, i == 2 ? FormatBytes(cur[i]) + "/s" : FormatPercent(cur[i]), 14,
                       kText, 0);
    }
}

void OverviewPanel::DrawDeviceDetail(Renderer& r, Rect rc)
{
    int& dev_sel_ = owner_.overview_page_.dev;
    auto& cpu_ = owner_.cpu_;
    auto& ov_ = owner_.ov_;
    auto& gpu_ = owner_.gpu_;
    auto& hist_ = owner_.hist_;
    auto& charts_ = owner_.charts_;

    if (dev_sel_ == 0)
    {
        // ===== CPU 详情：标签 + 核心网格（每个核带滚动网格）+ 底部统计 =====
        const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
        const float stats_height = 2.0f * stat_cell_h + kStatRowGap;
        const float detail_x = rc.x + 4.0f;
        const float detail_width = std::max(0.0f, rc.w - 8.0f);
        const Rect label_row{detail_x, rc.y + 6.0f, detail_width, 20.0f};
        const Rect stats{detail_x, rc.y + rc.h - stats_height, detail_width, stats_height};
        const Rect grid{detail_x, label_row.y + 24.0f, detail_width,
                        std::max(0.0f, stats.y - 20.0f - (label_row.y + 24.0f))};

        // 标签行：左侧说明 320 点，右侧 "..." 26 点
        // Label row: 320-point caption on the left, 26-point ellipsis on the right
        const Rect caption{label_row.x, label_row.y, std::min(320.0f, label_row.w), label_row.h};
        const Rect ellipsis{label_row.x + label_row.w - 26.0f, label_row.y, 26.0f, label_row.h};
        DrawTextInRect(r, caption, Tr("% 过去 60 秒的使用率", "% utilization over the past 60 s"), 13,
                       kDimText, 0);
        DrawTextInRect(r, ellipsis, "...", 16, kDimText, 2);

        const int total = cpu_.s_cores + cpu_.p_cores + cpu_.e_cores;
        charts_.DrawCoreGrid(r, grid, total, cpu_.s_cores, cpu_.p_cores);

        // 统计区：两行、每行四等分
        // Stats: two rows of four equal cells
        auto cell_at = [&](int row, int column) {
            const Rect row_rc{stats.x, stats.y + (float)row * (stat_cell_h + kStatRowGap), stats.w,
                              stat_cell_h};
            return EqualCell(row_rc, column, 4);
        };
        auto stat = [&](const Rect& cell, const std::string& label, const std::string& val) {
            DrawTextInRect(r, Rect{cell.x, cell.y, cell.w, kStatLabelH}, label, 13, kDimText, 0);
            DrawTextInRect(r, Rect{cell.x, cell.y + kStatLabelH + kStatGap, cell.w, kStatValueH}, val,
                           20, kText, 0);
        };
        stat(cell_at(0, 0), Tr("利用率", "Utilization"),
             FormatPercent(hist_.cpu_hist.empty() ? 0 : hist_.cpu_hist.back()));
        stat(cell_at(0, 1), Tr("核心", "Cores"), std::to_string(cpu_.physical));
        stat(cell_at(0, 2), Tr("逻辑处理器", "Logical processors"), std::to_string(cpu_.logical));
        stat(cell_at(0, 3), Tr("进程", "Processes"), std::to_string(ov_.proc_count));
        std::string core_label, core_count;
        auto append_core = [&](int n, const char* tag) {
            if (n <= 0)
                return;
            if (!core_label.empty())
            {
                core_label += " / ";
                core_count += " / ";
            }
            core_label += tag;
            core_count += std::to_string(n);
        };
        append_core(cpu_.s_cores, "S");
        append_core(cpu_.p_cores, "P");
        append_core(cpu_.e_cores, "E");
        core_label += Tr(" 核", " cores");
        stat(cell_at(1, 0), Tr("L1 缓存", "L1 cache"), FormatBytes(cpu_.cache.l1d));
        stat(cell_at(1, 1), Tr("L2 缓存", "L2 cache"),
             cpu_.cache.l2 > 0 ? FormatBytes(cpu_.cache.l2) : "—");
        stat(cell_at(1, 2), Tr("L3 缓存", "L3 cache"),
             cpu_.cache.l3 > 0 ? FormatBytes(cpu_.cache.l3) : "—");
        stat(cell_at(1, 3), core_label, core_count);
    }
    else if (dev_sel_ == 1)
    {
        // ===== 内存详情：标签 / 大图 / 次标签 / 构成条 / 三行统计 =====
        const DetailColumnRects c = DetailColumn(rc, 26.0f);
        const Rect usage_label = c.label, usage = c.usage, comp_label = c.sub_label, comp = c.bar,
                   stats = c.stats;
        DrawTextInRect(r, usage_label, Tr("内存使用", "Memory usage"), 13, kDimText, 0);

        r.DrawRoundedRect(usage, 2, kBoxBg);
        charts_.DrawRefLines(r, usage, (int)hist_.mem_hist.size());
        charts_.DrawAreaLine(r, usage, hist_.mem_hist, kPurple);
        DrawTextInRect(r, Rect{usage.x + usage.w - 80, usage.y - 4, 76, 18}, FormatBytes(ov_.mem_total),
                       12, kText, 2);
        DrawTextInRect(r, Rect{usage.x, usage.y + usage.h + 2, 100, 16}, Tr("60 秒", "60 s"), 11,
                       kDimText, 0);
        DrawTextInRect(r, Rect{usage.x + usage.w - 30, usage.y + usage.h + 2, 30, 16}, "0", 11, kDimText,
                       2);

        DrawTextInRect(r, comp_label, Tr("内存构成", "Memory composition"), 13, kDimText, 0);
        const float mt = (float)std::max(1.0, ov_.mem_total);
        const float fApp = (float)(ov_.mem_app / mt), fWired = (float)(ov_.mem_wired / mt);
        const float fComp = (float)(ov_.mem_compressed / mt), fCached = (float)(ov_.mem_cached / mt);
        r.DrawRoundedRect(comp, 3, kTrack);
        // 四段按占用比例分 comp 的宽度
        // Four segments split comp proportionally
        const float ratios[4] = {fApp, fWired, fComp, fCached};
        const float ratio_total = fApp + fWired + fComp + fCached;
        const Color seg_cols[4] = {kAccent, kBlue, kPurple, kGreen};
        float seg_x = comp.x;
        for (int s = 0; s < 4; ++s)
        {
            const float seg_w = ratio_total > 0.0f ? comp.w * ratios[s] / ratio_total : 0.0f;
            const Rect segment{seg_x, comp.y, seg_w, comp.h};
            if (segment.w > 1.0f)
                r.DrawRect(segment, seg_cols[s]);
            seg_x += seg_w;
        }
        r.DrawRoundedOutline(comp, 3, kBorder, 1);

        const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
        auto memstat = [&](const Rect& cell, const std::string& label, const std::string& val) {
            DrawTextInRect(r, Rect{cell.x, cell.y, cell.w, kStatLabelH}, label, 13, kDimText, 0);
            DrawTextInRect(r, Rect{cell.x, cell.y + kStatLabelH + kStatGap, cell.w, kStatValueH}, val,
                           20, kText, 0);
        };
        auto mem_row = [&](int row, const std::string& a, const std::string& b, const std::string& va,
                           const std::string& vb) {
            const Rect row_rc{stats.x, stats.y + (float)row * kMemRowH, stats.w, stat_cell_h};
            memstat(EqualCell(row_rc, 0, 2), a, va);
            memstat(EqualCell(row_rc, 1, 2), b, vb);
        };
        mem_row(0, Tr("已使用 (已压缩)", "In use (compressed)"), Tr("可用", "Available"),
                FormatBytes(ov_.mem_used) + " (" + FormatBytes(ov_.mem_compressed) + ")",
                FormatBytes(std::max(0.0, ov_.mem_total - ov_.mem_used)));
        mem_row(1, Tr("已提交", "Committed"), Tr("已缓存文件", "Cached files"),
                FormatBytes(ov_.mem_used + ov_.mem_cached) + " / " + FormatBytes(ov_.mem_total),
                FormatBytes(ov_.mem_cached));
        mem_row(2, Tr("App 内存", "App memory"), Tr("联动内存", "Wired memory"),
                FormatBytes(ov_.mem_app), FormatBytes(ov_.mem_wired));
    }
    else if (dev_sel_ == 2)
    {
        // ===== 磁盘详情：标签 / 速率图 / 次标签 / 读写条 / 三行统计 =====
        const DetailColumnRects c = DetailColumn(rc, 26.0f);
        const Rect usage_label = c.label, usage = c.usage, comp_label = c.sub_label, comp = c.bar,
                   stats = c.stats;
        DrawTextInRect(r, usage_label, Tr("磁盘使用", "Disk usage"), 13, kDimText, 0);

        r.DrawRoundedRect(usage, 2, kBoxBg);
        charts_.DrawRefLines(r, usage, (int)hist_.disk_read_hist.size());
        charts_.DrawRateLine(r, usage, hist_.disk_read_hist, kGreen);
        charts_.DrawRateLine(r, usage, hist_.disk_write_hist, kYellow);
        // 右上角显示该序列（读+写合并）的历史最大值
        float disk_max = 0;
        for (float v : hist_.disk_read_hist)
            disk_max = std::max(disk_max, v);
        for (float v : hist_.disk_write_hist)
            disk_max = std::max(disk_max, v);
        DrawTextInRect(r, Rect{usage.x + usage.w - 100, usage.y - 4, 96, 18},
                       FormatBytes(disk_max) + "/s", 12, kText, 2);
        DrawTextInRect(r, Rect{usage.x, usage.y + usage.h + 2, 100, 16}, Tr("60 秒", "60 s"), 11,
                       kDimText, 0);

        DrawTextInRect(r, comp_label, Tr("读 / 写速率", "Read / Write rate"), 13, kDimText, 0);
        const float rd = (float)ov_.disk_read_bs, wv = (float)ov_.disk_write_bs;
        const float tot = rd + wv;
        r.DrawRoundedRect(comp, 3, kTrack);
        if (tot > 0.01f)
        {
            const float fr = rd / tot;
            r.DrawRect(Rect{comp.x, comp.y, comp.w * fr, comp.h}, kGreen);
            r.DrawRect(Rect{comp.x + comp.w * fr, comp.y, comp.w * (1.0f - fr), comp.h}, kYellow);
        }
        r.DrawRoundedOutline(comp, 3, kBorder, 1);

        const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
        auto diskstat = [&](const Rect& cell, const std::string& label, const std::string& val) {
            DrawTextInRect(r, Rect{cell.x, cell.y, cell.w, kStatLabelH}, label, 13, kDimText, 0);
            DrawTextInRect(r, Rect{cell.x, cell.y + kStatLabelH + kStatGap, cell.w, kStatValueH}, val,
                           20, kText, 0);
        };
        auto disk_row = [&](int row, const std::string& a, const std::string& b, const std::string& va,
                            const std::string& vb) {
            const Rect row_rc{stats.x, stats.y + (float)row * kMemRowH, stats.w, stat_cell_h};
            diskstat(EqualCell(row_rc, 0, 2), a, va);
            diskstat(EqualCell(row_rc, 1, 2), b, vb);
        };
        disk_row(0, Tr("读速率", "Read"), Tr("写速率", "Write"), FormatBytes(ov_.disk_read_bs) + "/s",
                 FormatBytes(ov_.disk_write_bs) + "/s");
        disk_row(1, Tr("总速率", "Total"), Tr("容量", "Capacity"),
                 FormatBytes(ov_.disk_read_bs + ov_.disk_write_bs) + "/s", FormatBytes(ov_.disk_total));
        disk_row(2, Tr("已用", "Used"), Tr("可用", "Available"),
                 FormatBytes(std::max(0.0, ov_.disk_total - ov_.disk_free)), FormatBytes(ov_.disk_free));
    }
    else
    {
        // ===== GPU 详情：标签 / 使用图 / 架构 / 显存条 / 三行统计 =====
        const DetailColumnRects c = DetailColumn(rc, 26.0f);
        const Rect info_label = c.label, usage = c.usage, hw_label = c.sub_label, comp = c.bar,
                   stats = c.stats;
        DrawTextInRect(r, info_label, Tr("GPU 使用", "GPU usage"), 13, kDimText, 0);

        r.DrawRoundedRect(usage, 2, kBoxBg);
        charts_.DrawRefLines(r, usage, (int)hist_.gpu_hist.size());
        charts_.DrawAreaLine(r, usage, hist_.gpu_hist, kOrange);
        DrawTextInRect(r, Rect{usage.x + usage.w - 80, usage.y - 4, 76, 18},
                       FormatPercent(hist_.gpu_util), 12, kText, 2);
        DrawTextInRect(r, Rect{usage.x, usage.y + usage.h + 2, 100, 16}, Tr("60 秒", "60 s"), 11,
                       kDimText, 0);
        DrawTextInRect(r, Rect{usage.x + usage.w - 30, usage.y + usage.h + 2, 30, 16}, "0", 11, kDimText,
                       2);

        DrawTextInRect(r, hw_label,
                       std::string(Tr("架构 · ", "Architecture · ")) + gpu_.arch +
                           (gpu_.cores > 0 ? std::string(Tr(" · 核心 × ", " · Cores × ")) +
                                                 std::to_string(gpu_.cores)
                                           : ""),
                       13, kDimText, 0);

        r.DrawRoundedRect(comp, 3, kTrack);
        r.DrawRoundedOutline(comp, 3, kBorder, 1);
        const double gpu_mem = gpu_.mem_bytes;
        if (gpu_mem > 0)
        {
            const double frac = std::min(1.0, gpu_mem / std::max(1.0, ov_.mem_total));
            r.DrawRect(Rect{comp.x, comp.y, comp.w * (float)frac, comp.h}, kOrange);
        }

        const float stat_cell_h = kStatLabelH + kStatGap + kStatValueH;
        auto gpustat = [&](const Rect& cell, const std::string& label, const std::string& val) {
            DrawTextInRect(r, Rect{cell.x, cell.y, cell.w, kStatLabelH}, label, 13, kDimText, 0);
            DrawTextInRect(r, Rect{cell.x, cell.y + kStatLabelH + kStatGap, cell.w, kStatValueH}, val,
                           20, kText, 0);
        };
        auto gpu_row = [&](int row, const std::string& a, const std::string& b, const std::string& va,
                           const std::string& vb) {
            const Rect row_rc{stats.x, stats.y + (float)row * kMemRowH, stats.w, stat_cell_h};
            gpustat(EqualCell(row_rc, 0, 2), a, va);
            gpustat(EqualCell(row_rc, 1, 2), b, vb);
        };
        gpu_row(0, Tr("利用率", "Utilization"), Tr("核心", "Cores"), FormatPercent(hist_.gpu_util),
                gpu_.cores > 0 ? std::to_string(gpu_.cores) : "—");
        gpu_row(1, Tr("架构", "Architecture"), Tr("显存 / 统一内存", "VRAM / Unified memory"), gpu_.arch,
                FormatBytes(gpu_.mem_bytes));
        gpu_row(2, Tr("名称", "Name"), Tr("图形接口", "Graphics API"), gpu_.name, "Metal");
    }
}
