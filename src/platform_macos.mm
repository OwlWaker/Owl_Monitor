#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#import <AppKit/AppKit.h>
#include <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <vk_window_lib/application.hpp>

#include "platform.hpp"

using CFRef = std::unique_ptr<const void, decltype(&CFRelease)>;

namespace platform
{
namespace
{

void UnpremultiplyRgba(std::vector<uint8_t>& pixels)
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
