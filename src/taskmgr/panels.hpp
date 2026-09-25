#pragma once

#include "render/renderer.hpp"
#include "taskmgr/widgets.hpp"
#include "types/rect.hpp"

struct TaskManager;

// 页面面板：每个页面一个结构体，绘制时通过 UiFrame 直接判定悬停/点击
// （单遍交互），不再把命中矩形留给下一帧的 update 消费。
// One struct per page; panels hit-test while drawing through UiFrame.

// 性能页面板：设备列表 + 选中设备详情绘制。
// Overview panel: draws the device list and the selected device detail.
struct OverviewPanel {
    TaskManager& owner_;
    explicit OverviewPanel(TaskManager& o) : owner_(o) {}
    void draw(Renderer& r, UiFrame& ui);
private:
    void draw_device_list(Renderer& r, UiFrame& ui);
    void draw_device_detail(Renderer& r, Rect rc);
};

// 进程页面板：表头 + 分组列表 + 滚动条绘制；表头/分组/行的点击在此就地处理。
// Processes panel: header, grouped list and scrollbar; clicks are handled right here.
struct ProcessesPanel {
    TaskManager& owner_;
    explicit ProcessesPanel(TaskManager& o) : owner_(o) {}
    void draw(Renderer& r, UiFrame& ui);
};

// 设置页面板：刷新间隔、结束进程等待时间、外观与工具卡片。
// Settings panel: refresh intervals, end-process wait, appearance and the tools card.
struct SettingsPanel {
    TaskManager& owner_;
    explicit SettingsPanel(TaskManager& o) : owner_(o) {}
    void draw(Renderer& r, UiFrame& ui);
};

// 关于页面板：应用信息、技术栈与运行环境。
// About panel: application info, tech stack and runtime environment.
struct AboutPanel {
    TaskManager& owner_;
    explicit AboutPanel(TaskManager& o) : owner_(o) {}
    void draw(Renderer& r, UiFrame& ui);
};
