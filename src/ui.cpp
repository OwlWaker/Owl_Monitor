// ui.cpp - 主题、绘制工具与顶部布局（ui.hpp 中不属于控件/图表的部分）。
// Theme, drawing helpers and chrome layout from ui.hpp.

#include "system.hpp"
#include "ui.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

// —— 当前配色定义与系统深浅色同步 ——
// Active palette definitions, refreshed from the macOS system appearance
Color kNavBg, kCardBg, kBorder, kShadow, kRowBg, kRowAltBg, kHeadBg, kSelBg, kText, kSubText, kDimText,
    kAccent, kHoverBg, kTrack, kBlue, kGreen, kSColor, kYellow, kOrange, kRed, kPurple, kBoxBg, kDivider,
    kRefLine;

namespace theme
{
void Update()
{
    // 系统外观读取在 environment.mm（那里隔离了 CoreFoundation 的 Point/Rect）
    const bool dark = sys::SystemDarkMode();
    if (dark)
    {
        kNavBg = kNavBgDark;
        kCardBg = kCardBgDark;
        kBorder = kBorderDark;
        kShadow = kShadowDark;
        kRowBg = kRowBgDark;
        kRowAltBg = kRowAltBgDark;
        kHeadBg = kHeadBgDark;
        kSelBg = kSelBgDark;
        kText = kTextDark;
        kSubText = kSubTextDark;
        kDimText = kDimTextDark;
        kAccent = kAccentDark;
        kHoverBg = kHoverBgDark;
        kTrack = kTrackDark;
        kBlue = kBlueDark;
        kGreen = kGreenDark;
        kSColor = kSColorDark;
        kYellow = kYellowDark;
        kOrange = kOrangeDark;
        kRed = kRedDark;
        kPurple = kPurpleDark;
        kBoxBg = kBoxBgDark;
        kDivider = kDividerDark;
        kRefLine = kRefLineDark;
    }
    else
    {
        kNavBg = kNavBgLight;
        kCardBg = kCardBgLight;
        kBorder = kBorderLight;
        kShadow = kShadowLight;
        kRowBg = kRowBgLight;
        kRowAltBg = kRowAltBgLight;
        kHeadBg = kHeadBgLight;
        kSelBg = kSelBgLight;
        kText = kTextLight;
        kSubText = kSubTextLight;
        kDimText = kDimTextLight;
        kAccent = kAccentLight;
        kHoverBg = kHoverBgLight;
        kTrack = kTrackLight;
        kBlue = kBlueLight;
        kGreen = kGreenLight;
        kSColor = kSColorLight;
        kYellow = kYellowLight;
        kOrange = kOrangeLight;
        kRed = kRedLight;
        kPurple = kPurpleLight;
        kBoxBg = kBoxBgLight;
        kDivider = kDividerLight;
        kRefLine = kRefLineLight;
    }
}
} // namespace theme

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

// 布局：顶部横向导航栏 + 下方内容区；导航栏内排列四个导航项，
// 性能页在内容区再分设备列表（左）与详情（右）。
// 所有矩形都直接按窗口宽高和固定间距计算，不依赖布局引擎。
// Layout: top navbar + content below; the top bar holds four nav items, and the
// performance page splits the content into a device list and a detail area. Every
// rect is derived directly from the window width/height and fixed gaps.
void UiLayout::Compute(float w, float h)
{
    sidebar = Rect{0, 0, w, kTopNavH};
    content = Rect{0, kTopNavH, w, std::max(0.0f, h - kTopNavH)};

    // 顶部栏：自左到右 红绿灯留白 / 标题 / 结束进程按钮 / 导航项 / 搜索框
    // Top bar, left to right: traffic-light gap, title, end button, nav items, search
    constexpr float kBarPadY = 4.0f;
    constexpr float kBarPadRight = 8.0f;
    constexpr float kBarGap = 10.0f;
    constexpr float kTrafficWidth = 72.0f;
    constexpr float kTitleWidth = 120.0f;
    constexpr float kEndButtonWidth = 110.0f;
    constexpr float kSearchWidth = 220.0f;
    const float bar_height = kTopNavH - kBarPadY * 2.0f;

    float x = kTrafficWidth + kBarGap;
    top_title = Rect{x, kBarPadY, kTitleWidth, bar_height};
    x += kTitleWidth + kBarGap;
    top_endbtn = Rect{x, kBarPadY, kEndButtonWidth, bar_height};
    x += kEndButtonWidth + kBarGap;

    // 搜索框钉在右侧，导航项占据两者之间的剩余空间；窗口过窄时导航区收成零宽
    // The search box is pinned right; nav items take the space between the two
    const float nav_left = x;
    const float search_x = std::max(nav_left + kBarGap, w - kBarPadRight - kSearchWidth);
    const float search_width = std::max(0.0f, w - kBarPadRight - search_x);
    top_search = Rect{search_x, kBarPadY, search_width, bar_height};
    const float nav_width = std::max(0.0f, search_x - kBarGap - nav_left);

    // 四个导航项等宽等距，整体在导航区内居中
    // Four equal nav items, centered in the nav region
    constexpr float kNavGap = 4.0f;
    const float nav_total = (float)kNavCount * kNavItemW + (float)(kNavCount - 1) * kNavGap;
    const float nav_start = nav_left + std::max(0.0f, (nav_width - nav_total) * 0.5f);
    for (int i = 0; i < kNavCount; ++i)
        nav[i] = Rect{nav_start + (float)i * (kNavItemW + kNavGap), kBarPadY, kNavItemW, bar_height};

    // 性能页内容：设备列表固定 224 点，详情占满剩余宽度；左右内边距 12 / 20
    // Performance content: fixed 224-point device list, detail fills the rest
    constexpr float kContentPadLeft = 12.0f;
    constexpr float kContentPadRight = 20.0f;
    constexpr float kContentPadTop = 8.0f;
    constexpr float kContentPadBottom = 20.0f;
    constexpr float kContentGap = 16.0f;
    constexpr float kDeviceListWidth = 224.0f;
    const float content_x = content.x + kContentPadLeft;
    const float content_y = content.y + kContentPadTop;
    const float content_w = std::max(0.0f, content.w - kContentPadLeft - kContentPadRight);
    const float content_h = std::max(0.0f, content.h - kContentPadTop - kContentPadBottom);
    dev_list = Rect{content_x, content_y, kDeviceListWidth, content_h};
    dev_detail = Rect{content_x + kDeviceListWidth + kContentGap, content_y,
                      std::max(0.0f, content_w - kDeviceListWidth - kContentGap), content_h};

    // 设备列表项：左右各 8 点内边距、项间 6 点、每项 72 点高
    // Device items: 8-point side padding, 6-point gap, 72 points tall
    constexpr float kDevicePad = 8.0f;
    constexpr float kDeviceGap = 6.0f;
    constexpr float kDeviceItemHeight = 72.0f;
    dev_items.resize(4);
    for (std::size_t i = 0; i < dev_items.size(); ++i)
    {
        dev_items[i] = Rect{dev_list.x + kDevicePad,
                            dev_list.y + kDevicePad + (float)i * (kDeviceItemHeight + kDeviceGap),
                            std::max(0.0f, dev_list.w - kDevicePad * 2.0f), kDeviceItemHeight};
    }
}
