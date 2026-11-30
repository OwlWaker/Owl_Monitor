#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <vk_window_lib/application.hpp>

#include "input.hpp"
#include "system.hpp"

using Color = vk_window_lib::Color;
using RectF = vk_window_lib::Rect;
class Frame;

namespace owl_detail
{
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

struct ProcessTableData;
}

vk_window_lib::WindowOptions CreateWindowOptions();

// Time-series data shown in the overview charts.
struct History
{
    static constexpr int kHist = 60;

    std::vector<std::vector<float>> core_hist;
    std::vector<float> cpu_hist;
    std::vector<float> mem_hist;
    std::vector<float> gpu_hist;
    std::vector<float> disk_read_hist;
    std::vector<float> disk_write_hist;
    float gpu_util = 0;

    static void Push(std::vector<float>& h, float v)
    {
        if (h.size() >= static_cast<std::size_t>(kHist)) h.erase(h.begin());

        h.push_back(v);
    }

    static void PushSmooth(std::vector<float>& h, float v)
    {
        constexpr float kAlpha = 0.5f;
        if (!h.empty()) v = kAlpha * v + (1.0f - kAlpha) * h.back();
        Push(h, v);
    }
};


constexpr int kNavCount = 4;

// Text and numeric formatting helpers.
void DrawTextInRect(Frame& r, RectF rc, std::string_view text, float size, Color color,
                    vk_window_lib::TextAlign align = vk_window_lib::TextAlign::Left);
std::string FormatBytes(double bytes);
std::string FormatPercent(double v);

// Pointer state passed into one UI frame.
struct UiFrame
{
    float mx = 0, my = 0;
    bool pressed = false;
    bool clicked = false;
    int next_id = 0;
    int hover_id = -1;
};

struct UiHit
{
    bool hover = false;
    bool click = false;
};

UiHit UiTest(UiFrame& ui, RectF box);

// Reusable controls and their state.
bool DrawSecondaryButton(Frame& r, UiFrame& ui, RectF box, const std::string& label);
bool DrawLinkButton(Frame& r, UiFrame& ui, RectF box, const std::string& label);
int DrawSegments(Frame& r, UiFrame& ui, RectF box, const std::vector<std::string>& labels, int selected);
int DrawOptionRow(Frame& r, UiFrame& ui, Color label_color, RectF row, const std::string& label, const std::vector<std::string>& options,
                  int selected);
void DrawInfoRow(Frame& r, Color label_color, Color value_color, RectF row, const std::string& label, const std::string& value);

struct SearchBoxState
{
    bool focused = false;
    int caret = 0;
    float blink = 0;
    bool caret_on = true;
};

bool DrawSearchBox(Frame& r, UiFrame& ui, RectF box, const std::string& text, const std::string& placeholder, SearchBoxState& st);
bool SearchBoxApplyKeys(const input::KeyEvents& keys, std::string& text, SearchBoxState& st);
bool SearchBoxTick(SearchBoxState& st, float dt);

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

void DrawCard(Frame& r, RectF box);
void DrawCardTitle(Frame& r, RectF rc, const char* zh, const char* en);
std::vector<RectF> CardRows(const RectF& card, int rows, float row_h);
std::vector<RectF> LayoutCards(const RectF& content, const std::vector<float>& heights, float card_w);
float CardHeight(int rows, float row_h);
void DrawPageTitle(Frame& r, const RectF& content, const char* zh, const char* en);

// Overview chart renderer.
struct Charts
{
    History& hist;

    explicit Charts(History& h) : hist(h) {}

    void DrawCoreGrid(Frame& r, RectF area, int s_cores, int p_cores, int e_cores);
    void DrawAreaLine(Frame& r, RectF box, const std::vector<float>& data, Color line);
    void DrawRateLine(Frame& r, RectF box, const std::vector<float>& data, Color line, float max_value);
    void DrawRefLines(Frame& r, RectF box);

  private:
    void DrawCoreBox(Frame& r, RectF box, int core_index, Color c);
};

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

class TaskManager;

enum class Device
{
    Cpu,
    Memory,
    Disk,
    Gpu,
    Count
};

struct OverviewPanel
{
    TaskManager& owner_;

    explicit OverviewPanel(TaskManager& o) : owner_(o) {}

    void Draw(Frame& r, UiFrame& ui);

  private:
    void DrawDeviceList(Frame& r, UiFrame& ui, RectF list);
    void DrawCpuDetail(Frame& r, RectF rc);
    void DrawMemoryDetail(Frame& r, RectF rc);
    void DrawDiskDetail(Frame& r, RectF rc);
    void DrawGpuDetail(Frame& r, RectF rc);
};

struct ProcessesPanel
{
    TaskManager& owner_;

    explicit ProcessesPanel(TaskManager& o) : owner_(o) {}

    void Draw(Frame& r, UiFrame& ui);

  private:
    struct Group
    {
        const std::vector<int>& process_indices;
        bool& is_open;
        std::string_view label;
    };

    void DrawHeader(Frame& r, UiFrame& ui);
    void DrawTotalRow(Frame& r, double disk);
    void DrawProcessGroup(Frame& r, UiFrame& ui, RectF list, bool pointer_over_list, float& y, const Group& group,
                          const owl_detail::ProcessTableData& table_data);
    void DrawProcessRow(Frame& r, UiFrame& ui, const sys::ProcInfo& process, int index, float y, bool pointer_over_list,
                        const owl_detail::ProcessTableData& table_data);
    void DrawScrollBar(Frame& r, RectF list, float content_h);
};

struct SettingsPanel
{
    TaskManager& owner_;

    explicit SettingsPanel(TaskManager& o) : owner_(o) {}

    void Draw(Frame& r, UiFrame& ui);
};

struct AboutPanel
{
    TaskManager& owner_;

    explicit AboutPanel(TaskManager& o) : owner_(o) {}

    void Draw(Frame& r, UiFrame& ui);
};

// Owns application state and coordinates sampling, input, and page rendering.
class TaskManager
{
    friend struct OverviewPanel;
    friend struct ProcessesPanel;
    friend struct SettingsPanel;
    friend struct AboutPanel;

  public:
    explicit TaskManager(vk_window_lib::Window& window);
    ~TaskManager() = default;

    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    bool Resize(vk_window_lib::Size size);

    bool Update(double scroll_delta, const input::KeyEvents& keys, float dt);
    bool DrawFrame(UiFrame ui);

  private:
    enum class Page
    {
        Overview,
        Processes,
        Settings,
        About
    };

    bool DrawContents(Frame& r, UiFrame& ui);
    void DrawNavigation(Frame& r, UiFrame& ui);
    void DrawTitleBar(Frame& r);
    bool DrawSearchField(Frame& r, UiFrame& ui);
    void DrawEndButton(Frame& r, UiFrame& ui);
    bool HasLiquidGlass() const;
    void SetLiquidGlass(bool enabled);

    void UpdateEndProcess(float dt);
    bool UpdateScroll(double scroll_delta);
    bool UpdateRefresh(float dt);
    void UpdatePerformanceHistory();
    void RefreshProcesses();

    void ApplySort();
    void SelectProcess(int index);
    void OnEndButtonClicked();

    enum class EndStage
    {
        None,
        Confirm,
        ForceConfirm
    };
    sys::ProcessIdentity selected_process_;
    EndStage end_stage_ = EndStage::None;
    std::string end_msg_;
    sys::ProcessIdentity end_process_;
    sys::ProcessIdentity pending_process_;
    int last_hover_id_ = -1;
    bool redraw_request_ = false;
    float pending_timer_ = 0;
    float refresh_timer_ = 0;
    float proc_timer_ = 0;
    static void EndConfirmDone(int choice, void* user);

    struct ProcessesPageState
    {
        float scroll = 0;
        owl_detail::ProcessColumn sort_column = owl_detail::ProcessColumn::Cpu;
        bool sort_ascending = false;
        bool apps_group_open = true;
        bool background_group_open = true;
        std::string search_text;
        SearchBoxState search_box;

        float list_content_h = 0;
        float list_view_h = 0;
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
    sys::Sampler sampler_;
    struct AppIconCache
    {
        sys::ProcessIdentity process;
        vk_window_lib::Texture texture;
    };
    std::unordered_map<int, AppIconCache> app_icons_;
    sys::Overview ov_;
    std::vector<sys::ProcInfo> procs_;
    sys::CpuInfo cpu_;
    sys::GpuInfo gpu_;
    History hist_;
    Charts charts_{hist_};
    OverviewPanel overview_panel_{*this};
    ProcessesPanel processes_panel_{*this};
    SettingsPanel settings_panel_{*this};
    AboutPanel about_panel_{*this};
};
