#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <mach/port.h>
#include <sys/types.h>

#include <vk_window_lib/texture.hpp>

// System sampling and process data.
struct ProcessIdentity
{
    int pid = 0;
    uint64_t start_time_us = 0;

    bool IsValid() const
    {
        return pid > 0 && start_time_us > 0;
    }

    bool operator==(const ProcessIdentity&) const = default;
};

int TerminateProcess(ProcessIdentity process, int sig, int* out_errno = nullptr);
bool ProcessExists(ProcessIdentity process);

bool SystemLanguageIsChinese();

inline const char* Tr(const char* zh, const char* en)
{
    static const bool chinese = SystemLanguageIsChinese();
    if (chinese) return zh;

    return en;
}

std::string OsVersion();
bool SystemDarkMode();

int ForegroundPid();

std::unordered_set<int> AppWindowPids();

std::unordered_map<int, std::string> AppDisplayNames();

struct Overview
{
    double mem_used = 0.0;
    double mem_total = 0.0;
    double mem_percent = 0.0;
    double mem_app = 0.0;
    double mem_wired = 0.0;
    double mem_compressed = 0.0;
    double mem_cached = 0.0;
    double disk_read_bs = 0.0;
    double disk_write_bs = 0.0;
    double disk_total = 0.0;
    double disk_free = 0.0;
    int proc_count = 0;
};

struct ProcInfo
{
    ProcessIdentity identity;
    std::string name;
    std::string display_name;
    double cpu_percent = 0.0;
    double mem_bytes = 0.0;
    double disk_read_bs = 0.0;
    double disk_write_bs = 0.0;
    bool is_app = false;
    bool frontmost = false;
};

// Monotonic sampling time in seconds, including time spent asleep.
double SampleClockSeconds();

class Sampler
{
  public:
    Sampler();
    ~Sampler() = default;

    Sampler(const Sampler&) = delete;
    Sampler& operator=(const Sampler&) = delete;

    void SampleOverview(Overview& out);
    bool SampleCores(std::vector<double>& out);
    bool SampleProcs(std::vector<ProcInfo>& out);

  private:
    struct HostPort
    {
        HostPort();
        ~HostPort();

        const mach_port_t value;
    };

    struct CoreTick
    {
        uint64_t total = 0;
        uint64_t idle = 0;
    };
    struct DiskTick
    {
        uint64_t read = 0;
        uint64_t write = 0;
    };

    HostPort host_port_;
    std::vector<pid_t> pids_;
    double prev_proc_time_ = 0;
    std::vector<CoreTick> prev_cores_;
    std::unordered_map<int, uint64_t> prev_proc_cpu_;
    std::unordered_map<int, DiskTick> prev_proc_disk_;
    std::unordered_map<int, uint64_t> prev_proc_start_time_;
    uint64_t prev_disk_read_ = 0;
    uint64_t prev_disk_write_ = 0;
    double prev_disk_time_ = 0;
};

struct CacheInfo
{
    double l1d = 0;
    double l2 = 0;
    double l3 = 0;
};

struct CpuInfo
{
    std::string model;
    int s_cores = 0;
    int p_cores = 0;
    int e_cores = 0;
    int physical = 0;
    int logical = 0;
    CacheInfo cache;
};

struct GpuInfo
{
    std::string name;
    std::string arch;
    int cores = 0;
    double mem_bytes = 0;
};

void SampleCpuInfo(CpuInfo& out);
void SampleGpuInfo(GpuInfo& out);

double SampleGpuUtilization();

// Native desktop services.
vk_window_lib::Texture LoadAppIcon(vk_window_lib::Window& window, int pid);
std::string ReadClipboardUtf8();
void OpenUrl(const char* url);

void ErrorSheet(void* native_window, const char* title, const char* message);

void ConfirmSheet(void* native_window, const char* title, const char* message, const char* ok_label, const char* cancel_label,
                  void (*on_done)(int choice, void* user), void* user);
