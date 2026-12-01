

#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "owl_monitor.hpp"
#include "ui_internal.hpp"

static int g_failures = 0;

#define CHECK(condition)                                                                                                                             \
    do                                                                                                                                               \
    {                                                                                                                                                \
        if (!(condition))                                                                                                                            \
        {                                                                                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                                \
            ++g_failures;                                                                                                                            \
        }                                                                                                                                            \
    }                                                                                                                                                \
    while (0)

#define CHECK_NEAR(actual, expected, epsilon)                                                                                                        \
    do                                                                                                                                               \
    {                                                                                                                                                \
        const double a = (actual);                                                                                                                   \
        const double e = (expected);                                                                                                                 \
        if (std::fabs(a - e) > (epsilon))                                                                                                            \
        {                                                                                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s = %.6f, expected %.6f\n", __FILE__, __LINE__, #actual, a, e);                                       \
            ++g_failures;                                                                                                                            \
        }                                                                                                                                            \
    }                                                                                                                                                \
    while (0)

static void CheckRect()
{
    const RectF rect{10.0f, 20.0f, 30.0f, 40.0f};
    CHECK(rect.GetCenterX() == 25.0f);
    CHECK(rect.GetCenterY() == 40.0f);
    CHECK(rect.Contains(10.0f, 20.0f));
    CHECK(rect.Contains(39.9f, 59.9f));
    CHECK(!rect.Contains(40.0f, 60.0f));
}

static void CheckColor()
{
    const Color translucent = vk_window_lib::MakeColor(128.0f / 255.0f, 64.0f / 255.0f, 32.0f / 255.0f, 0.25f);
    CHECK_NEAR(translucent.r, 128.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.g, 64.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.b, 32.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.a, 0.25, 1e-6);
}

static void CheckHistory()
{
    History::Series history;
    for (int i = 0; i < History::kHist + 10; ++i)
    {
        History::Push(history, {static_cast<double>(i), static_cast<float>(i)});
    }
    CHECK(history.size() == (std::size_t)History::kHist);
    CHECK_NEAR(history.front().time, 10.0, 1e-6);
    CHECK_NEAR(history.back().value, (float)(History::kHist + 9), 1e-6);

    History::Series smooth = {{1.0, 10.0f}};
    History::PushSmooth(smooth, {2.0, 20.0f});
    History::PushSmooth(smooth, {7.0, 25.0f});
    CHECK_NEAR(smooth[1].time - smooth[0].time, 1.0, 1e-6);
    CHECK_NEAR(smooth[2].time - smooth[1].time, 5.0, 1e-6);
    CHECK_NEAR(smooth[1].value, 15.0f, 1e-6);
    CHECK_NEAR(smooth[2].value, 20.0f, 1e-6);
}

static void CheckFormatting()
{
    CHECK(FormatBytes(0.0) == "0 B");
    CHECK(FormatBytes(1023.0) == "1023 B");
    CHECK(FormatBytes(1024.0) == "1.0 KB");
    CHECK(FormatBytes(1536.0) == "1.5 KB");
    CHECK(FormatBytes(1024.0 * 1024.0) == "1.0 MB");
    CHECK(FormatBytes(1024.0 * 1024.0 * 1024.0) == "1.0 GB");
    CHECK(FormatPercent(0.0) == "0.0%");
    CHECK(FormatPercent(12.34) == "12.3%");
    CHECK(FormatPercent(100.0) == "100.0%");
}

static void CheckLayout()
{
    UiLayout wide;
    wide.Compute(1200.0f, 800.0f);
    CHECK(!wide.compact_nav);
    CHECK(wide.content.x > 0.0f);
    CHECK(wide.content.GetRight() <= 1200.0f);
    CHECK(wide.content.GetBottom() <= 800.0f);
    CHECK(wide.top_search.GetRight() <= 1200.0f);
    CHECK(wide.process_table.w > 0.0f);
    CHECK(wide.process_table.h > 0.0f);
    CHECK(wide.process_table.GetBottom() <= wide.content.GetBottom());
    CHECK(wide.nav[0].y >= wide.content.y);
    CHECK(wide.nav[3].GetBottom() <= wide.content.GetBottom());

    UiLayout compact;
    compact.Compute(800.0f, 600.0f);
    CHECK(compact.compact_nav);
    CHECK(compact.content.x < wide.content.x);
    CHECK(compact.process_table.w > 0.0f);
    CHECK(compact.process_table.h > 0.0f);
}

static ProcInfo MakeProcess(int pid, const char* name, const char* display_name, bool is_app, double cpu, double memory, double disk_read,
                          double disk_write)
{
    ProcInfo process;
    process.identity.pid = pid;
    process.identity.start_time_us = 1;
    process.name = name;
    process.display_name = display_name;
    process.is_app = is_app;
    process.cpu_percent = cpu;
    process.mem_bytes = memory;
    process.disk_read_bs = disk_read;
    process.disk_write_bs = disk_write;
    return process;
}

static void CheckProcessTableData()
{
    const std::vector<ProcInfo> processes{
        MakeProcess(100, "Safari", "Safari", true, 12.5, 900.0, 60.0, 40.0),
        MakeProcess(101, "Safari Helper", "Safari Helper", true, 3.0, 200.0, 0.0, 0.0),
        MakeProcess(102, "kernel_task", "", false, 5.0, 1500.0, 100.0, 100.0),
    };

    const ProcessTableData all = BuildProcessTableData(processes, "");
    CHECK(all.app_indices.size() == 2);
    CHECK(all.background_indices.size() == 1);
    if (all.app_indices.size() == 2) CHECK(all.app_indices[0] == 0 && all.app_indices[1] == 1);
    if (all.background_indices.size() == 1) CHECK(all.background_indices[0] == 2);
    CHECK_NEAR(all.peak_cpu, 12.5, 1e-9);
    CHECK_NEAR(all.peak_memory, 1500.0, 1e-9);
    CHECK_NEAR(all.peak_disk_rate, 200.0, 1e-9);
    CHECK_NEAR(all.total_disk_rate, 300.0, 1e-9);

    const ProcessTableData by_name = BuildProcessTableData(processes, "SAFARI");
    CHECK(by_name.app_indices.size() == 2);
    CHECK(by_name.background_indices.empty());
    // Peaks and totals cover every sampled process so the column bars and total row stay stable while the list is filtered.
    CHECK_NEAR(by_name.total_disk_rate, 300.0, 1e-9);

    const ProcessTableData by_process_name = BuildProcessTableData(processes, "kernel");
    CHECK(by_process_name.app_indices.empty());
    CHECK(by_process_name.background_indices.size() == 1);
    if (by_process_name.background_indices.size() == 1) CHECK(by_process_name.background_indices[0] == 2);

    const ProcessTableData by_pid = BuildProcessTableData(processes, "102");
    CHECK(by_pid.app_indices.empty());
    CHECK(by_pid.background_indices.size() == 1);

    const ProcessTableData none = BuildProcessTableData(processes, "no such process");
    CHECK(none.app_indices.empty());
    CHECK(none.background_indices.empty());
}

static void CheckDamage()
{
    std::optional<RectF> damage;

    ExpandDamage(damage, {0, 0, 0, 10});
    CHECK(!damage);
    ExpandDamage(damage, {2, 4, 10, 12});
    ExpandDamage(damage, {9, 1, 10, 3});
    CHECK(damage);

    if (!damage) return;

    CHECK_NEAR(damage->x, 2.0, 1e-6);
    CHECK_NEAR(damage->y, 1.0, 1e-6);
    CHECK_NEAR(damage->GetRight(), 19.0, 1e-6);
    CHECK_NEAR(damage->GetBottom(), 16.0, 1e-6);

    const RectF clipped = IntersectRects(*damage, {0, 0, 16, 5});
    CHECK_NEAR(clipped.GetRight(), 16.0, 1e-6);
    CHECK_NEAR(clipped.GetBottom(), 5.0, 1e-6);
    CHECK_NEAR(IntersectRects(*damage, {20, 0, 5, 20}).w, 0.0, 1e-6);
}

static std::vector<int> Pids(const std::vector<ProcInfo>& processes)
{
    std::vector<int> pids;
    pids.reserve(processes.size());
    for (const ProcInfo& process : processes)
    {
        pids.push_back(process.identity.pid);
    }
    return pids;
}

static void CheckPids(const std::vector<ProcInfo>& processes, std::initializer_list<int> expected)
{
    CHECK(Pids(processes) == std::vector<int>(expected));
}

static void CheckSortProcesses()
{
    std::vector<ProcInfo> processes{
        MakeProcess(300, "beta", "Zeta", true, 2.0, 300.0, 0.0, 0.0),
        MakeProcess(100, "alpha", "", false, 8.0, 100.0, 5.0, 0.0),
        MakeProcess(200, "gamma", "Alpha", true, 5.0, 200.0, 0.0, 7.0),
    };

    SortProcesses(processes, ProcessColumn::Cpu, false);
    CheckPids(processes, {100, 200, 300});
    SortProcesses(processes, ProcessColumn::Cpu, true);
    CheckPids(processes, {300, 200, 100});
    SortProcesses(processes, ProcessColumn::Pid, true);
    CheckPids(processes, {100, 200, 300});
    SortProcesses(processes, ProcessColumn::Memory, false);
    CheckPids(processes, {300, 200, 100});
    SortProcesses(processes, ProcessColumn::ProcessName, true);
    CheckPids(processes, {100, 300, 200});
    SortProcesses(processes, ProcessColumn::Disk, false);
    CheckPids(processes, {200, 100, 300});

    // Display-name ordering falls back to the process name for entries without a display name.
    SortProcesses(processes, ProcessColumn::DisplayName, true);
    CheckPids(processes, {200, 300, 100});
    SortProcesses(processes, ProcessColumn::DisplayName, false);
    CheckPids(processes, {100, 300, 200});
}

static void CheckProcessListScroll()
{
    CHECK_NEAR(ApplyProcessListScroll(0.0f, -10.0, 100.0f, 40.0f), 10.0, 1e-6);
    CHECK_NEAR(ApplyProcessListScroll(10.0f, 100.0, 100.0f, 40.0f), 0.0, 1e-6);
    CHECK_NEAR(ApplyProcessListScroll(60.0f, -100.0, 100.0f, 40.0f), 60.0, 1e-6);
    CHECK_NEAR(ApplyProcessListScroll(25.0f, 0.0, 30.0f, 40.0f), 0.0, 1e-6);
    CHECK_NEAR(ApplyProcessListScroll(12.0f, 5.0, 100.0f, 0.0f), 7.0, 1e-6);
}

static void CheckRefreshTimers()
{
    double performance_deadline = 1.0;
    double process_deadline = 2.0;

    CHECK(!TakeRefreshTick(0.5, 1.0, performance_deadline));
    CHECK(!TakeRefreshTick(0.5, 2.0, process_deadline));
    CHECK(TakeRefreshTick(1.1, 1.0, performance_deadline));
    CHECK(!TakeRefreshTick(1.1, 2.0, process_deadline));
    CHECK_NEAR(performance_deadline, 2.1, 1e-6);
    CHECK(TakeRefreshTick(2.1, 1.0, performance_deadline));
    CHECK(TakeRefreshTick(2.1, 2.0, process_deadline));
    CHECK_NEAR(process_deadline, 4.1, 1e-6);
    CHECK(!TakeRefreshTick(2.1, 1.0, performance_deadline));
    CHECK(TakeRefreshTick(20.0, 1.0, performance_deadline));
    CHECK_NEAR(performance_deadline, 21.0, 1e-6);
}

static void CheckProcessIdentityLookup()
{
    const std::vector<ProcInfo> processes{MakeProcess(100, "Safari", "", false, 0.0, 0.0, 0.0, 0.0)};
    CHECK(ContainsProcessIdentity(processes, processes[0].identity));

    ProcessIdentity reused = processes[0].identity;
    reused.start_time_us += 1;
    CHECK(!ContainsProcessIdentity(processes, reused));
    CHECK(!ContainsProcessIdentity({}, processes[0].identity));
}

static struct
{
    int calls = 0;
    ProcessIdentity process;
    int signal = 0;
    int result = 0;
    int error = 0;
} g_terminate;
static int g_exists_calls = 0;
static bool g_exists_result = false;

static int FakeTerminate(ProcessIdentity process, int signal, int* error)
{
    ++g_terminate.calls;
    g_terminate.process = process;
    g_terminate.signal = signal;
    if (error) *error = g_terminate.error;

    return g_terminate.result;
}

static bool FakeExists(ProcessIdentity process)
{
    (void)process;
    ++g_exists_calls;
    return g_exists_result;
}

static void CheckEndProcessFlow()
{
    const ProcessIdentity process = MakeProcess(400, "Sleeper", "", false, 0.0, 0.0, 0.0, 0.0).identity;

    EndProcessFlow flow;
    CHECK(flow.Stage() == EndStage::None);
    CHECK(flow.Begin({}).request == EndProcessFlow::Request::None);

    EndProcessFlow::Step step = flow.Begin(process);
    CHECK(step.request == EndProcessFlow::Request::Confirm);
    CHECK(flow.Stage() == EndStage::Confirm);
    CHECK(flow.EndProcess() == process);
    // A second click while a dialog is open is ignored.
    CHECK(flow.Begin(process).request == EndProcessFlow::Request::None);
    CHECK(flow.Tick(10.0f, 2.0f, &FakeExists).request == EndProcessFlow::Request::None);

    // Cancelling the first dialog sends no signal and returns to idle.
    g_terminate = {};
    step = flow.Confirm(0, 0.0, &FakeTerminate);
    CHECK(step.request == EndProcessFlow::Request::None);
    CHECK(step.redraw);
    CHECK(!step.clear_selection.IsValid());
    CHECK(flow.Stage() == EndStage::None);
    CHECK(g_terminate.calls == 0);

    // Accepting sends SIGTERM and starts waiting for the process to exit.
    g_terminate = {};
    flow.Begin(process);
    step = flow.Confirm(1, 0.0, &FakeTerminate);
    CHECK(g_terminate.calls == 1);
    CHECK(g_terminate.signal == SIGTERM);
    CHECK(step.request == EndProcessFlow::Request::None);
    CHECK(step.redraw);
    CHECK(!step.clear_selection.IsValid());
    CHECK(flow.Stage() == EndStage::WaitingForExit);
    CHECK(flow.Begin({401, process.start_time_us}).request == EndProcessFlow::Request::None);
    CHECK(flow.EndProcess() == process);

    // The wait timer only checks for the process after the wait interval elapses.
    g_exists_calls = 0;
    CHECK(flow.Tick(0.5f, 2.0f, &FakeExists).request == EndProcessFlow::Request::None);
    CHECK(g_exists_calls == 0);

    // A process that is still alive asks for the force confirmation.
    g_exists_result = true;
    step = flow.Tick(2.0, 2.0, &FakeExists);
    CHECK(step.request == EndProcessFlow::Request::ForceConfirm);
    CHECK(flow.Stage() == EndStage::ForceConfirm);
    CHECK(flow.EndProcess() == process);

    // Cancelling the force dialog keeps the selection and sends no signal.
    const int calls_before_cancel = g_terminate.calls;
    step = flow.Confirm(0, 0.0, &FakeTerminate);
    CHECK(step.request == EndProcessFlow::Request::None);
    CHECK(!step.clear_selection.IsValid());
    CHECK(flow.Stage() == EndStage::None);
    CHECK(g_terminate.calls == calls_before_cancel);

    // A process that exits during the wait clears the selection without a dialog.
    g_terminate = {};
    flow.Begin(process);
    flow.Confirm(1, 0.0, &FakeTerminate);
    g_exists_result = false;
    step = flow.Tick(2.0f, 2.0f, &FakeExists);
    CHECK(step.request == EndProcessFlow::Request::None);
    CHECK(step.clear_selection == process);
    CHECK(step.redraw);
    CHECK(flow.Stage() == EndStage::None);

    // Force-quitting sends SIGKILL and clears the selection.
    g_terminate = {};
    flow.Begin(process);
    flow.Confirm(1, 0.0, &FakeTerminate);
    g_exists_result = true;
    flow.Tick(2.0f, 2.0f, &FakeExists);
    g_terminate = {};
    step = flow.Confirm(1, 0.0, &FakeTerminate);
    CHECK(g_terminate.calls == 1);
    CHECK(g_terminate.signal == SIGKILL);
    CHECK(step.clear_selection == process);
    CHECK(step.redraw);
    CHECK(flow.Stage() == EndStage::None);

    // A failed SIGTERM reports the error and does not start the wait.
    g_terminate = {};
    g_terminate.result = -1;
    g_terminate.error = EPERM;
    flow.Begin(process);
    step = flow.Confirm(1, 0.0, &FakeTerminate);
    CHECK(step.request == EndProcessFlow::Request::ShowError);
    CHECK(step.error == EPERM);
    CHECK(step.error_pid == process.pid);
    CHECK(!step.clear_selection.IsValid());
    CHECK(flow.Tick(10.0f, 2.0f, &FakeExists).request == EndProcessFlow::Request::None);

    // A vanished process also clears the selection when the signal fails.
    g_terminate = {};
    g_terminate.result = -1;
    g_terminate.error = ESRCH;
    flow.Begin(process);
    step = flow.Confirm(1, 0.0, &FakeTerminate);
    CHECK(step.request == EndProcessFlow::Request::ShowError);
    CHECK(step.clear_selection == process);
}

int main()
{
    CheckRect();
    CheckColor();
    CheckHistory();
    CheckFormatting();
    CheckLayout();
    CheckProcessTableData();
    CheckDamage();
    CheckSortProcesses();
    CheckProcessListScroll();
    CheckRefreshTimers();
    CheckProcessIdentityLookup();
    CheckEndProcessFlow();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all checks passed\n");
    return 0;
}
