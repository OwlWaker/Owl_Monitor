// cocoa_window.mm - 原生窗口、输入法锚点与确认 sheet。
// Native window, IME anchor and the confirmation sheet.

#import <AppKit/AppKit.h>

#define GLFW_EXPOSE_NATIVE_COCOA
#include "cocoa_native.hpp"

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <stdexcept>

// macOS 原生窗口层实现：只碰 NSWindow / NSView，不 include 含 Point/Rect 的项目头。
// macOS window layer implementation: NSWindow/NSView only, no project header with Point/Rect.



// 输入法（IME）定位锚点视图：本身不画任何东西，只做两件事——
//   1) 作为窗口 first responder，把 NSTextInputClient 的文本回调转发回 GLFW 的 contentView；
//   2) 向系统上报候选框所在的屏幕矩形，让中文候选框跟着自绘搜索框的光标走。
// An invisible IME anchor view: forwards NSTextInputClient callbacks to the GLFW content
// view and reports the candidate-box rect, so the IME window follows the caret.
@interface ImeTextView : NSView <NSTextInputClient>
@property(nonatomic) NSRect imeRect;
@property(nonatomic, assign) NSView* hostView;
@end

@implementation ImeTextView
@synthesize imeRect = _imeRect;
@synthesize hostView = _hostView;

- (BOOL)acceptsFirstResponder
{
    return YES;
}
- (BOOL)becomeFirstResponder
{
    return YES;
}

// 不参与鼠标命中：点击/拖动直接落到 GLFW 的 contentView
// Never participate in Hit testing: clicks and drags must reach the content view
- (NSView*)hitTest:(NSPoint)point
{
    (void)point;
    return nil;
}

- (void)keyDown:(NSEvent*)event
{
    [_hostView keyDown:event];
}
- (void)keyUp:(NSEvent*)event
{
    [_hostView keyUp:event];
}
- (void)flagsChanged:(NSEvent*)event
{
    [_hostView flagsChanged:event];
}

- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange
{
    if (actualRange)
        *actualRange = range;
    return _imeRect;
}

- (void)insertText:(id)text replacementRange:(NSRange)replacementRange
{
    id<NSTextInputClient> host = (id<NSTextInputClient>)_hostView;
    if ([host respondsToSelector:@selector(insertText:replacementRange:)])
        [host insertText:text replacementRange:replacementRange];
}
- (void)setMarkedText:(id)text selectedRange:(NSRange)sel replacementRange:(NSRange)rep
{
    (void)text;
    (void)sel;
    (void)rep;
}
- (void)unmarkText
{
}
- (NSRange)selectedRange
{
    return NSMakeRange(NSNotFound, 0);
}
- (NSRange)markedRange
{
    return NSMakeRange(NSNotFound, 0);
}
- (BOOL)hasMarkedText
{
    return NO;
}
- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range
                                               actualRange:(NSRangePointer)actualRange
{
    (void)range;
    if (actualRange)
        *actualRange = NSMakeRange(NSNotFound, 0);
    return [[[NSAttributedString alloc] init] autorelease];
}
- (NSArray*)validAttributesForMarkedText
{
    return @[];
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point
{
    (void)point;
    return 0;
}
- (void)doCommandBySelector:(SEL)selector
{
    [self.nextResponder doCommandBySelector:selector];
}
@end

namespace platform
{
// 原生窗口的持有者：NSWindow 借用（GLFW 拥有），IME 视图由本结构体负责释放
// Owner of the native window: NSWindow is borrowed, the IME view is released here
struct CocoaWindow::Impl
{
    NSWindow* window = nil;
    ImeTextView* ime = nil;

    ~Impl()
    {
        if (ime)
        {
            [ime removeFromSuperview];
            [ime release];
            ime = nil;
        }
    }
};

CocoaWindow::CocoaWindow(GLFWwindow* window) : impl_(std::make_unique<Impl>())
{
    if (!window)
        throw std::runtime_error("CocoaWindow needs a GLFW window");

    NSWindow* win = glfwGetCocoaWindow(window);
    if (!win)
        throw std::runtime_error("The GLFW window has no NSWindow");

    impl_->window = win;
    // 透明标题栏：隐藏标题文字、内容延伸到标题栏下，但保留红绿灯三大键
    // Transparent title bar: hide the title, extend content under it, keep the traffic lights
    win.titleVisibility = NSWindowTitleHidden;
    win.titlebarAppearsTransparent = YES;
    win.styleMask |= NSWindowStyleMaskFullSizeContentView;

    NSView* content = win.contentView;
    if (!content)
        throw std::runtime_error("The NSWindow has no content view");

    // 挂上不可见的 IME 锚点视图并设为 first responder
    // Install the invisible IME anchor view and make it the first responder
    ImeTextView* ime = [[ImeTextView alloc] initWithFrame:content.bounds];
    if (!ime)
        throw std::runtime_error("Cannot create the IME anchor view");

    ime.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    ime.hostView = content;
    [content addSubview:ime];
    [win makeFirstResponder:ime];
    impl_->ime = ime;
}

CocoaWindow::~CocoaWindow() = default;

void* CocoaWindow::NativeWindow() const
{
    return impl_ ? (void*)impl_->window : nullptr;
}

void CocoaWindow::Drag(float x, float y)
{
    NSWindow* win = impl_ ? impl_->window : nil;
    if (!win)
        return;

    @autoreleasepool
    {
        // location 必须是窗口内坐标（Y 轴向上），而 GLFW 的 y 轴向下，因此翻转 Y
        // The gesture needs window coordinates with y up, while the app uses y down
        NSEvent* event = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                            location:NSMakePoint(x, win.frame.size.height - y)
                                       modifierFlags:0
                                           timestamp:NSProcessInfo.processInfo.systemUptime
                                        windowNumber:win.windowNumber
                                             context:nil
                                         eventNumber:0
                                          clickCount:1
                                            pressure:1.0];
        if (event)
            [win performWindowDragWithEvent:event];
    }
}

void CocoaWindow::SetImeRect(float x, float y, float width, float height)
{
    NSWindow* win = impl_ ? impl_->window : nil;
    ImeTextView* ime = impl_ ? impl_->ime : nil;
    if (!win || !ime)
        return;

    NSView* content = win.contentView;
    if (!content)
        return;
    // GLFW 窗口内坐标（左上原点，Y 向下）→ 窗口内坐标（左下原点，Y 向上）→ 屏幕坐标
    // Window points with y down -> window points with y up -> screen coordinates
    const float y_up = (float)content.frame.size.height - y;
    NSRect rect = NSMakeRect((CGFloat)x, (CGFloat)y_up, (CGFloat)width, (CGFloat)height);
    ime.imeRect = [win convertRectToScreen:rect];
    if (win.firstResponder != ime)
        [win makeFirstResponder:ime];
}

// ——— 确认 sheet ———
// Native confirmation sheet; Cocoa only, no project header with Point/Rect.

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
