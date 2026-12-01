// Standard library headers
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <errno.h>
#include <libproc.h>
#include <limits>
#include <mach/mach.h>
#include <memory>
#include <signal.h>
#include <string>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Apple and third-party headers
#import <AppKit/AppKit.h>
#include <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <IOKit/IOKitLib.h>

#include <vk_window_lib/application.hpp>

#include "system.hpp"

using CFRef = std::unique_ptr<const void, decltype(&CFRelease)>;

double SampleClockSeconds()
{
    return static_cast<double>(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)) / 1e9;
}

static bool ListProcessIds(std::vector<pid_t>& pids)
{
    const int size_hint = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);

    if (size_hint <= 0) return false;

    constexpr std::size_t max_pids = std::numeric_limits<int>::max() / sizeof(pid_t);
    const auto hint = (static_cast<std::size_t>(size_hint) + sizeof(pid_t) - 1) / sizeof(pid_t);
    std::size_t capacity = std::max(pids.capacity(), hint);
    for (int attempt = 0; attempt < 3 && capacity <= max_pids; ++attempt)
    {
        pids.resize(capacity);
        const int buffer_bytes = static_cast<int>(capacity * sizeof(pid_t));
        const int bytes_read = proc_listpids(PROC_ALL_PIDS, 0, pids.data(), buffer_bytes);

        if (bytes_read <= 0 || bytes_read > buffer_bytes || bytes_read % sizeof(pid_t) != 0) return false;

        if (bytes_read < buffer_bytes)
        {
            pids.resize(static_cast<std::size_t>(bytes_read) / sizeof(pid_t));
            std::erase_if(pids, [](pid_t pid) { return pid <= 0; });
            return true;
        }

        capacity += std::max<std::size_t>(1, capacity / 2);
    }
    return false;
}

static void MemoryStats(mach_port_t host, double& app, double& wired, double& compressed, double& cached, double& used, double& total)
{
    const long page_size = sysconf(_SC_PAGESIZE);
    const long phys_pages = sysconf(_SC_PHYS_PAGES);
    total = (double)phys_pages * page_size;

    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &count) == KERN_SUCCESS)
    {
        wired = (double)vm.wire_count * page_size;
        compressed = (double)vm.compressor_page_count * page_size;
        cached = (double)vm.external_page_count * page_size;

        const double internal = (double)vm.internal_page_count * page_size;
        const double purgeable = (double)vm.purgeable_count * page_size;
        app = 0;
        if (internal > purgeable) app = internal - purgeable;
    }

    used = app + wired + compressed;
    if (used > total) used = total;
}

static std::string ProcNameStr(int pid)
{
    char buf[PROC_PIDPATHINFO_MAXSIZE] = {0};
    const int n = proc_name(pid, buf, sizeof(buf));
    if (n > 0) return std::string(buf);

    return std::string();
}

static bool ReadProcessIdentity(int pid, ProcessIdentity& out)
{
    struct proc_bsdinfo info{};
    const int size = proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info));
    if (size != sizeof(info) || info.pbi_pid != static_cast<uint32_t>(pid)) return false;

    out.pid = pid;
    out.start_time_us = info.pbi_start_tvsec * 1'000'000 + info.pbi_start_tvusec;
    return out.IsValid();
}

static bool SystemDiskBytes(uint64_t& read, uint64_t& write)
{
    read = write = 0;
    io_iterator_t iter = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOBlockStorageDriver"), &iter) != KERN_SUCCESS) return false;
    io_object_t dev;
    bool ok = false;
    while ((dev = IOIteratorNext(iter)))
    {
        CFMutableDictionaryRef props = nullptr;
        if (IORegistryEntryCreateCFProperties(dev, &props, kCFAllocatorDefault, 0) == KERN_SUCCESS && props)
        {
            CFDictionaryRef stats = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("Statistics"));
            if (stats && CFGetTypeID(stats) == CFDictionaryGetTypeID())
            {
                CFNumberRef rv = (CFNumberRef)CFDictionaryGetValue(stats, CFSTR("Bytes (Read)"));
                CFNumberRef wv = (CFNumberRef)CFDictionaryGetValue(stats, CFSTR("Bytes (Written)"));
                long long rr = 0, ww = 0;
                if (rv && CFGetTypeID(rv) == CFNumberGetTypeID()) CFNumberGetValue(rv, kCFNumberLongLongType, &rr);
                if (wv && CFGetTypeID(wv) == CFNumberGetTypeID()) CFNumberGetValue(wv, kCFNumberLongLongType, &ww);
                read += (uint64_t)rr;
                write += (uint64_t)ww;
                ok = true;
            }
            CFRelease(props);
        }
        IOObjectRelease(dev);
    }
    IOObjectRelease(iter);
    return ok;
}

Sampler::HostPort::HostPort() : value(mach_host_self()) {}

Sampler::HostPort::~HostPort()
{
    if (MACH_PORT_VALID(value)) mach_port_deallocate(mach_task_self(), value);
}

Sampler::Sampler()
{
    std::vector<double> warm;
    SampleCores(warm);
    prev_proc_time_ = SampleClockSeconds();

    SystemDiskBytes(prev_disk_read_, prev_disk_write_);
    prev_disk_time_ = SampleClockSeconds();
}

void Sampler::SampleOverview(Overview& out)
{
    const double now = SampleClockSeconds();

    double app = 0, wired = 0, compressed = 0, cached = 0, used = 0, mem_total = 0;
    MemoryStats(host_port_.value, app, wired, compressed, cached, used, mem_total);
    out.mem_app = app;
    out.mem_wired = wired;
    out.mem_compressed = compressed;
    out.mem_cached = cached;
    out.mem_used = used;
    out.mem_total = mem_total;
    out.mem_percent = 0;
    if (mem_total > 0) out.mem_percent = used / mem_total * 100.0;

    if (ListProcessIds(pids_)) out.proc_count = static_cast<int>(pids_.size());

    uint64_t dr = 0, dw = 0;
    if (SystemDiskBytes(dr, dw))
    {
        const double ddt = now - prev_disk_time_;
        if (ddt > 0.001)
        {

            uint64_t rd = 0;
            if (dr > prev_disk_read_) rd = dr - prev_disk_read_;

            uint64_t wr = 0;
            if (dw > prev_disk_write_) wr = dw - prev_disk_write_;
            out.disk_read_bs = (double)rd / ddt;
            out.disk_write_bs = (double)wr / ddt;
        }
        prev_disk_read_ = dr;
        prev_disk_write_ = dw;
        prev_disk_time_ = now;
    }

    {
        struct statfs fs{};
        if (statfs("/", &fs) == 0)
        {
            out.disk_total = (double)fs.f_blocks * (double)fs.f_bsize;
            out.disk_free = (double)fs.f_bavail * (double)fs.f_bsize;
        }
    }
}

bool Sampler::SampleCores(std::vector<double>& out)
{

    natural_t cpu_count = 0;
    processor_info_array_t info = nullptr;
    mach_msg_type_number_t msg_count = 0;
    if (host_processor_info(host_port_.value, PROCESSOR_CPU_LOAD_INFO, &cpu_count, &info, &msg_count) != KERN_SUCCESS) return false;

    auto* loads = (processor_cpu_load_info_t)info;

    out.clear();
    out.reserve(cpu_count);
    std::vector<CoreTick> current(cpu_count);
    for (natural_t i = 0; i < cpu_count; ++i)
    {
        const CoreTick tick{(uint64_t)loads[i].cpu_ticks[CPU_STATE_USER] + (uint64_t)loads[i].cpu_ticks[CPU_STATE_SYSTEM] +
                                (uint64_t)loads[i].cpu_ticks[CPU_STATE_IDLE] + (uint64_t)loads[i].cpu_ticks[CPU_STATE_NICE],
                            (uint64_t)loads[i].cpu_ticks[CPU_STATE_IDLE]};
        double use = 0.0;
        if (i < prev_cores_.size() && tick.total > prev_cores_[i].total)
        {
            const uint64_t total_delta = tick.total - prev_cores_[i].total;
            uint64_t idle_delta = 0;
            if (tick.idle > prev_cores_[i].idle) idle_delta = tick.idle - prev_cores_[i].idle;

            uint64_t busy = 0;
            if (total_delta > idle_delta) busy = total_delta - idle_delta;
            use = std::min(100.0, (double)busy / (double)total_delta * 100.0);
        }
        out.push_back(use);
        current[i] = tick;
    }
    prev_cores_ = std::move(current);
    vm_deallocate(mach_task_self(), (vm_address_t)info, msg_count * sizeof(integer_t));
    return true;
}

bool Sampler::SampleProcs(std::vector<ProcInfo>& out)
{

    if (!ListProcessIds(pids_)) return false;

    const int front = ForegroundPid();
    const std::unordered_set<int> app_pids = AppWindowPids();
    const std::unordered_map<int, std::string> display_names = AppDisplayNames();

    const double now = SampleClockSeconds();
    const double dt = now - prev_proc_time_;

    out.clear();
    std::unordered_map<int, uint64_t> cur_cpu;
    std::unordered_map<int, DiskTick> cur_disk;
    std::unordered_map<int, uint64_t> cur_start_time;
    for (pid_t pid : pids_)
    {
        struct proc_taskallinfo task_info{};
        const bool has_task_info = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &task_info, sizeof(task_info)) == sizeof(task_info) &&
                                   task_info.pbsd.pbi_pid == static_cast<uint32_t>(pid);

        ProcInfo pi;
        pi.identity.pid = static_cast<int>(pid);
        if (has_task_info)
        {
            pi.identity.start_time_us = task_info.pbsd.pbi_start_tvsec * 1'000'000 + task_info.pbsd.pbi_start_tvusec;
        }
        const auto previous_start_time = prev_proc_start_time_.find(static_cast<int>(pid));
        const bool same_process = pi.identity.IsValid() && previous_start_time != prev_proc_start_time_.end() &&
                                  previous_start_time->second == pi.identity.start_time_us;
        if (pi.identity.IsValid()) cur_start_time[static_cast<int>(pid)] = pi.identity.start_time_us;
        pi.name = ProcNameStr(pid);
        if (auto dn = display_names.find(static_cast<int>(pid)); dn != display_names.end()) pi.display_name = dn->second;
        pi.is_app = app_pids.contains(static_cast<int>(pid));
        pi.frontmost = (static_cast<int>(pid) == front);
        pi.mem_bytes = 0;
        if (has_task_info) pi.mem_bytes = static_cast<double>(task_info.ptinfo.pti_resident_size);

        rusage_info_v2 ri{};
        if (proc_pid_rusage((pid_t)pid, RUSAGE_INFO_V2, (rusage_info_t*)&ri) == 0)
        {
            const uint64_t read = ri.ri_diskio_bytesread;
            const uint64_t write = ri.ri_diskio_byteswritten;
            const auto disk = prev_proc_disk_.find(static_cast<int>(pid));
            if (same_process && disk != prev_proc_disk_.end() && dt > 0.001)
            {
                pi.disk_read_bs = std::max(0.0, ((double)read - (double)disk->second.read) / dt);
                pi.disk_write_bs = std::max(0.0, ((double)write - (double)disk->second.write) / dt);
            }
            cur_disk[(int)pid] = {read, write};
        }

        if (has_task_info)
        {
            const uint64_t cpu = task_info.ptinfo.pti_total_user + task_info.ptinfo.pti_total_system;
            const auto prev = prev_proc_cpu_.find(static_cast<int>(pid));
            if (same_process && prev != prev_proc_cpu_.end() && dt > 0.001)
                pi.cpu_percent = std::max(0.0, ((double)cpu - (double)prev->second) / 1e9 / dt * 100.0);
            cur_cpu[static_cast<int>(pid)] = cpu;
        }
        out.push_back(std::move(pi));
    }

    prev_proc_cpu_ = std::move(cur_cpu);
    prev_proc_disk_ = std::move(cur_disk);
    prev_proc_start_time_ = std::move(cur_start_time);
    prev_proc_time_ = now;
    return true;
}

static bool SysctlString(const char* name, std::string& out)
{
    char buf[512] = {0};
    size_t len = sizeof(buf);
    if (sysctlbyname(name, buf, &len, nullptr, 0) == 0)
    {
        out = buf;
        return true;
    }
    return false;
}

static bool SysctlI64(const char* name, int64_t& out)
{
    size_t len = sizeof(out);
    return sysctlbyname(name, &out, &len, nullptr, 0) == 0;
}

static int AppleGpuCoreCount()
{
    io_service_t service = IOServiceGetMatchingService(0, IOServiceMatching("AGXAccelerator"));
    if (!service) return 0;
    int cores = 0;
    CFTypeRef prop = IORegistryEntryCreateCFProperty(service, CFSTR("gpu-core-count"), kCFAllocatorDefault, 0);
    if (prop)
    {
        if (CFGetTypeID(prop) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)prop, kCFNumberIntType, &cores);
        CFRelease(prop);
    }
    IOObjectRelease(service);
    return cores;
}

static std::string PciGpuName()
{
    CFMutableDictionaryRef matching = IOServiceMatching("IOPCIDevice");
    if (!matching) return {};
    io_iterator_t iter = 0;
    if (IOServiceGetMatchingServices(0, matching, &iter) != KERN_SUCCESS) return {};
    std::string name;
    io_registry_entry_t entry;
    while ((entry = IOIteratorNext(iter)))
    {

        uint32_t code = 0;
        CFTypeRef cc = IORegistryEntryCreateCFProperty(entry, CFSTR("class-code"), kCFAllocatorDefault, 0);
        if (cc)
        {
            if (CFGetTypeID(cc) == CFDataGetTypeID())
            {
                const UInt8* b = CFDataGetBytePtr((CFDataRef)cc);
                if (CFDataGetLength((CFDataRef)cc) >= 3) code = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
            }
            CFRelease(cc);
        }
        if ((code >> 16) == 0x03)
        {

            CFTypeRef model = IORegistryEntryCreateCFProperty(entry, CFSTR("model"), kCFAllocatorDefault, 0);
            if (model)
            {
                if (CFGetTypeID(model) == CFDataGetTypeID())
                {
                    const UInt8* b = CFDataGetBytePtr((CFDataRef)model);
                    const size_t n = CFDataGetLength((CFDataRef)model);
                    name.assign((const char*)b, n);
                    while (!name.empty() && name.back() == '\0')
                    {
                        name.pop_back();
                    }
                }
                CFRelease(model);
            }
            IOObjectRelease(entry);
            break;
        }
        IOObjectRelease(entry);
    }
    IOObjectRelease(iter);
    return name;
}

static double GpuUtilization(io_service_t service)
{
    CFTypeRef stats = IORegistryEntryCreateCFProperty(service, CFSTR("PerformanceStatistics"), kCFAllocatorDefault, 0);
    if (!stats) return -1.0;

    double utilization = -1.0;
    if (CFGetTypeID(stats) == CFDictionaryGetTypeID())
    {
        const auto* dictionary = (CFDictionaryRef)stats;
        const void* value = CFDictionaryGetValue(dictionary, CFSTR("Device Utilization %"));
        if (!value) value = CFDictionaryGetValue(dictionary, CFSTR("Renderer Utilization %"));

        double percentage = 0.0;
        if (value && CFGetTypeID(value) == CFNumberGetTypeID() &&
            CFNumberGetValue((CFNumberRef)value, kCFNumberDoubleType, &percentage) && percentage >= 0.0 && percentage <= 100.0)
        {
            utilization = percentage;
        }
    }

    CFRelease(stats);
    return utilization;
}

void SampleCpuInfo(CpuInfo& out)
{

    SysctlString("machdep.cpu.brand_string", out.model);

    int64_t phys = 0, logi = 0;
    SysctlI64("hw.physicalcpu", phys);
    SysctlI64("hw.logicalcpu", logi);
    out.physical = (int)phys;
    out.logical = (int)logi;

    out.s_cores = out.p_cores = out.e_cores = 0;
    int64_t nlevels = 0;
    SysctlI64("hw.nperflevels", nlevels);
    for (int i = 0; i < (int)nlevels; ++i)
    {
        int64_t n = 0;
        std::string name;
        SysctlI64(("hw.perflevel" + std::to_string(i) + ".physicalcpu").c_str(), n);
        SysctlString(("hw.perflevel" + std::to_string(i) + ".name").c_str(), name);
        if (name.find("Super") != std::string::npos) out.s_cores += (int)n;
        else if (name.find("Performance") != std::string::npos) out.p_cores += (int)n;
        else if (name.find("Efficiency") != std::string::npos) out.e_cores += (int)n;
        else out.p_cores += (int)n;
    }

    if (out.p_cores <= 0 && out.e_cores <= 0 && out.s_cores <= 0)
    {
        out.p_cores = out.physical;
        out.e_cores = 0;
    }

    int64_t l1d = 0, l2 = 0, l3 = 0;
    SysctlI64("hw.l1dcachesize", l1d);
    SysctlI64("hw.l2cachesize", l2);
    SysctlI64("hw.l3cachesize", l3);
    out.cache.l1d = (double)l1d;
    out.cache.l2 = (double)l2;
    out.cache.l3 = (double)l3;
}

void SampleGpuInfo(GpuInfo& out)
{
    const int agx_cores = AppleGpuCoreCount();
    std::string name = PciGpuName();
    out.cores = agx_cores;

    if (agx_cores > 0)
    {

        out.arch = Tr("Apple GPU（集成）", "Apple GPU (Integrated)");
        if (name.empty()) SysctlString("machdep.cpu.brand_string", name);
    }
    else
    {

        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (lower.find("nvidia") != std::string::npos) out.arch = "NVIDIA";
        else if (lower.find("radeon") != std::string::npos || lower.find("amd") != std::string::npos) out.arch = "AMD";
        else if (lower.find("intel") != std::string::npos) out.arch = "Intel";
        else
        {
            if (name.empty())
            {
                out.arch = Tr("未知", "Unknown");
            }
            else
            {
                out.arch = Tr("独立 GPU", "Discrete GPU");
            }
        }
        if (name.empty()) name = Tr("未知 GPU", "Unknown GPU");
    }
    out.name = name;

    int64_t mem = 0;
    SysctlI64("hw.memsize", mem);
    out.mem_bytes = (double)mem;
}

double SampleGpuUtilization()
{
    io_service_t service = IOServiceGetMatchingService(0, IOServiceMatching("AGXAccelerator"));
    if (service)
    {
        const double utilization = GpuUtilization(service);
        IOObjectRelease(service);
        if (utilization >= 0.0) return utilization;
    }

    io_iterator_t services = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOAccelerator"), &services) != KERN_SUCCESS) return -1.0;

    double utilization = -1.0;
    while ((service = IOIteratorNext(services)))
    {
        utilization = GpuUtilization(service);
        IOObjectRelease(service);
        if (utilization >= 0.0) break;
    }
    IOObjectRelease(services);
    return utilization;
}

int TerminateProcess(ProcessIdentity process, int sig, int* out_errno)
{
    if (!ProcessExists(process))
    {
        if (out_errno) *out_errno = ESRCH;
        return -1;
    }

    if (kill(static_cast<pid_t>(process.pid), sig) == 0) return 0;
    if (out_errno) *out_errno = errno;
    return -1;
}

bool ProcessExists(ProcessIdentity process)
{
    if (!process.IsValid()) return false;

    ProcessIdentity current;
    if (!ReadProcessIdentity(process.pid, current)) return false;

    return current == process;
}

std::unordered_set<int> AppWindowPids()
{
    std::unordered_set<int> pids;
    CFRef list(CGWindowListCopyWindowInfo(kCGWindowListOptionAll | kCGWindowListExcludeDesktopElements, kCGNullWindowID), CFRelease);
    if (!list.get()) return pids;
    CFArrayRef array = (CFArrayRef)list.get();
    for (CFIndex i = 0; i < CFArrayGetCount(array); ++i)
    {
        CFDictionaryRef window = (CFDictionaryRef)CFArrayGetValueAtIndex(array, i);
        if (CFGetTypeID(window) != CFDictionaryGetTypeID()) continue;

        CFNumberRef layer = (CFNumberRef)CFDictionaryGetValue(window, kCGWindowLayer);
        int layer_value = 0;
        if (!layer || CFGetTypeID(layer) != CFNumberGetTypeID() || !CFNumberGetValue(layer, kCFNumberIntType, &layer_value) || layer_value != 0)
            continue;
        CFNumberRef pid = (CFNumberRef)CFDictionaryGetValue(window, kCGWindowOwnerPID);
        int pid_value = 0;
        if (pid && CFGetTypeID(pid) == CFNumberGetTypeID() && CFNumberGetValue(pid, kCFNumberIntType, &pid_value) && pid_value > 0)
            pids.insert(pid_value);
    }
    return pids;
}

std::unordered_map<int, std::string> AppDisplayNames()
{
    @autoreleasepool
    {
        std::unordered_map<int, std::string> out;
        for (NSRunningApplication* app in [[NSWorkspace sharedWorkspace] runningApplications])
        {
            NSString* name = app.localizedName;
            const char* utf8 = nullptr;
            if (name) utf8 = name.UTF8String;
            if (utf8 && *utf8) out[(int)app.processIdentifier] = utf8;
        }
        return out;
    }
}

int ForegroundPid()
{
    @autoreleasepool
    {
        NSRunningApplication* app = [NSWorkspace sharedWorkspace].frontmostApplication;
        if (app) return (int)app.processIdentifier;

        return -1;
    }
}

bool SystemLanguageIsChinese()
{
    @autoreleasepool
    {
        NSArray<NSString*>* languages = [NSLocale preferredLanguages];
        NSString* first = languages.firstObject;
        return first.length >= 2 && [[first substringToIndex:2] isEqualToString:@"zh"];
    }
}

std::string OsVersion()
{
    char buffer[64] = {0};
    size_t length = sizeof(buffer);
    if (sysctlbyname("kern.osproductversion", buffer, &length, nullptr, 0) != 0) return {};
    return buffer;
}

bool SystemDarkMode()
{
    CFRef value(CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication), CFRelease);
    return value.get() && CFGetTypeID(value.get()) == CFStringGetTypeID() &&
           CFStringCompare((CFStringRef)value.get(), CFSTR("Dark"), 0) == kCFCompareEqualTo;
}

// Native desktop services used by the application.

static void UnpremultiplyRgba(std::vector<uint8_t>& pixels)
{
    for (size_t i = 0; i < pixels.size(); i += 4)
    {
        const uint32_t alpha = pixels[i + 3];

        if (alpha == 0)
        {
            pixels[i] = 0;
            pixels[i + 1] = 0;
            pixels[i + 2] = 0;
            continue;
        }

        if (alpha == 255) continue;

        for (size_t channel = 0; channel < 3; ++channel)
        {
            const uint32_t premultiplied = pixels[i + channel];
            uint32_t straight = (premultiplied * 255 + alpha / 2) / alpha;
            if (straight > 255) straight = 255;
            pixels[i + channel] = static_cast<uint8_t>(straight);
        }
    }
}

vk_window_lib::Texture LoadAppIcon(vk_window_lib::Window& window, int pid)
{
    @autoreleasepool
    {
        constexpr int kSize = 32;
        NSRunningApplication* app = [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t)pid];
        NSImage* image = app.icon;
        NSRect bounds = NSMakeRect(0, 0, kSize, kSize);
        CGImageRef icon = [image CGImageForProposedRect:&bounds context:nil hints:nil];
        if (!icon) return {};

        std::vector<uint8_t> pixels(kSize * kSize * 4);
        CFRef color_space(CGColorSpaceCreateWithName(kCGColorSpaceSRGB), CFRelease);
        if (!color_space) return {};

        CFRef context(
            CGBitmapContextCreate(
                pixels.data(),
                kSize,
                kSize,
                8,
                kSize * 4,
                (CGColorSpaceRef)color_space.get(),
                static_cast<CGBitmapInfo>(static_cast<uint32_t>(kCGImageAlphaPremultipliedLast) |
                                           static_cast<uint32_t>(kCGBitmapByteOrder32Big))),
            CFRelease);
        if (!context) return {};

        CGContextDrawImage((CGContextRef)context.get(), CGRectMake(0, 0, kSize, kSize), icon);
        UnpremultiplyRgba(pixels);
        return window.CreateTexture({kSize, kSize}, pixels);
    }
}

std::string ReadClipboardUtf8()
{
    @autoreleasepool
    {
        NSString* text = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
        if (!text || !text.UTF8String) return {};
        std::string out = text.UTF8String;

        out.erase(std::remove_if(out.begin(), out.end(), [](char ch) { return ch == '\n' || ch == '\r'; }), out.end());
        return out;
    }
}

void OpenUrl(const char* url)
{
    if (!url || !*url) return;
    @autoreleasepool
    {
        NSString* str = [NSString stringWithUTF8String:url];
        NSURL* nsurl = nil;
        if (str) nsurl = [NSURL URLWithString:str];
        if (nsurl) [[NSWorkspace sharedWorkspace] openURL:nsurl];
    }
}

void ErrorSheet(void* native_window, const char* title, const char* message)
{
    NSWindow* window = (__bridge NSWindow*)native_window;
    if (!window) return;

    @autoreleasepool
    {
        NSString* title_text = @"";
        NSString* message_text = @"";

        if (title) title_text = [NSString stringWithUTF8String:title];

        if (message) message_text = [NSString stringWithUTF8String:message];

        NSAlert* alert = [[NSAlert alloc] init];
        alert.alertStyle = NSAlertStyleCritical;
        alert.messageText = title_text;
        alert.informativeText = message_text;
        [alert addButtonWithTitle:@"OK"];
        [alert beginSheetModalForWindow:window
                      completionHandler:^(NSModalResponse response) {
                        (void)response;
                        [alert release];
                      }];
    }
}

void ConfirmSheet(void* native_window, const char* title, const char* message, const char* ok_label, const char* cancel_label,
                  void (*on_done)(int choice, void* user), void* user)
{
    NSWindow* window = (__bridge NSWindow*)native_window;
    if (!window)
    {
        if (on_done) on_done(0, user);
        return;
    }

    @autoreleasepool
    {
        NSAlert* alert = [[NSAlert alloc] init];
        if (title)
        {
            alert.messageText = [NSString stringWithUTF8String:title];
        }
        else
        {
            alert.messageText = @"";
        }
        if (message)
        {
            alert.informativeText = [NSString stringWithUTF8String:message];
        }
        else
        {
            alert.informativeText = @"";
        }
        if (ok_label)
        {
            [alert addButtonWithTitle:[NSString stringWithUTF8String:ok_label]];
        }
        else
        {
            [alert addButtonWithTitle:@"OK"];
        }
        if (cancel_label)
        {
            [alert addButtonWithTitle:[NSString stringWithUTF8String:cancel_label]];
        }
        else
        {
            [alert addButtonWithTitle:@"Cancel"];
        }

        [alert beginSheetModalForWindow:window
                      completionHandler:^(NSModalResponse response) {
                        if (on_done)
                        {
                            int choice = 0;
                            if (response == NSAlertFirstButtonReturn) choice = 1;
                            on_done(choice, user);
                        }
                        [alert release];
                      }];
    }
}
