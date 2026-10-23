#pragma once

#include "core.hpp"
#include "pages.hpp"
#include "platform.hpp"
#include "renderer.hpp"
#include "system.hpp"
#include "ui.hpp"

#include <string>
#include <vector>

// 任务管理器界面：顶部横向导航栏 + 四个页面（性能 / 进程 / 设置 / 关于）。
//
// 交互是**单遍**的：页面在绘制时借助 UiFrame 直接判定悬停与点击（见 ui.hpp 的控件一节），
// 所以这里只保存页面的持久状态——不再有"绘制时存命中矩形、下一帧再命中"的两遍耦合，
// 也没有成堆的 hover_xxx_ / xxx_hit_ 成员。
// Task manager UI: a top navbar plus four pages. Interaction is single-pass: panels
// Hit-test while drawing through UiFrame, so only persistent page state lives here.

namespace platform
{
class Window;
}

class TaskManager
{
    friend struct OverviewPanel;
    friend struct ProcessesPanel;
    friend struct SettingsPanel;
    friend struct AboutPanel;

  public:
    // 构造即预热采样器并取第一份系统快照；窗口拖动与输入法定位都经 window
    // Construction warms the sampler and takes the first snapshot; window chrome goes
    // through the window reference
    explicit TaskManager(platform::Window& window);
    ~TaskManager() = default;

    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    // 窗口尺寸变化时重新布局
    // Relayout when the window size changes
    void Resize(float width, float height);

    // 每帧更新：窗口拖动、滚轮滚动、自绘搜索框的文本编辑、结束进程流程、低频数据刷新。
    // 返回本帧是否需要重绘（数据刷新、导航滑块动画进行中、光标闪烁、或悬停控件发生变化）。
    // mx/my 光标坐标；mouse_down 当前是否按住；mouse_pressed 本帧是否刚按下；
    // scroll_delta 本帧滚轮增量；keys 本帧键盘事件（供搜索框编辑）；dt 帧间隔（秒）。
    // Per-frame update: window dragging, wheel scrolling, text editing of the self-drawn
    // search box, the end-process flow and the low-frequency data refresh.
    bool Update(float mx, float my, bool mouse_down, bool mouse_pressed, double scroll_delta,
                const input::KeyEvents& keys, float dt);

    // 自绘结束进程按钮点击入口：触发结束进程确认流程。
    // Self-drawn end-process button entry: start the end-process confirmation flow.
    void OnEndButtonClicked();

    // 绘制当前页面；ui 携带本帧鼠标状态，控件据此在同帧判定悬停与点击
    // Draw the current page; ui carries this frame's pointer state for single-pass testing
    void Draw(Renderer& renderer, UiFrame& ui);

  private:
    // —— 页面 ——
    // Page kind; the order matches the top navbar items
    enum class Page
    {
        Overview,
        Processes,
        Settings,
        About
    };
    static int PageIndex(Page p)
    {
        return (int)p;
    }
    // 重新计算各区域矩形
    void Layout();
    // 顶部导航栏（红绿灯留白 / 标题 / 自绘结束按钮 / 四个导航项 / 自绘搜索框）
    void DrawNavBar(Renderer& r, UiFrame& ui);
    // 自绘搜索框（仅进程页显示）：文本编辑由 Update() 应用，这里只画并处理聚焦
    void DrawSearchField(Renderer& r, UiFrame& ui);
    // 自绘结束进程按钮（仅进程页显示）：未选中进程时禁用
    void DrawEndButton(Renderer& r, UiFrame& ui);

    // —— 每帧更新的各个步骤（拆开便于单独阅读）——
    // 消费异步事件：工具启动结果等（搜索文本不再来自外部回调，已在 update 里应用）
    bool ConsumeAsyncEvents();
    // 顶部栏按住拖动窗口
    void UpdateWindowDrag(float mx, float my, bool mouse_down, bool mouse_pressed);
    // 结束进程：SIGTERM 后的等待与"强制结束"确认
    void UpdateEndProcess(float dt);
    // 进程列表滚轮，按内容高度钳制（返回是否需要重绘）
    bool UpdateScroll(double scroll_delta);
    // 低频刷新：性能页/历史与进程列表各按设置页的间隔
    bool UpdateRefresh(float dt);
    // 导航选中白色滑块的平滑动画（返回动画是否仍在进行）
    bool UpdateNavAnimation(float dt);

    // —— 进程页动作（由面板在绘制时按点击调用）——
    void ApplySort();
    void SelectProcess(int index);

    // —— 结束进程流程 ——
    enum class EndStage
    {
        None,
        Confirm,
        ForceConfirm
    };
    int sel_pid_ = -1;                    // 选中进程 PID（用 PID 记录，避免刷新后错位）
    EndStage end_stage_ = EndStage::None; // 当前结束流程状态
    std::string end_msg_;                 // 原生确认 sheet 的消息文本
    int end_pid_ = -1;                    // 当前 sheet 对应的进程 PID
    int pending_pid_ = -1;                // 已发 SIGTERM、等待退出的进程 PID
    float pending_timer_ = 0;             // 等待计时（秒）
    static void EndConfirmDone(int choice, void* user);

    // —— 性能页状态 ——
    struct OverviewState
    {
        int dev = 0; // 选中设备：0=CPU 1=内存 2=磁盘 3=GPU
    } overview_page_;

    // —— 进程页状态 ——
    struct ProcessesPageState
    {
        float scroll = 0;             // 列表滚动偏移（像素）
        float row_h = 32;             // 进程行高
        int sort_col = 3;             // 排序列（0 名称 1 PID 2 进程名 3 CPU 4 内存 5 磁盘）
        bool sort_asc = false;        // 升序（默认 CPU 降序）
        int sel_row = -1;             // 选中行索引
        bool group_front_open = true; // 「应用」分组是否展开
        bool group_bg_open = true;    // 「后台进程」分组是否展开
        std::string search_text;      // 搜索关键字（自绘搜索框的文本）
        SearchBoxState search_box;    // 自绘搜索框状态（焦点 / 光标 / 闪烁）
        // 列表内容高度与可视高度（绘制时记录，滚轮钳制直接用它，避免在 update 里
        // 再把过滤与几何重算一遍）
        float list_content_h = 0;
        float list_view_h = 0;
    } processes_page_;

    // —— 设置页状态 ——
    struct SettingsPageState
    {
        float perf_interval = 1.0f; // 性能页/历史刷新间隔（秒）
        float proc_interval = 2.0f; // 进程列表刷新间隔（秒）
        float end_wait = 2.0f;      // 结束进程等待退出时间（秒）
    } settings_page_;

    // 关于页的 GitHub 链接（用系统浏览器打开）
    // GitHub link on the About page
    void OpenAboutLink();

    // —— 绘制簿记 ——
    // 本帧悬停控件的序号（绘制时由 UiFrame 累计）；与上一帧不同说明鼠标移到了别的
    // 控件上，需要再画一帧（悬停高亮才会跟着动）。
    // 点击也请求补一帧：点击发生在绘制期间，原生控件可用态、选项高亮等需要在下一帧
    // 才能反映新状态。
    // Hover id plus a redraw request; one id replaces per-widget hover flags.
    int last_hover_id_ = -1;
    bool redraw_request_ = false;
    bool search_box_clicked_ = false; // 本帧搜索框是否被点击（用于"点了别处就失焦"）

    // —— 窗口与布局 ——
    // 原生窗口行为（拖动 / 输入法候选框）由窗口对象提供，TaskManager 不持有它的生命周期
    // Native window behaviour comes from the window object, which TaskManager does not own
    platform::Window& window_;
    float w_ = 0, h_ = 0;
    UiLayout layout_;                   // 布局几何（各区域矩形）
    float nav_anim_ = 0;                // 导航选中滑块位置（0=性能 … kNavCount-1=关于）
    float press_mx_ = 0, press_my_ = 0; // 最近按下点（用于顶部栏拖动判定）
    bool dragging_win_ = false;         // 本帧已触发窗口拖动

    // —— 页面与系统数据 ——
    Page page_ = Page::Overview;
    sys::Sampler sampler_;
    sys::AppIconCache app_icons_;
    sys::Overview ov_;
    std::vector<sys::ProcInfo> procs_;
    sys::CpuInfo cpu_; // 硬件信息（一次性读取）
    sys::GpuInfo gpu_;
    History hist_;         // 历史曲线数据层
    Charts charts_{hist_}; // 图表绘制模块
    OverviewPanel overview_panel_{*this};
    ProcessesPanel processes_panel_{*this};
    SettingsPanel settings_panel_{*this};
    AboutPanel about_panel_{*this};
    float refresh_timer_ = 0; // 距离上次性能页/历史刷新的时间（秒）
    float proc_timer_ = 0;    // 距离上次进程列表刷新的时间（秒）
};
