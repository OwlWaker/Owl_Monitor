// chrome_layout.cpp - 布局（仿 visual_ui 的一职责一文件）

#include "ui.hpp"

#include <algorithm>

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
