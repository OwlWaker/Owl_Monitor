// environment.mm - 系统环境（仿 visual_ui 的一职责一文件）

#include "system.hpp"
#include "cf_ref.hpp"

#import <AppKit/AppKit.h>
#import <CoreFoundation/CoreFoundation.h>
#include <string>
#include <sys/sysctl.h>

// 系统环境查询的三个实现：全部是"读一个系统设置"，所以放在同一个翻译单元。
// 本文件只 include 不拖入 Point/Rect 的 system.hpp 与 CoreFoundation/AppKit：AppKit 的全局 Point/Rect 不会与项目类型冲突。
// The three environment queries live here; this unit includes only system.hpp plus
// CoreFoundation/AppKit, so AppKit's global Point/Rect cannot clash with project types.



namespace sys
{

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
