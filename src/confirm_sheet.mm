// confirm_sheet.mm - 确认 sheet（仿 visual_ui 的一职责一文件）

#include "cocoa_native.hpp"

#import <Cocoa/Cocoa.h>

// 原生确认 sheet：只碰 Cocoa，不 include 含 Point/Rect 的项目头。
// Native confirmation sheet: Cocoa only, no project header with Point/Rect.


namespace platform
{
void ConfirmSheet(void* native_window, const char* title, const char* message, const char* ok_label,
                  const char* cancel_label, void (*on_done)(int choice, void* user), void* user)
{
    NSWindow* window = (__bridge NSWindow*)native_window;
    if (!window)
    {
        if (on_done)
            on_done(0, user);
        return;
    }

    @autoreleasepool
    {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = [NSString stringWithUTF8String:title ? title : ""];
        alert.informativeText = [NSString stringWithUTF8String:message ? message : ""];
        [alert addButtonWithTitle:[NSString stringWithUTF8String:ok_label ? ok_label : "OK"]];
        [alert
            addButtonWithTitle:[NSString stringWithUTF8String:cancel_label ? cancel_label : "Cancel"]];

        // 非 ARC：alert 是我们 +1 的引用，completion handler 被 sheet 复制时再 retain 一次；
        // 回调结束后释放我们这一份，块捕获的那一份随块销毁。自绘 UI 之外只借用原生 sheet。
        // Non-ARC: release our +1 reference in the completion handler; the block capture
        // keeps the alert alive until the sheet finishes.
        [alert beginSheetModalForWindow:window
                      completionHandler:^(NSModalResponse response) {
                        const int choice = (response == NSAlertFirstButtonReturn) ? 1 : 0;
                        if (on_done)
                            on_done(choice, user);
                        [alert release];
                      }];
    }
}
} // namespace platform
