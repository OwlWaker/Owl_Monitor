#pragma once

#include "types/rect.hpp"
#include <vector>

// 顶部导航项个数（性能 / 进程 / 设置 / 关于），与 TaskManager::Page 的个数一致
// Number of top nav items, matching the number of TaskManager::Page values
constexpr int kNavCount = 4;

// 布局几何层：集中管理所有由弹性容器推导出的区域矩形。
// 只根据窗口点尺寸计算分区，不依赖绘制 / 输入 / 系统数据。
// Layout geometry: owns every region rect derived by the flex containers.
// It depends only on the window point size, not on drawing / input / system data.
struct UiLayout {
    Rect sidebar;                 // 顶部导航栏（整条）
    Rect content;                 // 导航栏下方的内容区
    // 顶栏内的元素（自左向右）：红绿灯留白 / 标题 / 结束进程按钮 / 导航项 / 搜索框
    // Top-bar elements: traffic-light gap, title, end-process button, nav items, search field
    Rect top_title;
    Rect top_endbtn;
    Rect top_search;
    // 顶部导航项：0 性能 / 1 进程 / 2 设置 / 3 关于（顺序与 TaskManager::Page 一致）
    // Top nav items: 0 performance, 1 processes, 2 settings, 3 about
    Rect nav[kNavCount];
    Rect dev_list;                // 性能页设备列表区
    Rect dev_detail;              // 性能页设备详情区
    std::vector<Rect> dev_items;  // 设备列表项矩形（用于点击/悬停）

    // 第 index 个导航项的矩形（越界时退回首项，便于安全索引）
    // Rect of nav item `index`, clamped to the first item for safety
    const Rect& nav_at(int index) const { return nav[(index >= 0 && index < kNavCount) ? index : 0]; }

    // 根据窗口点尺寸计算所有分区
    // Compute all regions from the window point size
    void compute(float w, float h);
};
