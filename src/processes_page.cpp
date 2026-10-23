// processes_page.cpp - 进程页（仿 visual_ui 的一职责一文件）

#include "owl_monitor_internal.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

using ::sys::Tr;

// 界面语言翻译帮助（由 system.hpp 提供，跟随系统语言）

// 进程页面板：表头 + 分组列表 + 滚动条。
// Processes panel: header, grouped list and scrollbar.

void ProcessesPanel::Draw(Renderer& r, UiFrame& ui)
{
    TaskManager& tm = owner_;
    auto& layout_ = tm.layout_;
    auto& procs_ = tm.procs_;
    auto& hist_ = tm.hist_;
    auto& ov_ = tm.ov_;
    auto& sort_col_ = tm.processes_page_.sort_col;
    auto& sort_asc_ = tm.processes_page_.sort_asc;
    auto& search_text_ = tm.processes_page_.search_text;
    auto& scroll_ = tm.processes_page_.scroll;
    auto& row_h_ = tm.processes_page_.row_h;
    auto& group_front_open_ = tm.processes_page_.group_front_open;
    auto& group_bg_open_ = tm.processes_page_.group_bg_open;
    auto& sel_proc_row_ = tm.processes_page_.sel_row;

    const float x0 = layout_.content.x, w = layout_.content.w;

    // 表格六列：名称占剩余宽度，其余列固定；左右各 24 点内边距
    // Six columns: the name fills the rest, the others are fixed; 24-point side padding
    auto col_rects = [&](float y) {
        constexpr float kPadX = 24.0f;
        constexpr float kFixedWidths[5] = {60.0f, 180.0f, 90.0f, 110.0f, 80.0f};
        std::vector<Rect> out(6);
        float x = x0 + kPadX;
        const float name_width =
            std::max(0.0f, w - kPadX * 2.0f -
                               (kFixedWidths[0] + kFixedWidths[1] + kFixedWidths[2] + kFixedWidths[3] +
                                kFixedWidths[4]));
        out[0] = Rect{x, y, name_width, row_h_};
        x += name_width;
        for (int i = 0; i < 5; ++i)
        {
            out[(std::size_t)i + 1] = Rect{x, y, kFixedWidths[i], row_h_};
            x += kFixedWidths[i];
        }
        return out;
    };

    double cpu_avg = 0;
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
            cpu_avg = sum / n;
    }
    double total_disk = 0;
    for (auto& p : procs_)
        total_disk += p.disk_read_bs + p.disk_write_bs;

    const float head_top = layout_.content.y;
    const Rect head{x0, head_top, w, row_h_};
    // 表头与 Total 行都固定在内容区顶部，只有下面的进程分组参与滚动；两行紧贴
    // The header and the Total row stay pinned at the top; only the groups below scroll,
    // and the two rows touch each other.
    const Rect total_row{x0, head.y + row_h_, w, row_h_};
    auto draw_head_bar = [&]() {
        r.DrawRect(head, kHeadBg);
        auto hd = col_rects(head.y);
        const char* col_names[6] = {Tr("名称", "Name"),           "PID",
                                    Tr("进程名", "Process name"), "CPU",
                                    Tr("内存", "Memory"),         Tr("磁盘", "Disk")};
        for (int c = 0; c < 6; ++c)
        {
            std::string label = col_names[c];
            if (c == sort_col_)
                label += sort_asc_ ? " ▲" : " ▼";
            DrawTextInRect(r, hd[c], label, 14, kSubText, c == 0 ? 0 : 1);
        }
    };
    draw_head_bar();
    auto hd = col_rects(head.y);
    for (int c = 0; c < 6; ++c)
    {
        // 点表头列：首次从大到小（降序），再次点击切换升/降
        if (UiTest(ui, hd[c]).click)
        {
            if (sort_col_ == c)
                sort_asc_ = !sort_asc_;
            else
            {
                sort_col_ = c;
                sort_asc_ = false;
            }
            tm.ApplySort();
        }
    }

    double max_cpu = 0, max_mem = 0;
    for (auto& p : procs_)
    {
        if (p.cpu_percent > max_cpu)
            max_cpu = p.cpu_percent;
        if (p.mem_bytes > max_mem)
            max_mem = p.mem_bytes;
    }

    std::string q = search_text_;
    for (char& ch : q)
        ch = (char)std::tolower((unsigned char)ch);
    std::vector<int> front_idx, bg_idx;
    for (int i = 0; i < (int)procs_.size(); ++i)
    {
        if (!search_text_.empty())
        {
            // 关键字同时匹配可执行名、应用显示名与 PID
            // The keyword matches the executable name, the display name and the PID
            std::string nm = procs_[i].name;
            std::string dn = procs_[i].display_name;
            for (char& ch : nm)
                ch = (char)std::tolower((unsigned char)ch);
            for (char& ch : dn)
                ch = (char)std::tolower((unsigned char)ch);
            if (nm.find(q) == std::string::npos && dn.find(q) == std::string::npos &&
                std::to_string(procs_[i].pid).find(search_text_) == std::string::npos)
                continue;
        }
        (procs_[i].is_app ? front_idx : bg_idx).push_back(i);
    }

    // Total 行紧贴表头固定在顶部，不参与滚动
    // The Total row sits directly under the header and never scrolls
    {
        r.DrawRect(total_row, kRowAltBg);
        auto cl = col_rects(total_row.y);
        DrawTextInRect(r, cl[0], Tr("总计", "Total"), 14, kText, 0);
        DrawTextInRect(r, cl[3], FormatPercent(cpu_avg), 14, kText, 1);
        DrawTextInRect(r, cl[4], FormatPercent(ov_.mem_percent), 14, kText, 1);
        DrawTextInRect(r, cl[5], FormatBytes(total_disk) + "/s", 14, kText, 1);
    }

    const float group_h = 32;
    const float list_top = total_row.y + row_h_;
    const float list_height = std::max(0.0f, layout_.content.h - (list_top - layout_.content.y) - 8);
    const Rect list_rc{x0, list_top, w, list_height};
    r.SetScissor(list_rc);
    r.DrawRect(list_rc, kRowBg); // 整块列表背景（浅色），其余行只画深色交替，减少矩形数

    // 鼠标在列表区内才做行的命中测试：否则“表头/分组”的点击会同时命中被裁掉的行
    // Rows are only Hit-tested while the pointer is inside the clipped list area
    const bool over_list = Hit(list_rc, ui.mx, ui.my);

    auto draw_group_header = [&](const Rect& rc, const std::string& label, bool open) {
        r.DrawRect(rc, kHeadBg);
        // 展开箭头用线段画，避免字体缺 U+25B6 时显示成方框叉
        // The chevron is drawn with lines so a missing glyph cannot turn into tofu
        constexpr float kGroupPad = 10.0f;
        const Rect arrow_rc{rc.x + kGroupPad, rc.y, 20.0f, rc.h};
        const Rect label_rc{arrow_rc.x + 22.0f, rc.y, std::max(0.0f, rc.w - 42.0f), rc.h};
        const float cx = arrow_rc.GetCenterX();
        const float cy = arrow_rc.GetCenterY();
        if (open)
        {
            r.DrawLine(Point{cx - 4.0f, cy - 2.0f}, Point{cx, cy + 2.0f}, kSubText, 1.5f);
            r.DrawLine(Point{cx, cy + 2.0f}, Point{cx + 4.0f, cy - 2.0f}, kSubText, 1.5f);
        }
        else
        {
            r.DrawLine(Point{cx - 2.0f, cy - 4.0f}, Point{cx + 2.0f, cy}, kSubText, 1.5f);
            r.DrawLine(Point{cx + 2.0f, cy}, Point{cx - 2.0f, cy + 4.0f}, kSubText, 1.5f);
        }
        DrawTextInRect(r, label_rc, label, 14, kText, 0);
    };

    auto draw_proc_row = [&](const sys::ProcInfo& p, int gi, float ry, int row_no) {
        const Rect row{x0, ry, w, row_h_};
        // 单遍交互：点在行上就选中该进程（列表区外的行不参与命中）
        if (over_list && UiTest(ui, row).click)
            tm.SelectProcess(gi);
        const bool sel = (gi == sel_proc_row_);
        if (sel)
            r.DrawRect(row, kSelBg);
        else if (row_no & 1)
            r.DrawRect(row, kRowAltBg); // 偶数行沿用整块背景，只画深色行
        auto cl = col_rects(ry);
        // 名称单元格：左边距 12，图标 16 + 间距 8，名称占剩余宽度；不再画行首箭头，
        // 避免字体缺 U+25B6 时在图标前显示一个方框叉。
        // Name cell: 12-point inset, 16-point icon + 8 gap, name fills. The old row arrow
        // is gone so a missing glyph can no longer show as tofu before the icon.
        constexpr float kNamePadLeft = 12.0f;
        constexpr float kIconWidth = 16.0f;
        constexpr float kIconGap = 8.0f;
        const Rect icon_rc{cl[0].x + kNamePadLeft, cl[0].y + (cl[0].h - kIconWidth) * 0.5f, kIconWidth,
                           kIconWidth};
        const Rect name_rc{icon_rc.x + kIconWidth + kIconGap, cl[0].y,
                           std::max(0.0f, cl[0].w - kNamePadLeft - kIconWidth - kIconGap), cl[0].h};
        const uint32_t* icon_px = nullptr;
        int iw = 0, ih = 0;
        if (tm.app_icons_.IconFor((int)p.pid, icon_px, iw, ih))
            r.DrawIcon(icon_rc, icon_px, iw, ih);
        else
            r.DrawRoundedRect(icon_rc, 4, p.is_app ? kAccent : kSubText);
        if (p.frontmost)
        {
            const float dot = 7.0f;
            r.DrawRoundedRectEx(Rect{icon_rc.x + icon_rc.w - dot + 2, icon_rc.y - 3, dot, dot}, 3.5f,
                                3.5f, 3.5f, 3.5f, kGreen);
        }
        const bool missing = p.name.empty() && p.display_name.empty();
        const char* na = "N/A";
        // 「名称」列：应用显示名（localizedName）优先，无则退回可执行名
        // Name column: app display name first, falling back to the executable name
        DrawTextInRect(r, name_rc, missing ? na : (p.display_name.empty() ? p.name : p.display_name), 14,
                       kText, 0);
        DrawTextInRect(r, cl[1], std::to_string(p.pid), 13, kSubText, 1);
        // 「进程名」列：可执行名
        DrawTextInRect(r, cl[2], missing ? na : p.name, 13, kDimText, 1);
        {
            const float t = max_cpu > 0 ? (float)std::min(1.0, p.cpu_percent / max_cpu) : 0.0f;
            if (!missing && t > 0.01f)
            {
                Color fc = UsageColor(std::min(1.0, p.cpu_percent / 100.0));
                r.DrawRect(cl[3], Color{fc.r, fc.g, fc.b, t * 0.75f});
            }
            DrawTextInRect(r, cl[3], missing ? na : FormatPercent(p.cpu_percent), 13, kText, 1);
        }
        {
            const float t = max_mem > 0 ? (float)std::min(1.0, p.mem_bytes / max_mem) : 0.0f;
            if (!missing && t > 0.01f)
                r.DrawRect(cl[4], Color{0.255f, 0.608f, 0.980f, t * 0.75f});
            DrawTextInRect(r, cl[4], missing ? na : FormatBytes(p.mem_bytes), 13, kSubText, 1);
        }
        DrawTextInRect(r, cl[5], missing ? na : FormatBytes(p.disk_read_bs + p.disk_write_bs) + "/s", 13,
                       kDimText, 1);
    };

    float yy = list_rc.y - scroll_;
    int row_no = 0; // 列表行的显示序号（用于行背景交替，不随进程排序索引变化）
    {
        const Rect grp{x0, yy, w, group_h};
        if (UiTest(ui, grp).click)
            group_front_open_ = !group_front_open_;
        draw_group_header(
            grp, std::string(Tr("应用", "Apps")) + " (" + std::to_string(front_idx.size()) + ")",
            group_front_open_);
        yy += group_h;
        if (group_front_open_)
            for (int gi : front_idx)
            {
                if (yy + row_h_ > list_rc.y && yy < list_rc.y + list_rc.h)
                    draw_proc_row(procs_[gi], gi, yy, row_no);
                ++row_no;
                yy += row_h_;
            }
    }
    {
        const Rect grp{x0, yy, w, group_h};
        if (UiTest(ui, grp).click)
            group_bg_open_ = !group_bg_open_;
        draw_group_header(grp,
                          std::string(Tr("后台进程", "Background processes")) + " (" +
                              std::to_string(bg_idx.size()) + ")",
                          group_bg_open_);
        yy += group_h;
        if (group_bg_open_)
            for (int gi : bg_idx)
            {
                if (yy + row_h_ > list_rc.y && yy < list_rc.y + list_rc.h)
                    draw_proc_row(procs_[gi], gi, yy, row_no);
                ++row_no;
                yy += row_h_;
            }
    }

    {
        const float list_h = list_rc.h;
        // 只有分组头 + 进程行参与滚动，表头与 Total 行已固定在顶部
        // Only group headers and process rows scroll; the header and Total row are pinned
        const float content_h = row_h_ * ((group_front_open_ ? (float)front_idx.size() : 0.0f) +
                                          (group_bg_open_ ? (float)bg_idx.size() : 0.0f)) +
                                2.0f * group_h;
        const float max_scroll = std::max(0.0f, content_h - list_h);
        // 把内容高度与可视高度留给 UpdateScroll 做滚轮钳制（避免重复算过滤与几何）
        tm.processes_page_.list_content_h = content_h;
        tm.processes_page_.list_view_h = list_h;
        if (max_scroll > 0.5f)
        {
            const float track_w = 4.0f;
            const float track_x = x0 + w - 10.0f;
            r.DrawRoundedRect(Rect{track_x, list_rc.y, track_w, list_h}, 2, kTrack);
            const float thumb_h = std::max(24.0f, list_h * (list_h / content_h));
            const float t = std::min(1.0f, scroll_ / max_scroll);
            const float thumb_y = list_rc.y + (list_h - thumb_h) * t;
            r.DrawRoundedRect(Rect{track_x, thumb_y, track_w, thumb_h}, 2, kSubText);
        }
    }
    r.ClearScissor();
}
