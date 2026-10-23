// draw_util.cpp - 绘制工具（仿 visual_ui 的一职责一文件）

#include "ui.hpp"

#include <cstdio>
#include <string>

// 通用工具：矩形内文本、进度条、命中测试、字节/百分比格式化。
// Generic helpers: text in rect, progress bar, Hit test, byte/percent formatting.

// 在矩形内绘制文本，支持左/中/右对齐并垂直居中
// Draw text inside a rect with horizontal alignment and vertical centering
void DrawTextInRect(Renderer& r, Rect rc, const std::string& s, float size, Color c, int align)
{
    if (s.empty() || rc.w <= 0)
        return;
    const float tw = r.GetTextWidth(s.c_str(), size);
    float ascent = 0, descent = 0;
    r.GetTextMetrics(size, ascent, descent);
    float tx = rc.x;
    if (align == 1)
        tx = rc.x + (rc.w - tw) * 0.5f;
    else if (align == 2)
        tx = rc.x + rc.w - tw;
    const float ty = rc.y + rc.h * 0.5f - (ascent + descent) * 0.5f;
    r.DrawText(tx, ty, s.c_str(), c, size);
}

// 进度条：轨道 + 按比例填充
// Progress bar: track plus proportional fill
void DrawBar(Renderer& r, Rect rect, float t, Color fill, Color track)
{
    r.DrawRoundedRect(rect, rect.h * 0.5f, track);
    const float fw = rect.w * (t < 0 ? 0 : t > 1 ? 1 : t);
    if (fw > 2)
        r.DrawRoundedRect(Rect{rect.x, rect.y, fw, rect.h}, rect.h * 0.5f, fill);
}

// 命中测试：点是否落在矩形内
// Hit test: is the point inside the rect
bool Hit(const Rect& r, float mx, float my)
{
    return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
}

// 字节数格式化：B / KB / MB / GB / TB
// Format bytes into a human readable string
std::string FormatBytes(double bytes)
{
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = bytes;
    int i = 0;
    while (v >= 1024 && i < 4)
    {
        v /= 1024;
        ++i;
    }
    char buf[32];
    if (i == 0)
        std::snprintf(buf, sizeof buf, "%.0f %s", v, units[i]);
    else
        std::snprintf(buf, sizeof buf, "%.1f %s", v, units[i]);
    return buf;
}

// 百分比格式化：保留一位小数并加 %
// Format a percentage with one decimal and a percent sign
std::string FormatPercent(double v)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.1f%%", v);
    return buf;
}
