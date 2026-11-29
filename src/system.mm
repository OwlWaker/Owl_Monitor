// Standard library headers
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <errno.h>
#include <libproc.h>
#include <mach/mach.h>
#include <signal.h>
#include <string>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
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

// Project declarations
#include "platform.hpp"
#include "system.hpp"

class CFRef
{
  public:
    explicit CFRef(CFTypeRef ref = nullptr) : ref_(ref) {}
    ~CFRef()
    {
        Reset();
    }

    CFRef(const CFRef&) = delete;
    CFRef& operator=(const CFRef&) = delete;

    CFRef(CFRef&& other) noexcept : ref_(other.Release()) {}
    CFRef& operator=(CFRef&& other) noexcept
    {
        if (this != &other)
        {
            Reset();
            ref_ = other.Release();
        }
        return *this;
    }

    CFTypeRef Get() const
    {
        return ref_;
    }

    CFTypeRef Release()
    {
        CFTypeRef ref = ref_;
        ref_ = nullptr;
        return ref;
    }

    void Reset(CFTypeRef ref = nullptr)
    {
        if (ref_) CFRelease(ref_);
        ref_ = ref;
    }

  private:
    CFTypeRef ref_ = nullptr;
};

namespace sys
{
namespace
{

double NowSeconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void MemoryStats(double& app, double& wired, double& compressed, double& cached, double& used, double& total)
{
    const long page_size = sysconf(_SC_PAGESIZE);
    const long phys_pages = sysconf(_SC_PHYS_PAGES);
    total = (double)phys_pages * page_size;

    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count) == KERN_SUCCESS)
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

std::string ProcNameStr(int pid)
{
    char buf[PROC_PIDPATHINFO_MAXSIZE] = {0};
    const int n = proc_name(pid, buf, sizeof(buf));
    if (n > 0) return std::string(buf);

    return std::string();
}

bool SystemDiskBytes(uint64_t& read, uint64_t& write)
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

}

Sampler::Sampler()
{
    std::vector<double> warm;
    SampleCores(warm);
    prev_proc_time_ = NowSeconds();

    SystemDiskBytes(prev_disk_read_, prev_disk_write_);
    prev_disk_time_ = NowSeconds();
}

bool Sampler::SampleOverview(Overview& out)
{
    const double now = NowSeconds();

    double app = 0, wired = 0, compressed = 0, cached = 0, used = 0, mem_total = 0;
    MemoryStats(app, wired, compressed, cached, used, mem_total);
    out.mem_app = app;
    out.mem_wired = wired;
    out.mem_compressed = compressed;
    out.mem_cached = cached;
    out.mem_used = used;
    out.mem_total = mem_total;
    out.mem_percent = 0;
    if (mem_total > 0) out.mem_percent = used / mem_total * 100.0;

    const int count = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
    out.proc_count = 0;
    if (count > 0) out.proc_count = count / (int)sizeof(pid_t);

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
    return true;
}

bool Sampler::SampleCores(std::vector<double>& out)
{

    natural_t cpu_count = 0;
    processor_info_array_t info = nullptr;
    mach_msg_type_number_t msg_count = 0;
    if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &cpu_count, &info, &msg_count) != KERN_SUCCESS) return false;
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

    const int count = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
    if (count <= 0) return false;

    const int pid_count = count / (int)sizeof(pid_t);
    const int front = ForegroundPid();
    const std::unordered_set<int> app_pids = AppWindowPids();
    const std::unordered_map<int, std::string> display_names = AppDisplayNames();
    std::vector<pid_t> pids((size_t)pid_count);
    proc_listpids(PROC_ALL_PIDS, 0, pids.data(), (int)(pids.size() * sizeof(pid_t)));

    const double now = NowSeconds();
    const double dt = now - prev_proc_time_;

    out.clear();
    std::unordered_map<int, uint64_t> cur_cpu;
    std::unordered_map<int, DiskTick> cur_disk;
    for (pid_t pid : pids)
    {
        if (pid <= 0) continue;

        proc_taskinfo ti{};
        const bool has_ti = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, sizeof(ti)) == sizeof(ti);

        ProcInfo pi;
        pi.pid = (int)pid;
        pi.name = ProcNameStr(pid);
        if (auto dn = display_names.find((int)pid); dn != display_names.end()) pi.display_name = dn->second;
        pi.is_app = app_pids.contains((int)pid);
        pi.frontmost = ((int)pid == front);
        pi.mem_bytes = 0;
        if (has_ti) pi.mem_bytes = (double)ti.pti_resident_size;

        rusage_info_v2 ri{};
        if (proc_pid_rusage((pid_t)pid, RUSAGE_INFO_V2, (rusage_info_t*)&ri) == 0)
        {
            const uint64_t read = ri.ri_diskio_bytesread;
            const uint64_t write = ri.ri_diskio_byteswritten;
            const auto disk = prev_proc_disk_.find((int)pid);
            if (disk != prev_proc_disk_.end() && dt > 0.001)
            {
                pi.disk_read_bs = std::max(0.0, ((double)read - (double)disk->second.read) / dt);
                pi.disk_write_bs = std::max(0.0, ((double)write - (double)disk->second.write) / dt);
            }
            cur_disk[(int)pid] = {read, write};
        }

        if (has_ti)
        {
            const uint64_t cpu = ti.pti_total_user + ti.pti_total_system;
            const auto prev = prev_proc_cpu_.find((int)pid);
            if (prev != prev_proc_cpu_.end() && dt > 0.001) pi.cpu_percent = std::max(0.0, ((double)cpu - (double)prev->second) / 1e9 / dt * 100.0);
            cur_cpu[(int)pid] = cpu;
        }
        out.push_back(std::move(pi));
    }

    prev_proc_cpu_ = std::move(cur_cpu);
    prev_proc_disk_ = std::move(cur_disk);
    prev_proc_time_ = now;
    return true;
}

namespace
{

bool SysctlString(const char* name, std::string& out)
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

bool SysctlI64(const char* name, int64_t& out)
{
    size_t len = sizeof(out);
    return sysctlbyname(name, &out, &len, nullptr, 0) == 0;
}

int AppleGpuCoreCount()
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

std::string PciGpuName()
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

}

bool SampleCpuInfo(CpuInfo& out)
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
    return true;
}

bool SampleGpuInfo(GpuInfo& out)
{
    const int agx_cores = AppleGpuCoreCount();
    std::string name = PciGpuName();
    out.cores = agx_cores;

    if (agx_cores > 0)
    {

        out.arch = sys::Tr("Apple GPU（集成）", "Apple GPU (Integrated)");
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
                out.arch = sys::Tr("未知", "Unknown");
            }
            else
            {
                out.arch = sys::Tr("独立 GPU", "Discrete GPU");
            }
        }
        if (name.empty()) name = sys::Tr("未知 GPU", "Unknown GPU");
    }
    out.name = name;

    int64_t mem = 0;
    SysctlI64("hw.memsize", mem);
    out.mem_bytes = (double)mem;
    return true;
}

double SampleGpuUtilization()
{
    io_service_t service = IOServiceGetMatchingService(0, IOServiceMatching("AGXAccelerator"));
    if (!service) return -1.0;
    double util = -1.0;
    CFTypeRef stats = IORegistryEntryCreateCFProperty(service, CFSTR("PerformanceStatistics"), kCFAllocatorDefault, 0);
    if (stats && CFGetTypeID(stats) == CFDictionaryGetTypeID())
    {
        const void* value = CFDictionaryGetValue((CFDictionaryRef)stats, CFSTR("Device Utilization %"));
        int v = 0;
        if (value && CFGetTypeID(value) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)value, kCFNumberIntType, &v)) util = (double)v;
    }
    if (stats) CFRelease(stats);
    IOObjectRelease(service);
    return util;
}

int TerminateProcess(int pid, int sig, int* out_errno)
{
    if (kill((pid_t)pid, sig) == 0) return 0;
    if (out_errno) *out_errno = errno;
    return -1;
}

bool ProcessExists(int pid)
{
    return kill((pid_t)pid, 0) == 0;
}

}

namespace sys
{

std::unordered_set<int> AppWindowPids()
{
    std::unordered_set<int> pids;
    CFRef list(CGWindowListCopyWindowInfo(kCGWindowListOptionAll | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    if (!list.Get()) return pids;
    CFArrayRef array = (CFArrayRef)list.Get();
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
    CFRef value(CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication));
    return value.Get() && CFGetTypeID(value.Get()) == CFStringGetTypeID() &&
           CFStringCompare((CFStringRef)value.Get(), CFSTR("Dark"), 0) == kCFCompareEqualTo;
}

}

namespace platform
{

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

        std::array<std::uint8_t, kSize * kSize * 4> rgba{};
        CGColorSpaceRef color_space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (!color_space) return {};

        const CGBitmapInfo format = static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedLast) | kCGBitmapByteOrder32Big;
        CGContextRef context = CGBitmapContextCreate(rgba.data(), kSize, kSize, 8, kSize * 4, color_space, format);
        CGColorSpaceRelease(color_space);
        if (!context) return {};

        CGContextDrawImage(context, CGRectMake(0, 0, kSize, kSize), icon);
        CGContextRelease(context);

        // Core Graphics produces premultiplied pixels. CreateTexture takes straight RGBA8.
        for (std::size_t i = 0; i < rgba.size(); i += 4)
        {
            const unsigned int alpha = rgba[i + 3];
            if (alpha == 0 || alpha == 255) continue;

            for (std::size_t channel = 0; channel < 3; ++channel)
            {
                auto& value = rgba[i + channel];
                value = static_cast<std::uint8_t>(std::min(255u, (value * 255u + alpha / 2u) / alpha));
            }
        }
        return window.CreateTexture({kSize, kSize}, rgba);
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

}
