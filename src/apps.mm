// apps.mm - 应用查询、图标缓存与系统环境。
// App queries, the icon cache and system environment.

#include "system.hpp"
#include "cf_ref.hpp"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <sys/sysctl.h>
#include <utility>
#include <vector>

// 应用层查询：前台应用 / 拥有窗口的应用 / 应用显示名 / 应用图标。
// 本文件只 include 不拖入 Point/Rect 的 system.hpp 与 CoreFoundation/AppKit：AppKit 的全局 Point/Rect 不会与项目类型冲突。
// App-level queries (frontmost app, window owners, display names, icons). This unit
// includes only system.hpp plus AppKit/CoreGraphics, so global Point/Rect cannot clash.



namespace sys
{

// 返回所有"拥有普通应用窗口"的进程 PID 集合（含最小化、非焦点）。
// 用 CGWindowListCopyWindowInfo 枚举全部窗口（kCGWindowListOptionAll 包含最小化的
// 离屏窗口），只取 layer==0 的正常应用窗口并取其属主 PID。这样非焦点、最小化的
// 窗口应用也会被识别为"有窗口的应用"，与 Windows 任务管理器"应用"分组语义一致。
// Collect the PIDs of every process that owns a normal (layer==0) window, including
// minimized / off-screen apps; used to detect "apps" like Windows Task Manager.
std::vector<int> AppWindowPids()
{
    std::vector<int> pids;
    CFRef list(CGWindowListCopyWindowInfo(kCGWindowListOptionAll | kCGWindowListExcludeDesktopElements,
                                          kCGNullWindowID));
    if (!list.Get())
        return pids;
    CFArrayRef array = (CFArrayRef)list.Get();
    const CFIndex n = CFArrayGetCount(array);
    for (CFIndex i = 0; i < n; ++i)
    {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(array, i);
        if (CFGetTypeID(d) != CFDictionaryGetTypeID())
            continue;
        // 只取普通应用窗口层（layer==0），排除菜单栏/Dock 等系统层
        // Keep only normal app windows (layer==0); skip menu bar / Dock layers
        CFNumberRef layer = (CFNumberRef)CFDictionaryGetValue(d, kCGWindowLayer);
        if (!layer || CFGetTypeID(layer) != CFNumberGetTypeID())
            continue;
        int layerVal = 0;
        CFNumberGetValue(layer, kCFNumberIntType, &layerVal);
        if (layerVal != 0)
            continue;
        CFNumberRef pid = (CFNumberRef)CFDictionaryGetValue(d, kCGWindowOwnerPID);
        if (!pid || CFGetTypeID(pid) != CFNumberGetTypeID())
            continue;
        int pidVal = 0;
        CFNumberGetValue(pid, kCFNumberIntType, &pidVal);
        if (pidVal > 0)
            pids.push_back(pidVal);
    }
    // 去重（一个应用可能拥有多个窗口）
    // Deduplicate (an app may own several windows)
    std::sort(pids.begin(), pids.end());
    pids.erase(std::unique(pids.begin(), pids.end()), pids.end());
    return pids;
}

// 所有运行中应用的 PID → 显示名（NSRunningApplication.localizedName）。
// 一次枚举拿到全部应用，避免每个进程单独查询。
// PID -> localized name for every running app (single enumeration per sample).
std::vector<std::pair<int, std::string>> AppDisplayNames()
{
    // 调用方在绘制路径上，显式池保证 NSString 等自动释放对象及时回收
    // The caller runs on the draw path; an explicit pool reclaims autoreleased NSStrings
    @autoreleasepool
    {
        std::vector<std::pair<int, std::string>> out;
        for (NSRunningApplication* app in [[NSWorkspace sharedWorkspace] runningApplications])
        {
            NSString* name = app.localizedName;
            const char* utf8 = name ? name.UTF8String : nullptr;
            if (!utf8 || !*utf8)
                continue;
            out.emplace_back((int)app.processIdentifier, std::string(utf8));
        }
        return out;
    }
}

// 获取当前前台（激活）应用的 PID；失败返回 -1。
// 使用 Apple 官方 AppKit API（NSWorkspace.frontmostApplication），比解析 lsappinfo
// 命令行输出更可靠，且无子进程开销。本文件与 environment.mm 各自编成 .mm，避免 AppKit/Foundation 的类型与本项目 Point/Rect 冲突。
// Get the PID of the frontmost app via the AppKit API. Kept in its own .mm unit to
// avoid AppKit/Foundation types clashing with the project's Point/Rect.
int ForegroundPid()
{
    @autoreleasepool
    {
        NSRunningApplication* app = [NSWorkspace sharedWorkspace].frontmostApplication;
        return app ? (int)app.processIdentifier : -1;
    }
}

namespace
{
// 图标缓存（按 pid）：读取一次后复用，避免每帧重复栅格化
// Icon cache keyed by pid; rasterized once then reused
struct IconCache
{
    std::vector<uint32_t> px;
    int w = 0, h = 0;
};
} // namespace

struct AppIconCache::Impl
{
    std::unordered_map<int, IconCache> cache;
};

AppIconCache::AppIconCache() : impl_(std::make_unique<Impl>()) {}
AppIconCache::~AppIconCache() = default;

bool AppIconCache::IconFor(int pid, const uint32_t*& px, int& w, int& h)
{
    @autoreleasepool
    {
        auto& cache = impl_->cache;
        auto it = cache.find(pid);
        if (it != cache.end())
        {
            if (it->second.px.empty())
                return false;
            px = it->second.px.data();
            w = it->second.w;
            h = it->second.h;
            return true;
        }
        constexpr int kS = 32; // 栅格化尺寸（位图像素），进程页的 16 点图标槽位正好对应 32 物理像素
        NSRunningApplication* app =
            [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t)pid];
        NSImage* icon = app ? [app icon] : nil;
        if (!icon)
        {
            cache[pid];
            return false;
        }
        // 用 CGImage 精确渲染到明确的 RGBA8 缓冲，避免 NSBitmapImageRep 通道顺序差异导致全透明
        // Rasterize via CGImage into a known RGBA8 buffer to avoid channel-order surprises
        NSRect drawRect = NSMakeRect(0, 0, kS, kS);
        CGImageRef cg = [icon CGImageForProposedRect:&drawRect context:nil hints:nil];
        if (!cg)
        {
            cache[pid];
            return false;
        }
        std::vector<unsigned char> buf((size_t)kS * kS * 4, 0);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx =
            CGBitmapContextCreate(buf.data(), kS, kS, 8, kS * 4, cs, kCGImageAlphaPremultipliedLast);
        if (!ctx)
        {
            CGColorSpaceRelease(cs);
            cache[pid];
            return false;
        }
        CGContextDrawImage(ctx, CGRectMake(0, 0, kS, kS), cg);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        IconCache ic;
        ic.w = ic.h = kS;
        ic.px.resize((size_t)kS * kS);
        // 先统计是否有非零 alpha；若整图透明（读取异常），用亮度重建 alpha 使图标可见
        // If the alpha channel reads as all zero, rebuild it from luminance so the icon shows
        bool has_alpha = false;
        for (int i = 0; i < kS * kS; ++i)
            if (buf[i * 4 + 3] != 0)
            {
                has_alpha = true;
                break;
            }
        for (int i = 0; i < kS * kS; ++i)
        {
            unsigned char r = buf[i * 4 + 0], g = buf[i * 4 + 1], bl = buf[i * 4 + 2],
                          a = buf[i * 4 + 3];
            if (!has_alpha)
            {
                a = (unsigned char)std::max({r, g, bl});
                if (a > 0)
                {
                    r = 255;
                    g = 255;
                    bl = 255;
                } // 单色剪影兜底
            }
            ic.px[i] = ((uint32_t)a << 24) | ((uint32_t)bl << 16) | ((uint32_t)g << 8) | (uint32_t)r;
        }
        cache[pid] = std::move(ic);
        auto& c = cache[pid];
        px = c.px.data();
        w = c.w;
        h = c.h;
        return true;
    }
}

// ——— 系统环境 ———
// System environment: interface language, OS version and appearance.

// 系统界面语言是否为中文：读取 macOS 首选语言（AppleLanguages），以 zh 开头即中文
// Whether the system UI language is Chinese: read the macOS preferred language
bool SystemLanguageIsChinese()
{
    @autoreleasepool
    {
        NSArray<NSString*>* langs = [NSLocale preferredLanguages];
        if (langs.count == 0)
            return false;
        NSString* first = langs.firstObject;
        return first.length >= 2 && [[first substringToIndex:2] isEqualToString:@"zh"];
    }
}

// macOS 版本号（如 "27.0"）：kern.osproductversion
// macOS version string, e.g. "27.0"
std::string OsVersion()
{
    char buf[64] = {0};
    size_t len = sizeof(buf);
    if (sysctlbyname("kern.osproductversion", buf, &len, nullptr, 0) != 0)
        return std::string();
    return std::string(buf);
}

// 系统外观：AppleInterfaceStyle == "Dark" 为深色，否则浅色
// Read the system appearance: "Dark" means dark mode, otherwise light
bool SystemDarkMode()
{
    CFRef value(CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication));
    bool dark = false;
    if (value.Get())
    {
        if (CFGetTypeID(value.Get()) == CFStringGetTypeID())
            dark = CFStringCompare((CFStringRef)value.Get(), CFSTR("Dark"), 0) == kCFCompareEqualTo;
    }
    return dark;
}

} // namespace sys
