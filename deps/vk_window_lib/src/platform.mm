#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/QuartzCore.h>
#include <algorithm>

#include <vk_window_lib/application.hpp>

#include "platform.hpp"

/** @brief Forwards GLFW application delegate messages and routes system termination into the library's event loop. */
@interface VKWindowLibApplicationObserver : NSObject <NSApplicationDelegate>
@property(nonatomic, retain) id<NSApplicationDelegate> previous_delegate;
@property(nonatomic) BOOL quit_requested;
@property(nonatomic) void (*wake)();
@end

@implementation VKWindowLibApplicationObserver
/** @brief Returns YES when this delegate or the wrapped GLFW delegate responds to the selector. */
- (BOOL)respondsToSelector:(SEL)selector
{
    return [super respondsToSelector:selector] || [self.previous_delegate respondsToSelector:selector];
}

- (id)forwardingTargetForSelector:(SEL)selector
{
    if ([self.previous_delegate respondsToSelector:selector]) return self.previous_delegate;

    return [super forwardingTargetForSelector:selector];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender
{
    (void)sender;
    self.quit_requested = YES;

    if (self.wake) self.wake();

    // Cancel AppKit's immediate termination so the main loop can release windows and GPU resources in dependency order.
    return NSTerminateCancel;
}

- (void)dealloc
{
    self.previous_delegate = nil;
    [super dealloc];
}

@end

namespace vk_window_lib
{

void ObjcRelease::operator()(void* object) const noexcept
{
    [(id)object release];
}

void BackdropRelease::operator()(void* view) const noexcept
{
    if (!view) return;

    [(NSView*)view removeFromSuperview];
    [(id)view release];
}

void* CreateApplicationObserver(void (*wake)())
{
    auto* observer = [[VKWindowLibApplicationObserver alloc] init];
    observer.wake = wake;
    observer.previous_delegate = NSApp.delegate;
    NSApp.delegate = observer;
    return observer;
}

void DestroyApplicationObserver(void* handle)
{
    auto* observer = static_cast<VKWindowLibApplicationObserver*>(handle);
    NSApp.delegate = observer.previous_delegate;
    [observer release];
}

bool IsApplicationQuitRequested(void* handle)
{
    return static_cast<VKWindowLibApplicationObserver*>(handle).quit_requested;
}

void ConfigureWindowStyle(void* native_window, const WindowOptions& options, bool transparent_framebuffer)
{
    NSWindow* window = static_cast<NSWindow*>(native_window);
    const bool hidden_titlebar = transparent_framebuffer && options.decorated;
    auto mask = window.styleMask;

    if (options.full_size_content || hidden_titlebar) mask |= NSWindowStyleMaskFullSizeContentView;

    else mask &= ~NSWindowStyleMaskFullSizeContentView;

    window.styleMask = mask;

    NSWindowTitleVisibility title_visibility = NSWindowTitleHidden;

    if (options.title_visible && !hidden_titlebar) title_visibility = NSWindowTitleVisible;

    window.titleVisibility = title_visibility;
    window.titlebarAppearsTransparent = hidden_titlebar;
    window.hasShadow = options.shadow;

    // Changing styleMask may recreate the standard buttons, so hidden state must be applied afterwards.
    BOOL hide_controls = YES;
    if (options.window_controls_visible) hide_controls = NO;

    [[window standardWindowButton:NSWindowCloseButton] setHidden:hide_controls];
    [[window standardWindowButton:NSWindowMiniaturizeButton] setHidden:hide_controls];
    [[window standardWindowButton:NSWindowZoomButton] setHidden:hide_controls];
    auto behavior = window.collectionBehavior;
    behavior &=
        ~(NSWindowCollectionBehaviorFullScreenPrimary | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorFullScreenNone);

    if (options.allow_fullscreen) behavior |= NSWindowCollectionBehaviorFullScreenPrimary;

    else behavior |= NSWindowCollectionBehaviorFullScreenNone;

    window.collectionBehavior = behavior;
}

static NSVisualEffectMaterial ToNativeMaterial(BackdropMaterial material)
{
    switch (material)
    {
    case BackdropMaterial::Titlebar: return NSVisualEffectMaterialTitlebar;
    case BackdropMaterial::Selection: return NSVisualEffectMaterialSelection;
    case BackdropMaterial::Menu: return NSVisualEffectMaterialMenu;
    case BackdropMaterial::Popover: return NSVisualEffectMaterialPopover;
    case BackdropMaterial::Sidebar: return NSVisualEffectMaterialSidebar;
    case BackdropMaterial::HeaderView: return NSVisualEffectMaterialHeaderView;
    case BackdropMaterial::Sheet: return NSVisualEffectMaterialSheet;
    case BackdropMaterial::WindowBackground: return NSVisualEffectMaterialWindowBackground;
    case BackdropMaterial::HudWindow: return NSVisualEffectMaterialHUDWindow;
    case BackdropMaterial::FullScreenUI: return NSVisualEffectMaterialFullScreenUI;
    case BackdropMaterial::ToolTip: return NSVisualEffectMaterialToolTip;
    case BackdropMaterial::ContentBackground: return NSVisualEffectMaterialContentBackground;
    case BackdropMaterial::UnderPageBackground: return NSVisualEffectMaterialUnderPageBackground;
    default: return NSVisualEffectMaterialUnderWindowBackground;
    }
}

static NSVisualEffectBlendingMode ToNativeBlending(BackdropBlending blending)
{
    if (blending == BackdropBlending::WithinWindow) return NSVisualEffectBlendingModeWithinWindow;

    return NSVisualEffectBlendingModeBehindWindow;
}

static NSVisualEffectState ToNativeState(BackdropState state)
{
    switch (state)
    {
    case BackdropState::Active: return NSVisualEffectStateActive;
    case BackdropState::Inactive: return NSVisualEffectStateInactive;
    default: return NSVisualEffectStateFollowsWindowActiveState;
    }
}

static CGFloat ClampBackdropRadius(float radius)
{
    return static_cast<CGFloat>(std::clamp(radius, 0.0f, 1024.0f));
}

/** @brief Creates a resizable rounded alpha mask and returns an owning reference. */
static NSImage* CreateRoundedBackdropMask(CGFloat radius)
{
    const CGFloat diameter = radius * 2.0 + 1.0;
    NSImage* image = [[NSImage alloc] initWithSize:NSMakeSize(diameter, diameter)];
    [image lockFocus];
    [[NSColor blackColor] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(0, 0, diameter, diameter) xRadius:radius yRadius:radius] fill];
    [image unlockFocus];
    image.capInsets = NSEdgeInsetsMake(radius, radius, radius, radius);
    image.resizingMode = NSImageResizingModeStretch;
    return image;
}

void* CreateWindowBackdrop(void* native_window, const WindowBackdropOptions& options)
{
    if (options.material == BackdropMaterial::None) return nullptr;

    @autoreleasepool
    {
        NSWindow* window = static_cast<NSWindow*>(native_window);
        NSView* content = window.contentView;
        NSView* host = content.superview;

        if (!host) return nullptr;

        NSView* backdrop = nil;

#if defined(MAC_OS_VERSION_26_0)
        if (options.material == BackdropMaterial::Glass)
        {
            if (@available(macOS 26.0, *))
            {
                NSGlassEffectView* glass = [[NSGlassEffectView alloc] initWithFrame:content.frame];
                NSGlassEffectViewStyle style = NSGlassEffectViewStyleRegular;

                if (options.glass_style == GlassEffectStyle::Clear) style = NSGlassEffectViewStyleClear;

                glass.style = style;
                glass.cornerRadius = ClampBackdropRadius(options.corner_radius);

                if (options.tint)
                {
                    const Color& tint = *options.tint;
                    glass.tintColor = [NSColor colorWithSRGBRed:tint.r green:tint.g blue:tint.b alpha:tint.a];
                }

#if defined(MAC_OS_VERSION_27_0)
                if (@available(macOS 27.0, *)) glass.effectIsInteractive = options.interactive;
#endif
                glass.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
                backdrop = glass;
            }
        }
#endif

        // Glass falls back to a window-wide background material on older systems or where the build SDK does not support it.
        if (!backdrop)
        {
            const bool glass_fallback = options.material == BackdropMaterial::Glass;
            BackdropMaterial material = options.material;

            if (glass_fallback) material = BackdropMaterial::UnderWindowBackground;

            NSVisualEffectView* effect = [[NSVisualEffectView alloc] initWithFrame:content.frame];
            effect.material = ToNativeMaterial(material);

            NSVisualEffectBlendingMode blending_mode = NSVisualEffectBlendingModeBehindWindow;

            if (!glass_fallback) blending_mode = ToNativeBlending(options.blending);

            effect.blendingMode = blending_mode;
            effect.state = ToNativeState(options.state);
            effect.emphasized = options.emphasized;
            effect.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

            const CGFloat radius = ClampBackdropRadius(options.corner_radius);

            if (radius > 0)
            {
                NSImage* mask = CreateRoundedBackdropMask(radius);
                effect.maskImage = mask;
                [mask release];
            }
            backdrop = effect;
        }

        if (!backdrop) return nullptr;

        [host addSubview:backdrop positioned:NSWindowBelow relativeTo:content];
        return backdrop;
    }
}

bool IsNativeWindowFullscreen(void* native_window)
{
    return (static_cast<NSWindow*>(native_window).styleMask & NSWindowStyleMaskFullScreen) != 0;
}

bool IsNativeWindowLiveResizing(void* native_window)
{
    return [static_cast<NSWindow*>(native_window) inLiveResize];
}

bool IsPreciseScrollEvent()
{
    NSEvent* event = NSApp.currentEvent;
    return event.type == NSEventTypeScrollWheel && event.hasPreciseScrollingDeltas;
}

bool TryGetPointerEventPosition(void* native_window, double& x, double& y)
{
    NSWindow* window = (__bridge NSWindow*)native_window;
    NSEvent* event = NSApp.currentEvent;
    if (!event || event.window != window ||
        (event.type != NSEventTypeLeftMouseDown && event.type != NSEventTypeLeftMouseUp && event.type != NSEventTypeRightMouseDown &&
         event.type != NSEventTypeRightMouseUp && event.type != NSEventTypeOtherMouseDown && event.type != NSEventTypeOtherMouseUp &&
         event.type != NSEventTypeScrollWheel))
    {
        return false;
    }
    // AppKit measures content positions from the bottom up; convert them to a top-left window origin here.
    NSView* view = window.contentView;
    const NSPoint point = [view convertPoint:event.locationInWindow fromView:nil];
    x = point.x;

    if (view.isFlipped) y = point.y;
    else y = NSHeight(view.bounds) - point.y;

    return true;
}

float GetNativeDisplayScale(void* native_window)
{
    return static_cast<float>([(NSWindow*)native_window backingScaleFactor]);
}

bool BeginNativeWindowDrag(void* native_window)
{
    NSWindow* window = static_cast<NSWindow*>(native_window);
    NSEvent* event = NSApp.currentEvent;

    if (IsNativeWindowFullscreen(native_window) || event.type != NSEventTypeLeftMouseDown || event.window != window) return false;

    [window performWindowDragWithEvent:event];
    return true;
}

bool IsCurrentEventDoubleClick(void* native_window)
{
    NSWindow* window = static_cast<NSWindow*>(native_window);
    NSEvent* event = NSApp.currentEvent;
    return event && event.type == NSEventTypeLeftMouseDown && event.window == window && event.clickCount >= 2;
}

void PerformNativeTitlebarDoubleClick(void* native_window)
{
    NSWindow* window = static_cast<NSWindow*>(native_window);

    if (IsNativeWindowFullscreen(native_window)) return;

    NSString* action = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];

    if ([action isEqualToString:@"None"]) return;

    if ([action isEqualToString:@"Minimize"]) [window miniaturize:nil];

    else [window zoom:nil];
}

MetalLayer CreateWindowMetalLayer(void* native_window)
{
    @autoreleasepool
    {
        NSView* view = [(NSWindow*)native_window contentView];

        if (!view) throw Error("The window has no content view");

        MetalLayer owner([[CAMetalLayer alloc] init]);
        auto* layer = (CAMetalLayer*)owner.get();

        if (!layer) throw Error("Cannot create the CAMetalLayer");

        layer.contentsScale = GetNativeDisplayScale(native_window);
        // Keep using the original content view so GLFW still receives its input events.
        view.wantsLayer = YES;
        view.layer = layer;
        return owner;
    }
}

void ConfigureMetalLayer(void* native_layer, bool transparent)
{
    CAMetalLayer* layer = (CAMetalLayer*)native_layer;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB;
    // Created drawables are the canvas conversion target, so access beyond render attachments must be allowed.
    layer.framebufferOnly = NO;
    layer.opaque = !transparent;
}

void PreserveMetalLayerContentsSize(void* native_layer)
{
    // MoltenVK resets contentsGravity to stretch when creating a swapchain.
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    static_cast<CAMetalLayer*>(native_layer).contentsGravity = kCAGravityTopLeft;
    [CATransaction commit];
}

void SetMetalLayerSize(void* native_layer, int width, int height, void* native_window)
{
    CAMetalLayer* layer = (CAMetalLayer*)native_layer;

    CGSize drawable_size = CGSizeZero;

    if (width > 0 && height > 0) drawable_size = CGSizeMake(width, height);

    layer.contentsScale = GetNativeDisplayScale(native_window);
    layer.drawableSize = drawable_size;
}

}
