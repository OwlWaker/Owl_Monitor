#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <vk_window_lib/application.hpp>

#include "system.hpp"

using Color = vk_window_lib::Color;
using RectF = vk_window_lib::Rect;
class Frame;

enum class EditAction
{
    InsertText,
    Backspace,
    Delete,
    Left,
    Right,
    Home,
    End,
    Escape,
    Enter
};

struct EditEvent
{
    EditAction action;
    std::string text{};
};

double ScrollDelta(const vk_window_lib::WindowEvent& event);
std::optional<EditEvent> GetEditEvent(const vk_window_lib::WindowEvent& event);

enum class ProcessColumn
{
    DisplayName,
    Pid,
    ProcessName,
    Cpu,
    Memory,
    Disk,
    Count
};

// Splits the sampled process list into Apps/Background groups and records the peak values and total disk rate used by the table.
struct ProcessTableData
{
    std::vector<int> app_indices;
    std::vector<int> background_indices;
    double peak_cpu = 0;
    double peak_memory = 0;
    double peak_disk_rate = 0;
    double total_disk_rate = 0;
};

ProcessTableData BuildProcessTableData(const std::vector<ProcInfo>& processes, const std::string& search_text);

// Sorts the process list in place by one table column.
void SortProcesses(std::vector<ProcInfo>& processes, ProcessColumn column, bool ascending);

// Applies a wheel delta to the process list offset and clamps it to the scrollable range.
float ApplyProcessListScroll(float scroll, double scroll_delta, float content_h, float view_h);

// Matches a sampled process by PID and start time; a reused PID does not count as the same process.
bool ContainsProcessIdentity(const std::vector<ProcInfo>& processes, ProcessIdentity identity);

bool TakeRefreshTick(double now, double interval, double& deadline);

enum class EndStage
{
    None,
    Confirm,
    WaitingForExit,
    ForceConfirm
};

// End-process state machine. The caller supplies the native dialogs and signal calls, so the transitions can run without a window.
class EndProcessFlow
{
  public:
    enum class Request
    {
        None,
        Confirm,
        ForceConfirm,
        ShowError
    };

    struct Step
    {
        Request request = Request::None;
        int error = 0;
        int error_pid = 0;
        ProcessIdentity clear_selection;
        bool redraw = false;
    };

    Step Begin(ProcessIdentity selected);
    Step Confirm(int choice, double now, int (*terminate)(ProcessIdentity, int, int*));
    Step Tick(double now, double wait_seconds, bool (*exists)(ProcessIdentity));
    std::optional<double> Deadline(double wait_seconds) const;

    EndStage Stage() const
    {
        return stage_;
    }

    ProcessIdentity EndProcess() const
    {
        return end_process_;
    }

  private:
    EndStage stage_ = EndStage::None;
    ProcessIdentity end_process_;
    double pending_since_ = 0.0;
};

vk_window_lib::WindowOptions CreateWindowOptions();

// Time-series data shown in the overview charts.
struct History
{
    static constexpr int kHist = 60;

    struct Sample
    {
        double time;
        float value;
    };
    using Series = std::vector<Sample>;

    std::vector<Series> core_hist;
    Series cpu_hist;
    Series mem_hist;
    Series gpu_hist;
    Series disk_read_hist;
    Series disk_write_hist;
    float gpu_util = 0;
    bool gpu_util_available = false;

    static void Push(Series& history, Sample sample)
    {
        if (history.size() >= static_cast<std::size_t>(kHist)) history.erase(history.begin());

        history.push_back(sample);
    }

    static void PushSmooth(Series& history, Sample sample)
    {
        constexpr float kAlpha = 0.5f;

        if (!history.empty()) sample.value = kAlpha * sample.value + (1.0f - kAlpha) * history.back().value;

        Push(history, sample);
    }
};

constexpr int kNavCount = 4;

// Text and numeric formatting helpers.
void DrawTextInRect(Frame& r, RectF rc, std::string_view text, float size, Color color,
                    vk_window_lib::TextAlign align = vk_window_lib::TextAlign::Left);
std::string FormatBytes(double bytes);
std::string FormatPercent(double v);

struct SearchBoxState
{
    bool focused = false;
    int caret = 0;
    double blink_deadline = 0;
    bool caret_on = true;
};

struct SearchBoxEdit
{
    bool redraw = false;
    bool text_changed = false;
};

void DrawSearchBox(Frame& r, RectF box, std::string_view query, std::string_view placeholder, const SearchBoxState& st);
inline constexpr double kCaretBlinkPeriod = 0.53;
SearchBoxEdit SearchBoxApplyKey(const EditEvent& key, std::string& text, SearchBoxState& st, double now);
bool SearchBoxTick(SearchBoxState& st, double now);

// Shared page and card geometry.
constexpr float kPagePadX = 22;
constexpr float kPagePadY = 12;
constexpr float kPageTitleH = 50;
constexpr float kPageTitleSize = 30;
constexpr float kMaxCardW = 760;
constexpr float kCardPadX = 16;
constexpr float kCardPadY = 8;
constexpr float kCardTitleH = 28;
constexpr float kCardGap = 10;

void DrawPageTitle(Frame& r, const RectF& content, const char* zh, const char* en);

struct UiLayout
{
    RectF content;
    RectF top_title;
    RectF top_search;
    RectF process_table;
    RectF end_button;
    RectF nav[kNavCount];
    bool compact_nav = false;

    void Compute(float w, float h);
};

enum class Device
{
    Cpu,
    Memory,
    Disk,
    Gpu,
    Count
};

// Owns application state and coordinates sampling, input, and page rendering.
class TaskManager
{
  public:
    explicit TaskManager(vk_window_lib::Window& window);
    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    bool Resize(vk_window_lib::Size size);

    void HandleEvent(const vk_window_lib::WindowEvent& event);
    void Update(double now);
    bool DrawFrame();
    double NextDeadline() const;
    void RequestFullRedraw();

  private:
    enum class Page
    {
        Overview,
        Processes,
        Settings,
        About
    };

    enum class Action
    {
        None,
        Navigate,
        Search,
        EndProcess,
        SelectDevice,
        SortProcesses,
        ToggleProcessGroup,
        SelectProcess,
        SetPerformanceInterval,
        SetProcessInterval,
        SetEndWait,
        ToggleGlass,
        ResetSettings,
        OpenProject
    };

    struct Hit
    {
        Action action = Action::None;
        RectF bounds;
        std::size_t index = 0;
    };

    Hit HitTest(vk_window_lib::Point point) const;
    Hit HitOverview(vk_window_lib::Point point) const;
    Hit HitProcesses(vk_window_lib::Point point) const;
    Hit HitSettings(vk_window_lib::Point point) const;
    Hit HitAbout(vk_window_lib::Point point) const;
    void SetPointer(std::optional<vk_window_lib::Point> point);
    void HandleClick(vk_window_lib::Point point, double now);
    void HandleSearchKey(const vk_window_lib::WindowEvent& event);
    void SetSearchFocus(bool focused, double now = 0.0);
    bool IsHovered(RectF rect) const;
    void Invalidate(RectF rect);

    void DrawContents(Frame& r) const;
    void DrawNavigation(Frame& r) const;
    void DrawTitleBar(Frame& r) const;
    void DrawEndButton(Frame& r) const;

    void DrawOverview(Frame& r) const;
    void DrawDeviceList(Frame& r, RectF list) const;
    void DrawCpuDetail(Frame& r, RectF rc) const;
    void DrawMemoryDetail(Frame& r, RectF rc) const;
    void DrawDiskDetail(Frame& r, RectF rc) const;
    void DrawGpuDetail(Frame& r, RectF rc) const;

    struct ProcessGroup
    {
        RectF header;
        const std::vector<int>& process_indices;
        bool is_open;
        std::string_view label;
    };

    RectF ProcessListRect() const;
    RectF ProcessTotalRect() const;
    float ProcessListHeight() const;
    std::array<ProcessGroup, 2> ProcessGroups(RectF list) const;
    void ClampProcessScroll();
    void RebuildProcessTable();
    void ActivateProcessControl(Hit hit);
    void DrawProcesses(Frame& r) const;
    void DrawProcessHeader(Frame& r) const;
    void DrawProcessTotalRow(Frame& r, double disk) const;
    void DrawProcessGroup(Frame& r, RectF list, const ProcessGroup& group) const;
    void DrawProcessRow(Frame& r, RectF row, const ProcInfo& process, bool hovered) const;
    void DrawProcessScrollBar(Frame& r, RectF list, float content_h) const;
    void PrepareProcessIcons(const Frame& frame);
    void ActivateSettingsControl(Hit hit, double now);
    void DrawSettings(Frame& r) const;
    void DrawAbout(Frame& r) const;
    void OpenProject();

    bool HasLiquidGlass() const;
    void SetLiquidGlass(bool enabled);

    void UpdateScroll(double scroll_delta);
    void UpdatePerformanceHistory();
    double ProcessRefreshInterval() const;
    void RefreshProcesses();

    void ApplySort();
    void SelectProcess(std::size_t index);
    bool CanEndProcess() const;
    void ApplyEndStep(const EndProcessFlow::Step& step);
    void ShowEndConfirmation(EndStage stage);

    ProcessIdentity selected_process_;
    EndProcessFlow end_flow_;
    static void EndConfirmDone(int choice, void* user);

    struct ProcessesPageState
    {
        float scroll = 0;
        ProcessColumn sort_column = ProcessColumn::Cpu;
        bool sort_ascending = false;
        bool apps_group_open = true;
        bool background_group_open = true;
        std::string search_text;
        SearchBoxState search_box;
        ProcessTableData table;
    } processes_page_;

    struct SettingsPageState
    {
        float perf_interval = 1.0f;
        float proc_interval = 2.0f;
        float end_wait = 2.0f;
    } settings_page_;

    Device overview_dev_ = Device::Cpu;

    vk_window_lib::Window& window_;
    const std::string os_version_;
    vk_window_lib::Size layout_size_{};
    UiLayout layout_;

    Page page_ = Page::Overview;
    Sampler sampler_;
    struct AppIconCache
    {
        ProcessIdentity process;
        vk_window_lib::Texture texture;
    };
    std::unordered_map<int, AppIconCache> app_icons_;
    Overview ov_;
    std::vector<ProcInfo> procs_;
    CpuInfo cpu_;
    GpuInfo gpu_;
    History hist_;
    std::optional<vk_window_lib::Point> pointer_;
    std::optional<RectF> damage_;
    bool full_redraw_request_ = true;
    bool dark_mode_ = false;
    bool process_page_visible_ = false;
    double performance_deadline_ = 0.0;
    double process_deadline_ = 0.0;
};
