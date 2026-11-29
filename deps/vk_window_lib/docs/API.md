# VK Window Lib API

English | [中文](#中文)

A C++20 2D graphics library for macOS. Windows use AppKit, drawing uses Vulkan with MoltenVK. All public declarations are in the `vk_window_lib` namespace, and the drawing entry point is `Window`.

This document records the calling conventions of the current implementation. Interface signatures and default values can be checked against [application.hpp](../include/vk_window_lib/application.hpp), [drawing.hpp](../include/vk_window_lib/drawing.hpp), [graphics_device.hpp](../include/vk_window_lib/graphics_device.hpp), [texture.hpp](../include/vk_window_lib/texture.hpp), and [types.hpp](../include/vk_window_lib/types.hpp). Member declarations below omit the class qualifier, and each example program can be compiled and run independently.

## Reading Path

| Your task | Read first |
| --- | --- |
| Create a window and draw for the first time | [Getting Started](GETTING_STARTED.md) → [Integration and Minimal Program](#integration-and-minimal-program) → [Drawing Lifecycle](#drawing-lifecycle) |
| Display text | [Text and Glyph Cache](#text-and-glyph-cache) |
| Display images | [Textures](#textures) |
| Share textures or fonts across windows | [Graphics Device](#graphics-device) → [Input, Events, and Multiple Windows](#input-events-and-multiple-windows) |
| Handle device loss | [Device Status and Recovery](#device-status-and-recovery) |
| Debug Vulkan or run CI tests | [Validation Layer and Tests](#validation-layer-and-tests) |
| Upgrade versions or confirm compatibility | [Versioning and Compatibility](#versioning-and-compatibility) |

## Versioning and Compatibility

See the [Versioning and Compatibility Policy](COMPATIBILITY.md) for upgrade rules, deprecation macros, and threading contracts.

## Table of Contents

- [Reading Path](#reading-path)
- [Versioning and Compatibility](#versioning-and-compatibility)
- [Integration and Minimal Program](#integration-and-minimal-program)
- [Vulkan Presentation](#vulkan-presentation)
- [Coordinates and Colors](#coordinates-and-colors)
- [Drawing Lifecycle](#drawing-lifecycle)
- [Text and Glyph Cache](#text-and-glyph-cache)
- [Textures](#textures)
- [Graphics Device](#graphics-device)
- [Input, Events, and Multiple Windows](#input-events-and-multiple-windows)
- [Errors and Resource Lifetime](#errors-and-resource-lifetime)
- [Window Interface](#window-interface)
- [Application Interface](#application-interface)
- [Window Configuration and Events](#window-configuration-and-events)
- [Basic Types and Transforms](#basic-types-and-transforms)
- [Font Types](#font-types)
- [Exceptions and Statistics](#exceptions-and-statistics)
- [Validation Layer and Tests](#validation-layer-and-tests)
- [Common Issues Quick Reference](#common-issues-quick-reference)
- [Interface Boundaries](#interface-boundaries)
- [Naming Migration](#naming-migration)

## Integration and Minimal Program

| Public header | Contents |
| --- | --- |
| [`vk_window_lib/application.hpp`](../include/vk_window_lib/application.hpp) | Window, Application, window configuration, and event queue interfaces; includes drawing.hpp and texture.hpp |
| [`vk_window_lib/drawing.hpp`](../include/vk_window_lib/drawing.hpp) | Font configuration and render statistics; includes types.hpp |
| [`vk_window_lib/graphics_device.hpp`](../include/vk_window_lib/graphics_device.hpp) | Shared device handle, texture creation, and asynchronous loading; includes types.hpp |
| [`vk_window_lib/texture.hpp`](../include/vk_window_lib/texture.hpp) | Shared texture handle, region updates, and asynchronous loading tasks; includes graphics_device.hpp and types.hpp |
| [`vk_window_lib/types.hpp`](../include/vk_window_lib/types.hpp) | Colors, geometry, transforms, keyboard and mouse input types, texture options, integer pixel regions, base exceptions |
| [`vk_window_lib/version.hpp`](../include/vk_window_lib/version.hpp) | Compile-time version number and version string |
| [`vk_window_lib/color_palette.hpp`](../include/vk_window_lib/color_palette.hpp) | Optional palette constants, must be included explicitly |

Link through CMake after installation. If the library was installed to a custom directory, pass the installation directory to `CMAKE_PREFIX_PATH` when configuring the consumer project. For complete steps, see [Building and Installing: Installation and Integration](BUILDING.md#installation-and-integration).

```cmake
find_package(vk_window_lib CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE vk_window_lib::vk_window_lib)
```

Linking `vk_window_lib::vk_window_lib` gives the consumer Vulkan drawing and native windows. The installation package bundles the GLFW static library used at build time, and MoltenVK is located with the same rules in the build and installation configuration.

Building from source requires CMake 3.25+, a C++20 compiler, Vulkan headers, glslc, and MoltenVK. For steps, see [Building and Installing](BUILDING.md).

For a complete minimal program and first-run steps, see [Getting Started](GETTING_STARTED.md) and [README Quick Start](../README.md#quick-start).

Window acquires the shared runtime environment itself, so single-window programs do not need to create an Application. Window creation, destruction, event pumping, and font and drawing operations all run serially on the main thread; `Application::Wake` can be called from a worker thread.

| Need | Entry point |
| --- | --- |
| Repaint the whole window every frame | `Redraw(background) → Draw* → Present()` |
| Keep the previous frame and update only a rectangle | `RedrawRegion(region, background) → Draw* → Present()` |
| Draw text | `CacheText` before the frame, `DrawText` inside it |
| Draw images | `LoadTexture` or `CreateTexture` before the frame, `DrawTexture` inside it |
| Handle window events in the main loop | After each `Application::PollEvents`, loop `PollEvent` for every window |

The public API contains no widgets, themes, or layout.

## Vulkan Presentation

Each window keeps a linear premultiplied canvas with 16 bits per channel. `Redraw` repaints the whole canvas, `RedrawRegion` updates only the given region. After submission, Vulkan converts the whole canvas into the BGRA8 sRGB swapchain image acquired for that frame. Distance-field primitives sample both screen axes to estimate the antialiasing coverage band.

Drawing can be skipped while the window is hidden or minimized. When the swapchain is temporarily unavailable, keep pumping events and schedule a retry according to the return value of `Redraw` and `NeedsPresentationRetry`.

## Coordinates and Colors

| Value | Unit or meaning |
| --- | --- |
| Drawing Point, Rect, Size | Logical points; the drawing origin is the top-left of the target, with positive directions right and down |
| Window position, size, size limits | Content size and limits use logical points; window position uses screen logical coordinates and may be negative |
| Primitive radius, line width, shadow spread, font size | Logical points |
| Transform2D translation | Logical points; rotation angles are in degrees |
| GetMousePosition, event position | Logical points within the window |
| GetMousePixelPosition, GetPixelSize | Framebuffer physical pixels |
| Color | RGB is unpremultiplied sRGB-encoded, alpha is linear opacity; 0 is fully transparent and 1 is opaque |
| Application::Now, WaitEvents argument | Seconds |

Do not multiply by the display scale yourself; the library converts once at the drawing boundary. For example, at scale 2, 128×128 logical points correspond to 256×256 pixels.

Color is composited internally as linear premultiplied. `Color{1, 0, 0, 0.5f}` means semi-transparent red; callers do not premultiply RGB. Channels should be within `[0, 1]`; drawing entry points check finiteness but do not uniformly validate or clamp that range. `Color{}` is fully transparent black, and the four components of `Color color;` are uninitialized. `MakeColor` only constructs from the given values and performs no 0..255 conversion or range check.

Geometry arguments must be finite, and the geometry must remain representable after logical point conversion and after transformation; violations throw `UsageError`. Rectangles are not automatically flipped from negative widths or heights to positive values; see the corresponding sections for empty-size behavior at each entry point.

## Drawing Lifecycle

| Stage | Interfaces and constraints |
| --- | --- |
| Update input | PollEvents publishes the input snapshot for this round |
| Prepare before the frame | CacheText, RemoveTextCache, IsFontCached, text metric queries |
| Begin | Redraw or RedrawRegion; only one active drawing per window |
| Record | Draw*, transforms, clipping, ClearRect |
| End | Present or CancelDrawing |

When `Redraw` or `RedrawRegion` returns `false`, no drawing has started. Skip drawing and submission while the window is hidden, minimized, or a presentable target is temporarily unavailable. Arguments and call state are still validated while hidden or minimized, and backend errors may still throw.

Only one active drawing is allowed per Window at a time. After a successful begin, call `Present` or `CancelDrawing` to end it, then start the next drawing with the same Window.

| Interface | Allowed call stage |
| --- | --- |
| Redraw, RedrawRegion | When the current Window has no active drawing |
| Draw*, transform and clipping operations, GetTransform, Present | When the current Window has successfully started drawing and the current recording is still valid |
| CacheText, RemoveTextCache, IsFontCached, GetTextWidth, GetLineHeight, GetLineMetrics, GetTextInkBounds | When the current Window has no active drawing; these public entry points synchronize the display scale, and calling them during an active drawing throws UsageError |
| CancelDrawing | May be called repeatedly; safe even with no active drawing |

Event pumping and changes to window size, style, and similar state should be completed before drawing starts, so an active drawing does not span event pumping.

Every successful drawing start resets the transform to the identity matrix and resets clipping and its stack. Push/Pop can nest; a Pop without a matching Push throws `UsageError`. `ResetTransform` restores the identity matrix and clears the transform stack, after which the cleared levels can no longer be popped. Matrices compose by right multiplication: `Translation * Scale` scales local geometry first, then translates it.

Transforms affect primitives and text, but not clipping or clear regions. Those always use logical coordinates on the drawing target; see [Transform and Clipping](#transform-and-clipping).

## Text and Glyph Cache

All text arguments use UTF-8 `std::string_view` and are read according to their length; invalid UTF-8 sequences are handled as the replacement character U+FFFD. `DrawText` requires the complete text at the corresponding font size to be available, including glyphs produced by contextual shaping. Calling `CacheText` directly on the complete text that will be drawn is recommended; caching only an alphabet may not cover shaping results such as ligatures.

When any required glyph is missing, the entire text call throws `FontUsageError` before any part of that text is recorded, and the missing glyph is not cached automatically. Transparent text and text outside the clip region must still satisfy the caching contract.

| Interface | Behavior and boundaries |
| --- | --- |
| CacheText(text, size) | Prepares the required glyphs and horizontal subpixel phases; repeated calls for text already cached do not rasterize again. May throw Error because of font loading, atlas capacity, or a backend upload failure |
| RemoveTextCache(text, size) | Removes the glyph cache for that font size by code point; also affects other texts that share those glyphs. Empty text, uncached font sizes, or uncached glyphs need no special handling; the atlas allocation is not guaranteed to shrink immediately |
| IsFontCached(text, size) | Checks whether the code points of the complete input and the shaped glyphs are cached, without rasterizing or uploading missing glyphs; may perform shaping and must be called on the main thread. Empty text returns true |

The library computes the integer pixel font size used for caching as `floor(logical font size × current display scale + 0.5)`; the result must be within `1..16384`, and the original font size must be a finite positive number. Font size validation happens before font loading, and an invalid font size throws `FontUsageError`. The font size is checked even when the text is empty. When preparing the text needed for each redraw, always pass the logical font size to `CacheText`. The library reuses glyphs that already exist for the current scale and fills in glyphs for that scale when needed. Different logical font sizes may share the cache of the same pixel font size.

Glyphs are stored in the atlas by pixel font size. `FontConfig::max_size_caches` limits the number of published font sizes; when the limit is exceeded, the other least recently prepared font sizes are evicted. Prepare the full text needed for each round before drawing, and make sure the budget can hold the set of glyphs used at the same time.

When the atlas cannot append glyphs, `CacheText` rebuilds that font size with the glyphs from this request. A successful rebuild evicts the other glyphs of that font size. A cache or upload failure keeps the previously published glyphs. IsFontCached checks the complete input including line breaks, and DrawText validates and draws line by line.

`rect.y` in `DrawText` is the top of the first line's layout box, and the first baseline is `rect.y + GetLineMetrics(size).ascent`. `rect.x/w` determines the horizontal alignment range of each line; `rect.h` does not participate in vertical centering, clipping, or line wrapping. Only `\n` breaks lines explicitly; there is no automatic wrapping or ellipsis. `line_spacing` must be a finite positive number, and the distance between adjacent baselines is `GetLineHeight(size) × line_spacing`. An invalid `TextAlign` value throws `UsageError`.

| Metric | Return value |
| --- | --- |
| GetTextWidth(text, size) | Single-line layout width in logical points, including advances rather than visible ink width; 0 for an empty string. For multiline text, split by `\n` and take the maximum |
| GetLineMetrics(size) | ascent, descent, and line_gap of the primary font in logical points; in the current native font implementation, descent is a positive distance downward |
| GetLineHeight(size) | `ascent + descent + line_gap`, not multiplied by DrawText's line_spacing |
| GetTextInkBounds(text, size) | Vertical range of the actual ink of a single line relative to the baseline; downward is positive, the top is usually negative. Returns `{0, 0}` for an empty string or no visible ink; requires the text to be cached |

Width and line height metrics do not require the glyph cache and do not rasterize missing glyphs, but they may trigger lazy font loading. Metric results do not apply the drawing transform. The font size is used to normalize the sum of the ascent and descent of the font; the visible glyph height is not guaranteed to equal the font size exactly.

The typical order is `CacheText(text, size) → Redraw → DrawText → Present`. Cache operations and metric queries go before the redraw starts; clipping, transforms, and drawing go inside the active frame.

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window;
    constexpr float kFontSize = 20;
    constexpr std::string_view kText = "Explicit cached text\nHello, Vulkan";
    while (application.PollEvents())
    {
        bool close_requested = false;
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) close_requested = true;
        }
        if (close_requested) break;

        // Prepare the full text actually drawn in this frame first, including glyphs selected by contextual shaping.
        window.CacheText(kText, kFontSize);
        if (window.Redraw(vk_window_lib::color_white))
        {
            // The visible range is controlled by PushScissor; the DrawText rectangle is used for horizontal alignment and first-line positioning.
            window.PushScissor({20, 20, 400, 100});
            window.DrawText({20, 20, 400, 100}, kText, vk_window_lib::color_black,
                            kFontSize, vk_window_lib::TextAlign::Center, 1.2f);
            window.PopScissor();
            window.Present();
        }
        application.WaitEvents(1.0 / 60.0);
    }
}
```

## Textures

### Common Workflow

| Need | Entry point |
| --- | --- |
| Display an image from a file | `LoadTexture` → `DrawTexture` |
| Create from in-memory RGBA8 | `CreateTexture` → `DrawTexture` |
| Decode a large image in the background | `LoadTextureAsync` → `TryTake` / `Wait` |
| Update part of a texture | `Texture::Update` |
| Use mipmaps when minifying | `TextureOptions{.generate_mipmaps = true}` |

### Creation, Decoding, and Updates

```cpp
Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
Texture LoadTexture(std::string_view path, TextureOptions options = {});
TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {});
void Texture::Update(PixelRegion region, std::span<const std::uint8_t> rgba8);

struct TextureOptions
{
    bool generate_mipmaps = false;
};
```

| Interface | Rules |
| --- | --- |
| CreateTexture | Both axes of `size` must be positive; the length of `rgba8` must be `width * height * 4`; the origin is top-left, RGB is sRGB, and alpha is straight. The window must have no active drawing when called |
| LoadTexture | The path must not be empty or contain NUL; EXIF orientation is applied after ImageIO decoding, and the returned pixels and size are in display orientation. Decoding or upload failures throw `Error` |
| LoadTextureAsync | The background thread only performs ImageIO decoding; `Wait` blocks for the upload, and `TryTake` returns `nullopt` when not finished. A task can be taken only once; taking it outside a frame is recommended |
| generate_mipmaps | Creates a full mip chain; minification filters linearly between mips, while within a level `nearest` selects nearest-neighbor or linear sampling; magnification uses only the base level |
| Texture::Update | Replaces an integer pixel region; the region must lie entirely inside the texture, and the data length equals `width * height * 4`. With mipmaps, the mips are rebuilt and the device is waited to become idle so in-flight sampling is not overwritten |

Texture creation and updates both run outside a frame. The first upload waits for the upload fence, so data is already visible when sampled later from any window queue.

### macOS Native Images

`Window::CreateTextureFromImage(CGImage*, PixelSize, TextureOptions = {})` takes a borrowed Core Graphics image
(`CGImageRef`), resizes it to the requested pixel dimensions, and uploads it as straight sRGB RGBA8. Call it outside an active frame. A null image or nonpositive dimensions throw `UsageError`. Conversion and upload failures throw `Error`.

### Drawing

```cpp
void DrawTexture(Rect destination, const Texture& texture, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
void DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
```

| Parameter | Rules |
| --- | --- |
| destination | Target bounding box in logical points; the current transform and clipping still apply; drawing is skipped when width or height is not positive |
| source | Source rectangle in texture pixel coordinates with the origin at the top-left; must lie entirely inside the texture; the whole texture is used when omitted |
| rotation | Clockwise rotation around the center of destination in degrees; must be finite |
| nearest | true uses nearest-neighbor sampling, false uses linear sampling; orthogonal to mipmaps |
| tint | sRGB tint multiplied component-wise into texture RGB and alpha, then output to the premultiplied canvas; the default white means no tint |
| Invalid handle | An empty Texture or a texture belonging to another Vulkan device throws `UsageError` |

```cpp
const vk_window_lib::Texture icon = window.LoadTexture("icon.png");
const auto size = icon.GetSize();

if (window.Redraw(vk_window_lib::color_white))
{
    // Stretch the whole texture to 160×160 logical points.
    window.DrawTexture({20, 20, 160, 160}, icon);
    // Take only the top-left quarter, rotate 30 degrees, and sample with nearest neighbor.
    window.DrawTexture({220, 20, 160, 160}, icon, vk_window_lib::Rect{0, 0, size.width / 2.0f, size.height / 2.0f}, 30, true);
    window.Present();
}
```

### Lifetime and Device Ownership

- `Texture` is a copyable shared handle; copying does not copy pixels.
- `Reset()` only clears the current handle; the GPU texture is reclaimed when the last handle is reset or destroyed.
- A texture is bound to the shared device that created it; drawing it with a window on another device throws `UsageError`.
- As long as a `Texture` or `GraphicsDevice` handle remains, new windows automatically reuse that device.
- Old textures are not migrated after device loss; they must be recreated on the new device.

## Graphics Device

`GraphicsDevice` represents a shared Vulkan device with its pipelines, upload context, font atlases, and texture resources.

```cpp
enum class GraphicsDeviceStatus { Unavailable, Ready, Lost };

class GraphicsDevice
{
public:
    bool IsValid() const noexcept;
    bool IsUsable() const noexcept;
    GraphicsDeviceStatus GetStatus() const noexcept;
    std::uint64_t GetGeneration() const noexcept;
    bool IsSameDevice(const GraphicsDevice& other) const noexcept;
    bool CanUse(const Texture& texture) const noexcept;

    Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {}) const;
    Texture LoadTexture(std::string_view path, TextureOptions options = {}) const;
    TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {}) const;
};
```

### Explicit Device Sharing

- `WindowOptions::device` is empty: the window automatically acquires the current shared device, and creates one when no device is available.
- `WindowOptions::device` is non-empty: the window binds to that device; construction throws `Error` when the device is unusable.
- `Window::GetGraphicsDevice()` returns the device used by the current window.
- Explicitly passing the same device guarantees that multiple windows share textures, glyph atlases, and the upload context.

```cpp
vk_window_lib::Window first({.width = 320, .height = 200, .title = "First"});
vk_window_lib::Window second({.width = 320, .height = 200, .title = "Second", .device = first.GetGraphicsDevice()});
```

### Device Status and Recovery

| Status | Meaning | Application action |
| --- | --- | --- |
| `Unavailable` | Empty handle, initialization not finished, or upload state unavailable | Do not keep submitting; check construction and errors |
| `Ready` | The device and shared resources can accept work | Draw normally |
| `Lost` | A `VK_ERROR_DEVICE_LOST` has been received | Stop using the old windows and textures; destroy them and create new ones |

Old windows and textures are **not migrated automatically** after device loss. Recovery steps:

1. Stop using the old `GraphicsDevice`, windows, and textures.
2. Destroy the old windows (or stop using them).
3. Create new windows with `WindowOptions` that do not set `device`.
4. Check that `GetGeneration()` has changed, and recreate textures and font caches.

`GetGeneration()` is only for diagnostics and confirming the new device generation; it cannot be persisted across processes.

### Asynchronous Image Loading

```cpp
vk_window_lib::TextureLoadTask task = window.LoadTextureAsync("photo.jpg", vk_window_lib::TextureOptions{.generate_mipmaps = true});

if (task.IsReady())
{
    if (auto texture = task.TryTake(window.GetGraphicsDevice()))
    {
        // Draw *texture inside the frame.
    }
}
```

`TextureLoadTask` is a move-only one-shot task:

- The background thread only performs ImageIO decoding and never touches Vulkan.
- `Wait(device)` blocks and creates the texture; `TryTake(device)` returns `nullopt` when not finished.
- The task does not own the device; the caller must pass a device that is still valid.
- Destroying a task that is still decoding waits for the background thread to finish.

## Input, Events, and Multiple Windows

### Event Queue and Capacity

Each native notification is converted by the library into a `WindowEvent` and queued into the corresponding window's event queue. No user code runs inside native callbacks.

Each `Application::PollEvents` performs the following steps in order:

1. Pump native events and enqueue notifications into each window's event queue.
2. Publish input snapshots for all windows, synchronize drawing sizes, then report pending native callback exceptions.
3. Return the exit status. The application then loops `PollEvent` for each window, updates state, and calls `Redraw → Draw* → Present` as needed.

`Application::WaitEvents` is the blocking wait between two rounds. Native notifications received during the wait have already entered the event queue, but input snapshots are still published by the next `PollEvents`. Window operations may also enqueue events synchronously. If any `Window` is destroyed directly or indirectly while native events are being dispatched, the library prints diagnostics and terminates the process; decide whether to hide or destroy a window after consuming `CloseRequested` in the main loop.

`PollEvent` removes events in queue order; the overload with an argument returns `false` when the queue is empty, and the no-argument overload returns `nullopt`. Events are stored by value, so they can still be copied and saved after `PollEvent` returns.

| Rule | Behavior |
| --- | --- |
| Default capacity | 4096 per window |
| Configured capacity | `WindowOptions::event_queue_capacity`, must be positive |
| Capacity exhausted | The oldest event is dropped and counted in `GetDroppedEventCount()` |
| Consecutive `PointerMove` | Only the latest position is kept |
| Consecutive `Refresh` / `CloseRequested` | Merged into one event |
| Keyboard, text, scroll, and similar input | Kept individually |

The application should drain every window queue each round.

`IsKeyDown` and `IsMouseButtonDown` are held states; Pressed/Released are the press/release edges accumulated since the last poll. If a key is pressed and released within one poll, Pressed and Released can both be true while Down is false; system key repeat does not produce new Pressed edges, and repeats are distinguished by `repeat`. `Key::Count` and `MouseButton::Count` are count sentinels that cannot be used for queries; invalid enum values throw `UsageError`.

| Data | When it updates | Lifetime or consumption rules |
| --- | --- | --- |
| Key and mouse Down / Pressed / Released, GetTextInput, GetScrollDelta | Published for all windows together after the global PollEvents finishes native dispatch | Repeated queries in the same round do not consume it; the next round clears edges, text, and scroll, and keeps Down for keys still held |
| GetMousePosition, GetMousePixelPosition, IsFocused, window size and visibility, and similar queries | Queries the current native state at call time | Not part of the stable input snapshot above |
| WindowEvent | Queued when the native notification occurs | Retrieved one by one with PollEvent; entries are values and do not borrow window storage |

GetTextInput returns committed UTF-32 Unicode code points, including repeated input, and excludes input method preedit text. The returned string_view borrows window-internal storage; use or copy it before the next global PollEvents, and do not keep it past window destruction. Losing focus clears the pending held key and mouse states and transient input; Released edges are not artificially replayed.

When handling a click, use `event.position` from that `MousePress`, because `GetMousePosition()` after polling may already reflect subsequent movement. For the other `WindowEvent` fields, see [Event Payload](#event-payload). `precise` means the native event carries a precise scroll delta, not that it is necessarily in a momentum phase; the interface does not report gesture or momentum phases separately.

Precise scroll deltas are in logical points, while a regular wheel uses steps; x/y keep the native scroll direction and are not flipped to the application content coordinates. GetScrollDelta directly accumulates both axes for the round and does not carry the precise flag; use the Scroll event when the unit matters.

### Live Resize

Refresh, framebuffer size, and display scale changes are also enqueued. While dragging a window edge, AppKit may stay in an interactive resize loop until the mouse is released, so the regular main loop does not return. Call `SetLiveResizeCallback` to register a callback that runs synchronously inside the native size callback and can call `Redraw → Draw* → Present` directly during resizing; without a registered callback, the window keeps showing the last submitted frame. For example:

```cpp
window.SetLiveResizeCallback([&] {
    if (window.Redraw(color_white))
    {
        // Re-layout and draw using the current window size.
        window.Present();
    }
});
```

After the loop ends, events such as `Refresh`, `FramebufferResized`, and `ContentScaleChanged` become available in the queue, and the application uses them to re-layout and submit a full frame.

After a window submits, the application can query `NeedsPresentationRetry()` to decide when to call `Redraw` again. If acquiring a swapchain image fails, `Redraw` returns `false`, and the next explicit call retries the rebuild.

### Closing and Exiting

| Interface | Closing and exiting behavior |
| --- | --- |
| Application::PollEvents | Pumps global events and synchronizes all windows; returns false only for an application-level exit and does not stop because of a close request on one window |
| RequestClose | Enqueues CloseRequested into this window's queue; does not hide or destroy it immediately and does not request an application-level exit |
| PollEvent | Removes the event at the head of the queue; the application decides how to respond to CloseRequested |
| Application::IsQuitRequested | Only queries the application-level exit request and does not consume window events |

Call Application::PollEvents once per round in the main loop, then drain each window's event queue and process input snapshots. Every Application::PollEvents publishes new input snapshots for all windows. The Application does not exit automatically when all windows are hidden.

### Multi-Window Resources and Queues

| Resource | Sharing scope | Notes |
| --- | --- | --- |
| Vulkan instance, logical device, pipelines | Whole device | Reused by multiple windows |
| Upload context, glyph atlases | Whole device | Fonts are shared by path and `FontConfig` |
| Metal surface, swapchain, linear canvas, frame synchronization | Per window | Owned independently by each window |
| Submit/present queues | Preferred per window | Independent when the device has multiple compatible queue families; falls back to a shared queue otherwise |
| `Texture` | Whole device | Can be drawn in all windows using the same device |

When the device provides multiple compatible queue families, window destruction and swapchain rebuilds wait only for the owning window's queue instead of the whole device. `Texture::Update` still waits for the device to become idle to avoid overwriting in-flight sampling from other windows. On single-queue devices these operations still cause global coupling.

After the shared device is lost, existing windows remain unusable; new windows create a new device generation. For recovery steps, see [Device Status and Recovery](#device-status-and-recovery).

`WaitEvents` with a timeout requires a finite positive number of seconds, and events can wake it early. After the wait returns, call `PollEvents` to publish snapshots. `Wake` can wake an initialized event loop from a worker thread.

The application maintains deadlines and frame intervals itself; use `Application::Now()` to read the current seconds and pass the remaining time to `WaitEvents(seconds)`.

Multi-window example: closing either window only hides that window, and the application exits when both windows are hidden.

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application app;
    vk_window_lib::Window first({.title = "First"});
    vk_window_lib::Window second({.title = "Second"});
    bool first_open = true;
    bool second_open = true;
    while ((first_open || second_open) && app.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (first.PollEvent(event))
        {
            if (event.type != vk_window_lib::WindowEventType::CloseRequested) continue;

            first_open = false;
            first.Hide();
        }
        while (second.PollEvent(event))
        {
            if (event.type != vk_window_lib::WindowEventType::CloseRequested) continue;

            second_open = false;
            second.Hide();
        }
        if (!first_open && !second_open) break;

        for (vk_window_lib::Window* window : {&first, &second})
        {
            if (!window->IsVisible()) continue;

            if (!window->Redraw(vk_window_lib::color_white)) continue;

            window->DrawCircle({80, 80}, 30, vk_window_lib::color_blue);
            window->Present();
        }
        // Set the maximum wait for the next draw; native events can wake it early.
        app.WaitEvents(1.0 / 60.0);
    }
}
```

## Errors and Resource Lifetime

| Exception or query | Meaning |
| --- | --- |
| UsageError | Calling convention errors, including argument, resource ownership, call order, and window state conflicts |
| FontUsageError | Font or glyph cache errors, such as uncached text, an invalid font size, or a glyph bitmap that exceeds limits; derives from UsageError |
| WindowError | Native window errors; GetCode keeps the GLFW error code |
| Error | General resource or platform failures; the exceptions above all derive from it |
| IsDrawingUsable | Queries backend/device health; it does not mean the window is currently visible or can acquire a frame, and does not mean drawing has started |

When `Draw*` and `ClearRect` throw `UsageError` within an active frame, the commands recorded by that call are undone, and the caller can continue the current frame. Other exceptions during drawing command recording, or exceptions during submission, end the current drawing. Present ends the drawing both when it returns and when it throws, and can be called only once per frame.

CancelDrawing and destruction cancellation do not throw and do not clear backend health failures. Canceling an unsubmitted recording does not publish its contents; work already submitted to the backend cannot be undone, even if subsequent presentation fails. When cleanup and the main operation both fail, the backend keeps the main exception category and attaches cancellation diagnostics.

Exceptions in native callbacks do not cross the native callback stack; the library saves the first exception, publishes input snapshots for all windows first, and then reports it from the global PollEvents. An exception may be rethrown before the same PollEvents that triggered the callback returns, or it may come from an earlier WaitEvents or another native operation. While waiting to be reported, the data needed for input snapshots continues to be recorded; polling can continue after the exception is caught. Such exceptions need to be caught in the caller around PollEvents.

Window and Application are neither copyable nor movable. Windows and applications share the native runtime environment, which is cleaned up when the last Application or Window is released.

| Object or return value | Ownership and lifetime |
| --- | --- |
| Window | Owns the drawing implementation, event queue, and native window; must be destroyed after native event dispatch ends; destruction cancels unfinished drawings and unbinds native callbacks |
| Texture | Shared handle; the GPU texture is reclaimed when the last handle is released. Bound to the shared device it was created with and cannot be used with windows on another device |
| GetNativeHandle() | Returns a borrowed `NSWindow*` as `void*`; unusable after the Window is destroyed |
| Text arguments | The input must be valid during the corresponding call; the caller may release or modify the original input after the call returns |

All library exceptions can be caught uniformly with `catch (const vk_window_lib::Error&)`; operations such as standard container allocation may also throw `std::bad_alloc`, so not every C++ exception is guaranteed to be wrapped as Error.

## Window Interface

The following are all Window member declarations. Private fields are omitted; all public overloads, default arguments, explicit special members, and noexcept are kept.

### Construction and Destruction

A window owns the Vulkan drawing implementation and native resources. The WindowOptions object does not need to be kept after construction; construction failures are reported through exceptions. A hidden window still creates a native window and a Metal layer, and initializes the shared Vulkan backend when needed.

```cpp
explicit Window(const WindowOptions& options = {});
~Window();
Window(const Window&) = delete;
Window& operator=(const Window&) = delete;
```

### Redraw and Present

`Redraw` returns whether the whole-frame drawing started successfully. The default background `{}` is transparent black; pass a color explicitly when an opaque background is needed.

```cpp
void Present();
void CancelDrawing() noexcept;
bool Redraw(Color background = {});
bool RedrawRegion(Rect region, Color background = {});
bool IsDrawingUsable() const noexcept;
bool NeedsPresentationRetry() const;
RenderStats GetRenderStats() const;
std::vector<std::uint8_t> ReadPixels(PixelRegion region) const;
std::size_t GetDroppedEventCount() const noexcept;
void SetLiveResizeCallback(std::function<void()> callback);
```

| Interface | Exact meaning |
| --- | --- |
| Redraw | Clears the whole canvas, then composites background |
| RedrawRegion | Clears the pixels inside region and composites background, keeping the pixels outside the region from the last successfully submitted presentation |
| Present | Submits the current window frame and requests presentation; the display may show the image only later |
| NeedsPresentationRetry | Queries whether presentation for the window needs a retry; the application decides when to call Redraw next |
| CancelDrawing | Discards the current unsubmitted recording and keeps the previous canvas contents |
| GetRenderStats | Cumulative counters for this window's backend; not single-frame statistics for the last frame |
| ReadPixels | Waits for the owning window queue outside a frame, then reads back a physical pixel region of the canvas as top-left-origin, straight sRGB RGBA8; requires a successfully submitted frame |
| GetDroppedEventCount | Number of events dropped because of the event queue capacity limit since the window was created |
| SetLiveResizeCallback | Called synchronously inside the native size callback of AppKit interactive resize; callback exceptions are reported on the next PollEvents |

The `region` of `ReadPixels` uses framebuffer physical pixel coordinates with the origin at the top-left, and the right and bottom edges are exclusive. `x` and `y` must be non-negative, `width` and `height` must be positive, and the region must not exceed `GetPixelSize()`. The window must not be in an active drawing, and at least one frame must have been submitted successfully; otherwise `UsageError` is thrown. The return value is row-major with 4 bytes per pixel, has length `width * height * 4`, and the colors are straight sRGB RGBA8. The function waits for the owning window queue to become idle, so it suits screenshots and tests, not per-frame capture.

`region` uses logical coordinates with the top-left of the window as the origin. The four edges are rounded to the nearest pixel and then clipped to the framebuffer range. Components and boundaries must be finite, width and height must be non-negative, and invalid values throw `UsageError`. Pixels outside the region are also protected, including when calling `ClearScissor` or `ClearRect`.

Before the first presentation, after framebuffer size or display scale changes, and after a failed presentation request, `RedrawRegion` needs one successful `Redraw` and `Present` before it can start. It also returns `false` when the region is empty after clipping. For example, when the indicator area changes, try a partial redraw first and fall back to a full frame to restore the canvas:

```cpp
if (window.RedrawRegion(indicator_bounds, background))
{
    draw_indicator(window);
    window.Present();
}
else if (window.Redraw(background))
{
    draw_scene(window);
    window.Present();
}
```

`indicator_bounds` should cover the pixels affected by the previous and current drawing, including shadows and antialiasing edges. If other content lies inside the partial region, redraw it in the original layer order as well.

### Basic Shapes

The interfaces below must all be called during an active drawing. Drawing composites in call order; later content covers or blends onto earlier content. Rounded interfaces accept a single radius or independent per-corner radii; rectangle fill and stroke are completed in the same draw.

```cpp
void DrawRect(Rect rect, Color fill, Color border = {}, float thickness = 0);
void DrawRoundedRect(Rect rect, float radius, Color fill, Color border = {}, float thickness = 0);
void DrawRoundedRect(Rect rect, CornerRadii radii, Color fill, Color border = {}, float thickness = 0);
void DrawCircle(Point center, float radius, Color color);
void DrawCircleOutline(Point center, float radius, Color color, float thickness = 1);
void DrawTriangle(Point a, Point b, Point c, Color color);
void DrawLine(Point from, Point to, Color color, float thickness = 1);
void DrawRoundedOutline(Rect rect, float radius, Color color, float thickness = 1);
void DrawRoundedOutline(Rect rect, CornerRadii radii, Color color, float thickness = 1);
void DrawShadow(Rect rect, float radius, Color color, float spread);
void DrawShadow(Rect rect, CornerRadii radii, Color color, float spread);
```

| Shape / parameter | Behavior |
| --- | --- |
| DrawRect, DrawRoundedRect | rect is the outer boundary, and the border stroke goes inward; thickness is clamped to `[0, min(w, h)/2]`, and zero width draws no border. Without a border color, setting thickness alone produces no visible border |
| DrawRoundedOutline | Stroke only, with a transparent interior; the outer boundary and line width rules match rounded rectangles |
| Per-corner radii | Order is top-left, top-right, bottom-right, bottom-left; each corner is independently clamped to `[0, min(w, h)/2]` and is not scaled proportionally to the sum of adjacent radii |
| Empty rectangle size | When w or h of the rectangles above is less than or equal to zero, nothing is recorded; negative sizes are not flipped |
| DrawCircle | Keeps the subpixel center and radius; radius zero draws nothing, and a negative radius throws UsageError |
| DrawCircleOutline | The stroke goes inside the circle radius; a negative line width throws UsageError, zero draws nothing, and a line width greater than or equal to the radius produces a filled circle |
| DrawTriangle | Filled triangle with area-based antialiasing of the triangle's coverage of each pixel; three collinear points draw nothing |
| DrawLine | thickness is the full line width distributed on both sides of the center line, with round endpoints; zero or negative width draws nothing, and coincident endpoints form a dot. No pixel alignment is done |
| DrawShadow | Draws a fading shadow outside the rounded rectangle, with spread as the outward expansion distance; draws nothing when the body width or height or spread is less than or equal to zero. The caller offsets rect when an offset is needed, usually drawing the shadow before the body |

When the transform stack is empty, the bounds of rectangles and shadow bodies snap to the nearest physical pixel. A body that is empty after snapping produces no rectangle or shadow. After PushTransform, geometry is drawn as transformed, and circles and rings always keep subpixel centers and radii. Antialiasing may cover neighboring pixels outside the boundary. The "draws nothing" entry points above still require an active frame and finite arguments; zero size cannot be used to bypass state checks.

### Transform and Clipping

Transforms compose by right multiplication, and clipping and clearing still use the target canvas as their coordinate system. Geometry is transformed in logical coordinates before presentation; non-uniform scaling changes the appearance of shapes, strokes, and text together, and does not preserve screen line width or text font size automatically.

```cpp
void PushTransform(const Transform2D& transform);
void PopTransform();
void ResetTransform();
void SetScissor(Rect rect);
void PushScissor(Rect rect);
void PopScissor();
void ClearScissor();
void ClearRect(Rect rect);
Transform2D GetTransform() const;
```

| Operation | Effect on the current state |
| --- | --- |
| PushTransform(t) | Saves the current matrix and sets `current matrix * t`; GetTransform returns the current composed logical matrix |
| PopTransform / ResetTransform | Restores the most recently saved matrix / restores the identity matrix and clears the whole transform stack |
| SetScissor(rect) | Replaces the current user clip and restricts it to the redraw range of this frame; does not clear the existing PushScissor stack, so an earlier user clip can be expanded |
| PushScissor(rect) | Saves the current clip and sets it to the intersection with rect |
| PopScissor | Restores the most recently saved clip; throws UsageError when the stack is empty |
| ClearScissor | Restores the redraw range of this frame; does not clear the PushScissor stack, and later PopScissor still restores saved levels |
| ClearRect(rect) | Clears the intersection of rect and this frame's redraw range to transparent black; ignores the current user clip and transform |

The w/h of clipping and clearing must be non-negative. An empty clip masks subsequent shapes, and an empty clear keeps existing pixels. The library rounds the four edges of clipping and clearing to the nearest pixel, then restricts them to the framebuffer.

### Text and Cache

Caching, availability checks, and metrics run before the frame; DrawText only reads cached glyphs inside the frame. For the complete rules of shaping, cache keys, alignment, and metrics, see [Text and Glyph Cache](#text-and-glyph-cache).

```cpp
void CacheText(std::string_view text, float font_size);
void DrawText(Rect rect, std::string_view text, Color color, float font_size,
                  TextAlign align = TextAlign::Left, float line_spacing = 1);
void RemoveTextCache(std::string_view text, float font_size);
bool IsFontCached(std::string_view text, float font_size);
float GetTextWidth(std::string_view text, float font_size);
float GetLineHeight(float font_size);
LineMetrics GetLineMetrics(float font_size);
TextInkBounds GetTextInkBounds(std::string_view text, float font_size);
```

### Texture Operations

Creating textures runs outside a frame; DrawTexture only records commands inside an active frame. For pixel formats, sharing scope, and sampling rules, see [Textures](#textures).

```cpp
GraphicsDevice GetGraphicsDevice() const;
Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
Texture LoadTexture(std::string_view path, TextureOptions options = {});
TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {});
void DrawTexture(Rect destination, const Texture& texture, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
void DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
```

### Event Loop and Closing

The caller invokes polling and waiting separately. When updates need a fixed cadence, compute elapsed time in the main loop with `Application::Now()`.

```cpp
void RequestClose();
bool PollEvent(WindowEvent& event);
std::optional<WindowEvent> PollEvent();
```

`RequestClose` only enqueues `CloseRequested` and does not change window visibility. `PollEvent` removes native notifications and close requests one by one; the overload with an argument returns false when the queue is empty, and the no-argument overload returns `nullopt`. The event loop, window registration, and window event queue can only be used on the main thread that created the runtime environment; calls from other threads throw `UsageError`. The native close button also produces `CloseRequested`. For enqueue rules, snapshot publication timing, and multi-window ordering, see [Input, Events, and Multiple Windows](#input-events-and-multiple-windows).

The main loop below passes input events and size changes to the same handler and exits when it receives `CloseRequested`.

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window({.decorated = false});
    bool running = true;
    while (running && application.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) running = false;

            if (event.type == vk_window_lib::WindowEventType::Resized) window.SetTitlebarRegion({0, 0, event.size.width, 32});
        }
        if (!running) break;

        if (window.Redraw(vk_window_lib::color_white))
        {
            window.DrawRect({0, 0, window.GetSize().width, 32}, vk_window_lib::color_blue);
            window.Present();
        }
        application.WaitEvents(1.0 / 60.0);
    }
}
```

### Window Operations

The operations below use the main thread. Calling convention and state conflicts are reported through UsageError, and native call failures through WindowError or Error.

```cpp
void Show(bool activate = true);
void Hide();
void Focus();
void RequestAttention();
void Minimize();
void Maximize();
void Restore();
void SetFloating(bool enabled);
void SetResizable(bool enabled);
void SetMousePassthrough(bool enabled);
void Move(int x, int y);
void Resize(int width, int height);
void SetSizeLimits(const WindowSizeLimits& limits);
void SetTitle(std::string_view title);
void SetTitlebarRegion(Rect region);
void SetBackdrop(const WindowBackdropOptions& options);
```

| Operation | Preconditions and effects |
| --- | --- |
| Show(activate) | Shows the window; true requests activation and restores a minimized window, false does not activate actively |
| Hide | Hides the window |
| Focus | Can only activate a shown window; throws UsageError when hidden, call Show first |
| RequestAttention | Requests a system prompt to attract the user's attention and does not show the window automatically |
| Minimize / Restore | Minimizes / restores from a minimized or maximized state |
| Maximize | Requires a windowed, resizable, and non-modal window; setting resizable=false does not stop programmatic Resize but forbids Maximize |
| SetFloating | Sets the floating level |
| SetResizable | Not allowed while fullscreen; restores a maximized window before disabling. Affects the user's edge resize ability but does not disable Resize |
| SetMousePassthrough | Keeps visibility and passes pointer input to windows below. Does not hide automatically or remove existing focus |
| Move | Moves the top-left of the content area to screen logical coordinates; forbidden while fullscreen |
| Resize | Resizes the content area in logical units, must be positive and satisfy current limits; forbidden while fullscreen |
| SetSizeLimits | Validates and applies the limits, clamping the current size while windowed; only updates the limits while in system fullscreen |
| SetTitle | Copies the title text, which must not contain NUL; the system title value can still be changed when title_visible=false |
| SetTitlebarRegion | Sets the hit region of the self-drawn title bar; a left-button press on it drags the window automatically, and a double click performs the system title bar action. Disabled when width or height is not positive |
| SetBackdrop | Switches the window background effect and rebuilds the native view; materials other than None require a transparent framebuffer enabled when the window was created. None only removes the effect and does not change the transparency capability |

### Window Queries

IsPresentable means the window is visible and not minimized; whether drawing can start is determined by the return value of Redraw. IsFullscreen queries the system window fullscreen state.

GetPosition / GetSize are the logical position/size of the content area on screen, and GetPixelSize is the physical pixel size of the window framebuffer. GetDisplayScale is the current native backingScaleFactor; GetTitlebarRegion returns the hit region of the self-drawn title bar in content-area logical coordinates; GetBackdrop returns the current background effect configuration; for the type and lifetime of GetNativeHandle, see [Errors and Resource Lifetime](#errors-and-resource-lifetime).

```cpp
bool IsVisible() const;
bool IsPresentable() const;
bool IsHovered() const;
bool IsMinimized() const;
bool IsMaximized() const;
bool IsFullscreen() const;
bool IsFloating() const;
bool IsResizable() const;
bool IsMousePassthrough() const;
bool IsFocused() const;
float GetDisplayScale() const;
Rect GetTitlebarRegion() const;
WindowBackdropOptions GetBackdrop() const;
PixelSize GetPixelSize() const;
Point GetPosition() const;
Size GetSize() const;
WindowSizeLimits GetSizeLimits() const;
void* GetNativeHandle() const;
```

### Window Events and Input Snapshots

Held key and mouse states, edges, text, and scroll read the most recently published input snapshot; mouse positions are live native queries. GetMousePosition may lie outside the window and is not clamped to the content area; GetMousePixelPosition converts to physical pixels using the framebuffer size divided by the content size per axis, returns a floating-point value, and does not round.

```cpp
bool IsKeyDown(Key key) const;
bool IsKeyPressed(Key key) const;
bool IsKeyReleased(Key key) const;
bool IsMouseButtonDown(MouseButton button) const;
bool IsMouseButtonPressed(MouseButton button) const;
bool IsMouseButtonReleased(MouseButton button) const;
std::u32string_view GetTextInput() const;
Point GetMousePosition() const;
Point GetMousePixelPosition() const;
Point GetScrollDelta() const;
```

## Application Interface

### `Application`

Application only manages the shared native runtime environment; it does not own Windows created by the consumer and does not draw on their behalf. To query the main display before creating a window, construct an Application first. `Now`, `GetPrimaryWorkArea`, and `GetPrimaryRefreshRate` depend on an initialized runtime environment and should be called while at least one Application or Window is alive; old clock references must not be used after the runtime environment shuts down.

```cpp
class Application
{
public:
    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    void WaitEvents() const;
    void WaitEvents(double seconds) const;
    static void Wake() noexcept;
    bool PollEvents();
    bool IsQuitRequested() const;
    static double Now();
    static Rect GetPrimaryWorkArea();
    static std::optional<int> GetPrimaryRefreshRate();
};
```

| Method | Additional conventions |
| --- | --- |
| PollEvents, IsQuitRequested | Application-level exit and single-window close are two different states, see [Input, Events, and Multiple Windows](#input-events-and-multiple-windows) |
| WaitEvents / WaitEvents(seconds) | Respectively wait without a timeout / wait for at most the given seconds; notifications during the wait enter window event queues, but input snapshots are published only by a separate PollEvents |
| Now | Clock seconds of the current GLFW runtime environment, used to compute elapsed time; not a Unix timestamp, not for dates and times |
| GetPrimaryWorkArea | Screen logical rectangle of the main display's available work area; throws Error when there is no valid main display or work area |
| GetPrimaryRefreshRate | Integer refresh rate of the main display's current mode; returns nullopt when the mode cannot be obtained, and native query failures may still throw WindowError. It is not the refresh rate of the display containing the window, nor a live presentation rate |
| Wake | Only wakes the wait; does not publish snapshots and does not request exit. Must be called while the shared environment is still alive, can be called from a worker thread, and does not throw |

## Window Configuration and Events

### `WindowBackdropOptions`

Background effects use `NSVisualEffectView`. `material = Glass` uses `NSGlassEffectView` on macOS 26 and later, and falls back to `UnderWindowBackground` on older systems or with older SDKs.

```cpp
enum class BackdropMaterial
{
    None, Titlebar, Selection, Menu, Popover, Sidebar, HeaderView, Sheet,
    WindowBackground, HudWindow, FullScreenUI, ToolTip, ContentBackground,
    UnderWindowBackground, UnderPageBackground, Glass, Count
};
enum class BackdropBlending { BehindWindow, WithinWindow, Count };
enum class BackdropState { FollowsWindowActiveState, Active, Inactive, Count };
enum class GlassEffectStyle { Regular, Clear, Count };

struct WindowBackdropOptions
{
    BackdropMaterial material = BackdropMaterial::None;
    BackdropBlending blending = BackdropBlending::BehindWindow;
    BackdropState state = BackdropState::FollowsWindowActiveState;
    bool emphasized = false;
    float corner_radius = 0.0f;
    GlassEffectStyle glass_style = GlassEffectStyle::Regular;
    std::optional<Color> tint = std::nullopt;
    bool interactive = false;
};
```

| Field | Purpose |
| --- | --- |
| material | System material semantics; `Glass` uses Liquid Glass on macOS 26+, and older systems fall back to `UnderWindowBackground`. `UnderWindowBackground` is the classic whole-window blur, and `None` disables the effect |
| blending | `BehindWindow` composites with the desktop and other windows, suitable for window backgrounds; `WithinWindow` composites with content below it inside the window |
| state | Follows the window active state, or forces the active/inactive style |
| emphasized | Emphasized style for non-Glass materials |
| corner_radius | Non-negative corner radius; zero means no mask. Non-Glass materials use it as an alpha mask, and Glass uses it as native rounding |
| glass_style / tint / interactive | Used only by Glass; `interactive` requires macOS 27 and later |

```cpp
vk_window_lib::Window window({.width = 800,
                              .height = 450,
                              .backdrop = {.material = vk_window_lib::BackdropMaterial::Glass}});
```

When `material` is not `None`, the window automatically uses a transparent framebuffer, so `transparent` does not need to be set at the same time, and the title bar is hidden automatically. The effect view sits below the Vulkan content; a non-Glass whole-window background usually uses `BehindWindow`, and only transparent or semi-transparent drawn pixels reveal the blur. The system "Reduce Transparency" accessibility setting takes effect. `blending`, `state`, and `emphasized` apply only to non-Glass materials (including the old-system fallback of Glass); Glass uses `glass_style`, `tint`, `interactive`, and `corner_radius`.

`SetBackdrop` can switch materials at runtime and rebuilds the native effect view; materials other than `None` require a transparent framebuffer enabled when the window was created (`transparent=true` or a `backdrop` that is not `None`). Switching back to `None` only removes the effect view, and the window still keeps a transparent framebuffer. Glass falls back to `UnderWindowBackground` on older systems, where `glass_style`, `tint`, and `interactive` have no effect.

The blur radius is determined by the system material; AppKit does not expose an arbitrary radius parameter, and this library only uses public APIs.

### `WindowOptions`

C++20 designated initializers must follow declaration order. Transparency, window buttons, and title bar style are specified at creation; the title, position, size, self-drawn title bar region, and background effect can be updated at runtime through Window methods.

```cpp
struct WindowOptions
{
    int width = 800;
    int height = 450;
    std::string title = "VK Window Lib";
    std::optional<Point> position = std::nullopt;
    WindowSizeLimits size_limits{};
    bool resizable = true;
    bool allow_fullscreen = true;
    bool mouse_passthrough = false;
    bool visible = true;
    bool focus_on_show = true;
    bool floating = false;
    bool maximized = false;
    bool decorated = true;
    bool title_visible = true;
    bool window_controls_visible = true;
    bool full_size_content = false;
    Rect titlebar_region{};
    bool shadow = true;
    bool transparent = false;
    WindowBackdropOptions backdrop{};
    bool vsync = true;
    FontOptions font{};
    GraphicsDevice device{};
    std::size_t event_queue_capacity = 4096;
};
```

The following combinations have additional constraints at construction; violations throw UsageError:

| Configuration | Must satisfy |
| --- | --- |
| width, height, size_limits | Width and height are positive and within the limits; min_width/min_height > 0, and a maximum of 0 or greater than or equal to the corresponding minimum |
| position | Both axes are finite and representable by int; truncated toward zero into integer screen coordinates when the native window is created |
| title | The title does not contain NUL |
| titlebar_region | Components are all finite; disabled when width or height is not positive |
| backdrop | Enum values are valid; corner_radius is a finite non-negative number; tint components are all finite |
| full_size_content | decorated=true; title_visible is independent of the system title value |
| maximized=true | resizable=true |
| font.font_config | atlas_size >= 16, max_pages >= 1, max_size_caches >= 1; this configuration is checked at construction even when Lazy |
| device | An empty handle acquires the shared device automatically; a non-empty handle requires `IsUsable()` to be true, otherwise Error is thrown |
| event_queue_capacity | Must be positive; when the limit is reached the oldest event is dropped, observable through `GetDroppedEventCount()` |

`vsync` defaults to `true` and uses the Vulkan FIFO present mode. When set to `false`, IMMEDIATE mode is preferred, which may cause tearing; if the surface does not support it, the library falls back to FIFO, so it may still wait for vertical sync. With `transparent=true` and `decorated=true`, the system title bar background and title text are hidden automatically, and the content area extends under the title bar; `window_controls_visible` controls the macOS traffic light (close, minimize, zoom) buttons and defaults to `true`. With `decorated=false` there is no system title bar, and `window_controls_visible` has no effect. A `backdrop.material` other than `None` also automatically enables a transparent framebuffer and hides the title bar. A transparent background should also use drawing colors with alpha; enabling the transparency capability does not automatically make opaque primitives transparent.

`titlebar_region` describes the self-drawn title bar in content-area logical coordinates. When a left-button press hits the region, the library automatically starts a system window drag inside the native callback; a double click follows the system "double-click a window's title bar" preference to zoom, minimize, or do nothing, and the application still receives the corresponding MousePress in the event queue. It is disabled when width or height is not positive; after the window is resized, call `SetTitlebarRegion` to update it; it is ignored in system fullscreen. The region only affects title bar interaction; it does not clip drawing content or emulate the title bar context menu.

### `WindowSizeLimits`

```cpp
struct WindowSizeLimits
{
    int min_width = 1;
    int min_height = 1;
    int max_width = 0;
    int max_height = 0;
};
```

### `WindowEventType`

```cpp
enum class WindowEventType
{
    PointerMove,
    MousePress,
    MouseRelease,
    Scroll,
    KeyPress,
    TextInput,
    FocusLost,
    Refresh,
    Minimized,
    Restored,
    KeyRelease,
    FocusGained,
    PointerEnter,
    PointerLeave,
    CloseRequested,
    Moved,
    Resized,
    FramebufferResized,
    ContentScaleChanged,
    Maximized,
    Unmaximized
};
```

### `WindowEvent`

```cpp
struct WindowEvent
{
    WindowEventType type = WindowEventType::Refresh;
    Point position{};
    MouseButton button = MouseButton::Left;
    Point scroll{};
    bool precise = false;
    Key key = Key::Escape;
    KeyModifiers modifiers{};
    bool repeat = false;
    char32_t codepoint = 0;
    Point window_position{};
    Size size{};
    PixelSize pixel_size{};
    Point content_scale{};
};
```

### Event Payload

Only read the valid fields for the corresponding event. Fields not listed keep the struct defaults and cannot be used to infer real state; in particular, position for TextInput, FocusLost, and refresh events does not represent the mouse position.

| type | Valid payload | Trigger meaning |
| --- | --- | --- |
| PointerMove | position | Native pointer move position |
| MousePress / MouseRelease | position, button | Supported left, right, and middle button press/release; no mouse modifier payload |
| Scroll | position, scroll, precise | Precise input is a delta in logical points, and a regular wheel is steps |
| KeyPress | position, key, modifiers, repeat | First press or system repeat; position is taken when the event is queued, not the key hit target |
| TextInput | codepoint | Committed Unicode code point, with no preedit string or modifier state |
| KeyRelease | position, key, modifiers | Supported key release, including releases reported by GLFW when focus is lost |
| FocusGained | none | The window gained input focus |
| PointerEnter / PointerLeave | none | The pointer entered or left the window content area |
| CloseRequested | none | The system close button or RequestClose requested closing; the application decides whether to hide or destroy |
| Moved | window_position | The content area position on screen changed |
| Resized | size | The content area logical size changed |
| FramebufferResized | pixel_size | The framebuffer physical size changed |
| ContentScaleChanged | content_scale | The horizontal or vertical display scale changed |
| Maximized / Unmaximized | none | Entered or left the maximized state |
| FocusLost | none | The window lost focus; the next snapshot no longer keeps the held states from before the focus loss |
| Refresh | none | Native repaint requested or the display scale changed; consecutive refreshes are merged |
| Minimized / Restored | none | Entered/left the minimized state; Restored does not mean leaving maximized or fullscreen |

Use TextInput or GetTextInput for text input. Key release also updates the next round's IsKeyReleased snapshot. Close requests are retrieved with PollEvent; calling RequestClose only enqueues an event and does not change window state. Window size, framebuffer size, and scale are enqueued as separate native notifications, in an order determined by the platform.

## Basic Types and Transforms

### `Color`

```cpp
struct Color
{
    float r;
    float g;
    float b;
    float a;
};
```

### `MakeColor`

```cpp
inline constexpr Color MakeColor(float r, float g, float b, float a);
inline constexpr Color MakeColorFromHex(std::uint32_t rgb, float alpha = 1.0f);
inline constexpr Color WithAlpha(Color color, float alpha);
```

`MakeColorFromHex` converts packed `0xRRGGBB` to straight sRGB channels. `WithAlpha` replaces the linear opacity and preserves RGB.

The optional [color_palette.hpp](../include/vk_window_lib/color_palette.hpp) provides the following `inline constexpr Color` constants:

| Naming family | Available names or levels |
| --- | --- |
| Basic colors | color_black, color_white, color_transparent, color_red, color_green, color_blue, color_yellow, color_cyan, color_magenta |
| Scale colors | `color_{blue,sky,green,amber,orange,red,pink,purple,brown,gray}_{50,100,200,300,400,500,600,700,800,900}`; the braces denote optional words and are not part of the C++ identifiers |
| Semantic aliases | color_primary = color_blue_500; color_success = color_green_500; color_warning = color_amber_500; color_danger = color_red_500; color_info = color_sky_500 |

Basic colors and scale colors have alpha 1; only color_transparent is `{0, 0, 0, 0}`. Level 50 is the lightest and level 900 the darkest; the palette does not change automatically with the system appearance.

### `Point`

```cpp
struct Point
{
    Point() = default;
    constexpr Point(float x, float y);
    float x = 0.0f;
    float y = 0.0f;
    constexpr Point operator+(Point o) const;
};
```

### `Rect`

Rect is a plain geometry value type with no validity checks at construction. Its constructor and geometry operations are `constexpr`. Contains includes the top-left boundary and excludes the bottom-right boundary; a width or height of zero contains no points, and negative sizes are not normalized automatically. GetRight/GetBottom are `x+w` / `y+h`, and FromSize(w, h) is equivalent to `Rect{0, 0, w, h}`.

```cpp
struct Rect
{
    Rect() = default;
    constexpr Rect(float x, float y, float w, float h);
    constexpr bool Contains(float px, float py) const;
    constexpr float GetRight() const;
    constexpr float GetBottom() const;
    constexpr float GetCenterX() const;
    constexpr float GetCenterY() const;
    constexpr Point GetTopLeft() const;
    static constexpr Rect FromSize(float w, float h);
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};
```

### `Size`

```cpp
struct Size
{
    float width = 0.0f;
    float height = 0.0f;
};
```

### `PixelSize`

```cpp
struct PixelSize
{
    int width = 0;
    int height = 0;
};
```

### `CornerRadii`

```cpp
struct CornerRadii
{
    float top_left = 0.0f;
    float top_right = 0.0f;
    float bottom_right = 0.0f;
    float bottom_left = 0.0f;
};
```

### `Transform2D`

Uses the column-vector convention: `x' = m00*x + m01*y + tx`, `y' = m10*x + m11*y + ty`. `A * B` means B first, then A; with the Y axis pointing down, positive Rotation angles are clockwise and in degrees. Default construction is the identity matrix.

IsIdentity compares components exactly and does not use a floating-point tolerance. TryInvert returns false when the matrix is not invertible, contains non-finite values, or the result is not representable, and leaves the output object unchanged; other transform computations throw UsageError when the result is not representable. Scale allows zero or negative scaling and does not guarantee an invertible matrix.

```cpp
struct Transform2D
{
    float m00 = 1;
    float m01 = 0;
    float m10 = 0;
    float m11 = 1;
    float tx = 0;
    float ty = 0;
    bool IsIdentity() const noexcept;
    bool TryInvert(Transform2D& inverse) const noexcept;
    Point ToTransformed(Point point) const;
    static Transform2D Translation(float x, float y);
    static Transform2D Rotation(float degrees);
    static Transform2D Scale(float x, float y);
    Transform2D operator*(const Transform2D& other) const;
};
```

### `Key`

```cpp
enum class Key
{
    Escape,
    Space,
    Enter,
    Left,
    Right,
    Up,
    Down,
    A,
    D,
    S,
    W,
    B,
    C,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    T,
    U,
    V,
    X,
    Y,
    Z,
    Zero,
    One,
    Two,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    Nine,
    Tab,
    Backspace,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    LeftAlt,
    RightAlt,
    LeftSuper,
    RightSuper,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Apostrophe,
    Comma,
    Minus,
    Period,
    Slash,
    Semicolon,
    Equal,
    LeftBracket,
    Backslash,
    RightBracket,
    Grave,
    Count
};
```

### `MouseButton`

```cpp
enum class MouseButton
{
    Left,
    Right,
    Middle,
    Count
};
```

### `KeyModifiers`

```cpp
struct KeyModifiers
{
    bool shift = false;
    bool control = false;
    bool alt = false;
    bool super = false;
};
```

## Font Types

### `FontOptions`

When font_path is non-empty, the first font in that file is loaded from the UTF-8 path; a load failure throws Error. An empty path tries PingFang, Hiragino Sans GB, and STHeiti Light in that order. CoreText handles shaping, and CoreGraphics rasterizes glyphs into single-channel coverage.

```cpp
struct FontOptions
{
    std::string font_path;
    FontConfig font_config{};
    FontInitialization font_initialization = FontInitialization::Lazy;
};
```

### `FontConfig`

atlas_size is in pixels and is at least 16; max_pages and max_size_caches are at least 1. max_pages limits the number of published atlas pages per integer pixel font size, and transactions and in-flight backend resources may temporarily use more actual memory; max_size_caches limits the number of published font sizes. A configuration that is too small may make it impossible to cache a full text at once, which throws Error.

```cpp
struct FontConfig
{
    int atlas_size = 1024;
    int max_pages = 4;
    int max_size_caches = 8;
};
```

### `FontInitialization`

Eager loads and validates the font during Window construction and does not pre-cache any text; Lazy defers until the first operation that needs the font. Non-empty CacheText requests, metric queries, and DrawText can all trigger font loading; DrawText only uses cached glyphs and does not rasterize or automatically cache missing glyphs, and missing glyphs still throw `FontUsageError`. IsFontCached only queries an existing shared font cache and does not trigger loading. Windows on the same device that use the same font path and `FontConfig` share atlases and text caches, and the effect scope of `RemoveTextCache` is also the whole device.

```cpp
enum class FontInitialization
{
    Eager,
    Lazy
};
```

### `TextAlign`

```cpp
enum class TextAlign
{
    Left,
    Center,
    Right,
};
```

### `LineMetrics`

```cpp
struct LineMetrics
{
    float ascent = 0.0f;
    float descent = 0.0f;
    float line_gap = 0.0f;
};
```

### `TextInkBounds`

```cpp
struct TextInkBounds
{
    float top = 0.0f;
    float bottom = 0.0f;
};
```

## Exceptions and Statistics

### `Error`

```cpp
class Error : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};
```

### `UsageError`

```cpp
class UsageError : public Error
{
public:
    using Error::Error;
};
```

### `FontUsageError`

```cpp
class FontUsageError : public UsageError
{
public:
    using UsageError::UsageError;
};
```

### `WindowError`

```cpp
class WindowError : public Error
{
public:
    WindowError(const std::string& message, int code);
    int GetCode() const noexcept;
};
```

### `RenderStats`

RenderStats is a cumulative snapshot of the backend since creation, with no reset interface. Comparing two snapshots can estimate the work done over a period. Vulkan counts draws, after batching, that are written into command buffers and whole-canvas presentation conversions, and upload bytes include staging buffer alignment padding. Frames canceled before the backend starts executing do not increase the draw count, while backend recording or execution already completed before a failed submission still counts.

```cpp
struct RenderStats
{
    uint64_t recorded_draws = 0;
    uint64_t texture_upload_bytes = 0;
    uint64_t upload_submissions = 0;
    double upload_wait_ms = 0;
    uint64_t presentation_copy_pixels = 0;
};
```

## Validation Layer and Tests

### Enabling the Validation Layer

The validation layer is loaded through the Vulkan loader. Set `VK_WINDOW_LIB_VALIDATION=1` at runtime, and the library requires the following two items to be available, otherwise it throws `Error` before creating the device:

- `VK_LAYER_KHRONOS_validation`
- `VK_EXT_debug_utils`

For build, layer manifest, and test run commands, see [Building and Installing: Enabling the validation layer](BUILDING.md#enabling-the-validation-layer). GPU and soak tests in validation builds also check the validation layer error count; if the layer is unavailable or reports errors, the tests fail.

### Internal Diagnostics

`GetValidationErrorCount()` and `DebugMarkDeviceLost()` are internal test hooks under `src/` and are not part of the public compatibility API. Public applications should use `GraphicsDeviceStatus`, `IsUsable()`, and normal exception handling.

## Common Issues Quick Reference

| Symptom | Check and resolution |
| --- | --- |
| Redraw returns false | There is no active frame; skip Draw/Present and keep pumping events. Check for hidden, minimized, and temporarily unavailable target cases |
| DrawText throws an uncached text exception | Pass the complete text and logical font size to CacheText before the frame; check whether RemoveTextCache was called or the text was evicted by another font size or atlas request |
| Querying text width or IsFontCached inside a frame throws | Move the query before Redraw; public Window font entry points must synchronize the scale |
| A transparent rectangle cannot erase existing pixels | A primitive with alpha=0 does not erase the target; use ClearRect, which ignores the user clip |
| Frosted glass or background blur does not appear | Confirm backdrop.material is not None, or that the window was created with transparent=true; check whether the Redraw background is fully opaque. Effects cannot be enabled for an opaque window at runtime |
| DrawTexture throws UsageError | Confirm the texture is valid and created by the same shared device; source must lie entirely inside the texture, and the rotation angle must be finite |
| Textures or images do not appear | Confirm LoadTexture or CreateTexture did not throw, and check that the texture belongs to the same shared device as the target window |
| Multiple windows miss key edges or text | Call Application::PollEvents only once per round, then process all windows |
| Cannot start the next frame after Present or Draw throws | Call CancelDrawing first; check IsDrawingUsable, then fix the call or recreate the window and resources |

## Interface Boundaries

The library handles logical point to pixel conversion, texture uploads, and command recording internally, and applications draw through Window.

## Naming Migration

The following old interfaces have been renamed consistently, and callers must update them; arguments, return values, and behavior keep the original contracts.

`Window::PollEvents` has been removed: single-window loops use `Application::PollEvents` instead, then call `PollEvent` for each window to retrieve `CloseRequested`. Synchronous event callbacks and refresh callbacks have been replaced by the per-window event queue. `FontUsageError` now only means font or glyph cache errors; other calling convention errors use `UsageError`.

| Old name | Current name |
| --- | --- |
| `Application::QuitRequested` | `Application::IsQuitRequested` |
| `Application::PrimaryWorkArea` | `Application::GetPrimaryWorkArea` |
| `Application::PrimaryRefreshRate` | `Application::GetPrimaryRefreshRate` |
| `Window::ConsumeCloseRequest` | `Window::PollEvent` + `WindowEventType::CloseRequested` |
| `Window::BindEventCallback` | `Window::PollEvent` |
| `Window::BindRefreshCallback` | `WindowEventType::Refresh` |
| `Window::BeginNativeDrag` | `WindowOptions::titlebar_region` or `Window::SetTitlebarRegion` |
| `Window::DrawRoundedRectEx` | `Window::DrawRoundedRect(Rect, CornerRadii, ...)` |
| `Window::DrawRoundedOutlineEx` | `Window::DrawRoundedOutline(Rect, CornerRadii, ...)` |
| `Window::DrawShadowEx` | `Window::DrawShadow(Rect, CornerRadii, ...)` |

---

## 中文

[English](#vk-window-lib-api) | 中文

面向 macOS 的 C++20 2D 图形库。窗口使用 AppKit，使用 Vulkan 与 MoltenVK 绘制。所有公开声明位于 `vk_window_lib` 命名空间，绘图入口为 `Window`。

本文记录当前实现的调用约定。接口签名和默认值可对照 [application.hpp](../include/vk_window_lib/application.hpp)、[drawing.hpp](../include/vk_window_lib/drawing.hpp)、[graphics_device.hpp](../include/vk_window_lib/graphics_device.hpp)、[texture.hpp](../include/vk_window_lib/texture.hpp) 与 [types.hpp](../include/vk_window_lib/types.hpp)。后文的成员声明均省略类名限定，示例程序可分别编译运行。

### 阅读路线

| 你的任务 | 建议先读 |
| --- | --- |
| 第一次创建窗口并绘制 | [从零开始](GETTING_STARTED.md) → [接入与最小程序](#接入与最小程序) → [绘制生命周期](#绘制生命周期) |
| 显示文字 | [文字与字符缓存](#文字与字符缓存) |
| 显示图片 | [纹理](#纹理) |
| 多个窗口共享纹理/字体 | [图形设备](#图形设备) → [输入、事件与多窗口](#输入事件与多窗口) |
| 处理设备丢失 | [设备状态与恢复](#设备状态与恢复) |
| 调试 Vulkan 或运行 CI 测试 | [验证层与测试](#验证层与测试) |
| 升级版本或确认兼容性 | [版本与兼容](#版本与兼容) |

### 版本与兼容

升级规则、弃用宏和线程契约见[版本与兼容策略](COMPATIBILITY.md)。

### 目录

- [阅读路线](#阅读路线)
- [版本与兼容](#版本与兼容)
- [接入与最小程序](#接入与最小程序)
- [Vulkan 呈现](#vulkan-呈现)
- [坐标与颜色](#坐标与颜色)
- [绘制生命周期](#绘制生命周期)
- [文字与字符缓存](#文字与字符缓存)
- [纹理](#纹理)
- [图形设备](#图形设备)
- [输入、事件与多窗口](#输入事件与多窗口)
- [错误与资源寿命](#错误与资源寿命)
- [Window 接口](#window-接口)
- [Application 接口](#application-接口)
- [窗口配置与事件](#窗口配置与事件)
- [基础类型与变换](#基础类型与变换)
- [字体类型](#字体类型)
- [异常与统计](#异常与统计)
- [验证层与测试](#验证层与测试)
- [常见问题速查](#常见问题速查)
- [接口边界](#接口边界)
- [命名迁移](#命名迁移)

### 接入与最小程序

| 公开头 | 内容 |
| --- | --- |
| [`vk_window_lib/application.hpp`](../include/vk_window_lib/application.hpp) | Window、Application、窗口配置和事件队列接口；包含 drawing.hpp 与 texture.hpp |
| [`vk_window_lib/drawing.hpp`](../include/vk_window_lib/drawing.hpp) | 字体配置与渲染统计；包含 types.hpp |
| [`vk_window_lib/graphics_device.hpp`](../include/vk_window_lib/graphics_device.hpp) | 共享设备句柄、纹理创建与异步加载；包含 types.hpp |
| [`vk_window_lib/texture.hpp`](../include/vk_window_lib/texture.hpp) | 共享纹理句柄、区域更新与异步加载任务；包含 graphics_device.hpp 与 types.hpp |
| [`vk_window_lib/types.hpp`](../include/vk_window_lib/types.hpp) | 颜色、几何、变换、键鼠输入类型、纹理选项、整数像素区域、基础异常 |
| [`vk_window_lib/version.hpp`](../include/vk_window_lib/version.hpp) | 编译期版本号与版本字符串 |
| [`vk_window_lib/color_palette.hpp`](../include/vk_window_lib/color_palette.hpp) | 可选色板常量，须显式包含 |

安装后通过 CMake 接入。如果安装到了自定义目录，配置调用方工程时将安装目录传给 `CMAKE_PREFIX_PATH`。完整步骤见 [构建与安装：安装与接入](BUILDING.md#安装与接入)。

```cmake
find_package(vk_window_lib CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE vk_window_lib::vk_window_lib)
```

调用方链接 `vk_window_lib::vk_window_lib` 即可使用 Vulkan 绘制和原生窗口。安装包附带构建时使用的 GLFW 静态库，MoltenVK 由构建与安装配置使用同一套规则查找。

源码构建需要 CMake 3.25+、C++20 编译器、Vulkan 头文件、glslc 和 MoltenVK。步骤见 [构建与安装](BUILDING.md)。

完整的最小程序和首次运行步骤见 [从零开始](GETTING_STARTED.md) 和 [README 快速开始](../README.md#快速开始)。

Window 自行取得共享运行环境，单窗口程序不必另建 Application。窗口创建、销毁、事件泵送、字体和绘图操作均在主线程串行执行；`Application::Wake` 可从工作线程调用。

| 需求 | 入口 |
| --- | --- |
| 每帧重画整幅窗口 | `Redraw(background) → Draw* → Present()` |
| 保留上次画面，只更新指定矩形 | `RedrawRegion(region, background) → Draw* → Present()` |
| 绘制文字 | 帧前 `CacheText`，帧内 `DrawText` |
| 绘制图片 | 帧前 `LoadTexture` 或 `CreateTexture`，帧内 `DrawTexture` |
| 在主循环处理窗口事件 | 每轮 `Application::PollEvents` 后，对每个窗口循环 `PollEvent` |

公开 API 不包含控件、主题或布局。

### Vulkan 呈现

每个窗口保留一幅每通道 16 位的线性预乘画布。`Redraw` 重画整幅画布，`RedrawRegion` 只更新指定区域。提交后，Vulkan 将整幅画布转换到本次取得的 BGRA8 sRGB 交换链图像。距离场图元对两个屏幕轴取样以估算抗锯齿覆盖带。

窗口隐藏或最小化时可跳过绘制。交换链暂时不可用时继续泵送事件，并根据 `Redraw` 的返回值和 `NeedsPresentationRetry` 安排重试。

### 坐标与颜色

| 值 | 单位或含义 |
| --- | --- |
| 绘图 Point、Rect、Size | 逻辑点；绘图原点位于目标左上，向右、向下为正 |
| Window 的位置、大小、尺寸限制 | 内容区尺寸与限制使用逻辑点；窗口位置使用屏幕逻辑坐标，允许为负 |
| 图元半径、线宽、阴影扩散、字号 | 逻辑点 |
| Transform2D 的平移 | 逻辑点；旋转角度为度 |
| GetMousePosition、事件 position | 窗口内逻辑点 |
| GetMousePixelPosition、GetPixelSize | 帧缓冲物理像素 |
| Color | RGB 为未预乘的 sRGB 编码值，alpha 为线性不透明度；0 全透明，1 不透明 |
| Application::Now、WaitEvents 参数 | 秒 |

不要自行乘显示倍率，库在绘图边界转换一次。例如倍率为 2 时，128×128 逻辑点对应 256×256 像素。

颜色在内部按线性预乘合成。`Color{1, 0, 0, 0.5f}` 表示半透明红色，调用方不预乘 RGB。通道应在 `[0, 1]` 内；绘图入口检查有限性，但不统一检查或夹紧该范围。`Color{}` 是全透明黑色，`Color color;` 的四个分量未初始化。`MakeColor` 只按原值构造，不做 0..255 换算或范围检查。

几何参数必须有限，逻辑点转换后及变换后的几何也必须能表示；违反要求抛 `UsageError`。矩形不会自动把负宽高翻转为正值，各入口的空尺寸行为见对应章节。

### 绘制生命周期

| 阶段 | 接口与约束 |
| --- | --- |
| 更新输入 | PollEvents 发布本轮输入快照 |
| 帧前准备 | CacheText、RemoveTextCache、IsFontCached、文字度量查询 |
| 开始 | Redraw 或 RedrawRegion；同一窗口只能有一个活动绘制 |
| 录制 | Draw*、变换、裁剪、ClearRect |
| 结束 | Present 或 CancelDrawing |

`Redraw` 或 `RedrawRegion` 返回 `false` 时没有开始绘制。窗口隐藏、最小化或暂时不能取得可呈现目标时，跳过绘图和提交。隐藏和最小化时仍校验参数及调用状态，后端错误也可能抛异常。

每个 Window 同时只允许一个活动绘制。成功开始后，调用 `Present` 或 `CancelDrawing` 结束，再用同一 Window 开始下一次绘制。

| 接口 | 允许的调用阶段 |
| --- | --- |
| Redraw、RedrawRegion | 当前 Window 没有活动绘制时 |
| Draw*、变换/裁剪操作、GetTransform、Present | 当前 Window 已成功开始绘制，且本次录制仍有效时 |
| CacheText、RemoveTextCache、IsFontCached、GetTextWidth、GetLineHeight、GetLineMetrics、GetTextInkBounds | 当前 Window 没有活动绘制时；这些公开入口会同步显示倍率，在活动绘制中调用会抛 UsageError |
| CancelDrawing | 可重复调用；没有活动绘制时也安全 |

事件泵送和窗口尺寸、样式等变更应在绘制开始前完成，避免让活动绘制跨越事件泵送。

每次成功开始绘制都重置变换为单位矩阵，并重置裁剪及其栈。Push/Pop 可以嵌套；没有对应 Push 的 Pop 抛 `UsageError`。`ResetTransform` 恢复单位矩阵并清空变换栈，之后不能再 Pop 已清除的层。矩阵按右乘组合，`Translation * Scale` 表示先缩放局部几何，再平移。

变换影响图元和文字，不改变裁剪或清除区域。二者始终使用绘制目标上的逻辑坐标，详见[变换与裁剪](#变换与裁剪)。

### 文字与字符缓存

所有文字参数使用 UTF-8 `std::string_view`，按其长度读取；非法 UTF-8 序列按替换字符 U+FFFD 处理。`DrawText` 要求对应字号下的完整文本可用，包含上下文排版产生的字形。推荐直接对将要绘制的完整文本调用 `CacheText`；仅缓存字母表未必覆盖连字等排版结果。

缺少任一所需字形时，整次文字调用在录制该文本的任何部分之前抛 `FontUsageError`，不自动补缓存。透明文字、位于裁剪区外的文字仍须满足缓存约定。

| 接口 | 行为与边界 |
| --- | --- |
| CacheText(text, size) | 准备所需字形和水平亚像素相位；重复调用已命中的文本不重复光栅化。可能因字体加载、图集容量或后端上传失败而抛 Error |
| RemoveTextCache(text, size) | 按码点移除该字号的字符缓存；也会影响其他共享这些字符的文本。空文本、未缓存的字号或字符无需特别处理；不保证立即缩减图集分配 |
| IsFontCached(text, size) | 检查完整输入的码点及排版字形是否已缓存，不光栅化或上传缺字；可进行排版，须在主线程调用。空文本返回 true |

库用 `floor(逻辑字号 × 当前显示倍率 + 0.5)` 计算缓存使用的整数像素字号；结果须在 `1..16384`，原字号须为有限正数。字号校验发生在字体加载前，非法字号抛 `FontUsageError`。即使文本为空，也会检查字号。准备每次重绘需要的文字时，始终把逻辑字号传给 `CacheText`。库会复用当前倍率已有的字形，必要时补齐该倍率的字形。不同逻辑字号可能共享同一像素字号的缓存。

字形按像素字号存入图集。`FontConfig::max_size_caches` 限制已发布的字号数量，超过上限时淘汰最近最少准备的其他字号。每轮绘制前准备本轮需要的全文，并确保预算能容纳同时使用的字形集合。

图集无法追加字形时，`CacheText` 会用本次请求的字形重建该字号。重建成功会淘汰该字号的其他字形。缓存或上传失败会保留之前发布的字形。IsFontCached 检查包括换行在内的完整输入，DrawText 按行校验和绘制。

`DrawText` 的 `rect.y` 是首行排版顶部，首条基线为 `rect.y + GetLineMetrics(size).ascent`。`rect.x/w` 决定每一行的水平对齐范围，`rect.h` 不参与垂直居中、裁剪或折行。只有 `\n` 显式换行；不自动换行或添加省略号。`line_spacing` 须为有限正数，相邻基线间距为 `GetLineHeight(size) × line_spacing`。非法的 `TextAlign` 值会抛出 `UsageError`。

| 度量 | 返回值 |
| --- | --- |
| GetTextWidth(text, size) | 单行排版宽度，单位为逻辑点，包含前进量而非可见墨迹宽度；空串为 0。多行文本应自行按 `\n` 分行后取最大值 |
| GetLineMetrics(size) | 主字体的 ascent、descent 和 line_gap，单位为逻辑点；当前原生字体实现的 descent 为向下的正距离 |
| GetLineHeight(size) | `ascent + descent + line_gap`，不会乘 DrawText 的 line_spacing |
| GetTextInkBounds(text, size) | 单行实际墨迹相对基线的垂直范围；向下为正，顶部通常为负。空串或无可见墨迹返回 `{0, 0}`；要求文本已缓存 |

宽度和行高度量不要求字形缓存，不会光栅化缺字，但可触发惰性字体加载。度量结果未应用绘图变换。字号用于归一化字体的上升部和下降部之和，不保证可见字形高度恰好等于字号。

典型顺序为 `CacheText(text, size) → Redraw → DrawText → Present`。缓存操作和度量查询放在重绘开始前；裁剪、变换和绘制放在活动帧内。

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window;
    constexpr float kFontSize = 20;
    constexpr std::string_view kText = "显式缓存文字\nHello, Vulkan";
    while (application.PollEvents())
    {
        bool close_requested = false;
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) close_requested = true;
        }
        if (close_requested) break;

        // Prepare the full text actually drawn in this frame first, including glyphs selected by contextual shaping.
        window.CacheText(kText, kFontSize);
        if (window.Redraw(vk_window_lib::color_white))
        {
            // The visible range is controlled by PushScissor; the DrawText rectangle is used for horizontal alignment and first-line positioning.
            window.PushScissor({20, 20, 400, 100});
            window.DrawText({20, 20, 400, 100}, kText, vk_window_lib::color_black,
                            kFontSize, vk_window_lib::TextAlign::Center, 1.2f);
            window.PopScissor();
            window.Present();
        }
        application.WaitEvents(1.0 / 60.0);
    }
}
```

### 纹理

#### 常用流程

| 需求 | 入口 |
| --- | --- |
| 从文件显示图片 | `LoadTexture` → `DrawTexture` |
| 从内存 RGBA8 创建 | `CreateTexture` → `DrawTexture` |
| 后台解码大图 | `LoadTextureAsync` → `TryTake` / `Wait` |
| 更新纹理局部 | `Texture::Update` |
| 缩小时使用 mip | `TextureOptions{.generate_mipmaps = true}` |

#### 创建、解码与更新

```cpp
Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
Texture LoadTexture(std::string_view path, TextureOptions options = {});
TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {});
void Texture::Update(PixelRegion region, std::span<const std::uint8_t> rgba8);

struct TextureOptions
{
    bool generate_mipmaps = false;
};
```

| 接口 | 规则 |
| --- | --- |
| CreateTexture | `size` 两轴须为正；`rgba8` 长度必须为 `width * height * 4`；原点在左上，RGB 为 sRGB，alpha 为直通值。调用时窗口不能有活动绘制 |
| LoadTexture | 路径不能为空或含 NUL；ImageIO 解码后应用 EXIF 方向，返回的像素和尺寸均为显示方向。解码或上传失败抛 `Error` |
| LoadTextureAsync | 后台只做 ImageIO 解码；`Wait` 阻塞上传，`TryTake` 在未完成时返回 `nullopt`。任务只能取用一次，建议在帧外取用 |
| generate_mipmaps | 创建完整 mip 链；缩小时在 mip 间线性过滤，层内仍由 `nearest` 选择最近邻或线性采样；放大只使用基础层 |
| Texture::Update | 替换整数像素区域；区域必须完全落在纹理内，数据长度等于 `width * height * 4`。有 mip 时会重建 mip，并等待设备空闲以避免覆盖在途采样 |

纹理创建和更新都在帧外执行。首次上传会等待上传栅栏完成，确保随后使用任意窗口队列采样时数据已经可见。

#### macOS 原生图像

`Window::CreateTextureFromImage(CGImage*, PixelSize, TextureOptions = {})` 借用 Core Graphics 图像（`CGImageRef`），
将其缩放到指定像素尺寸，并按直通 sRGB RGBA8 上传。在帧外调用。空图像或非正尺寸会抛出 `UsageError`，转换或上传失败会抛出 `Error`。

#### 绘制

```cpp
void DrawTexture(Rect destination, const Texture& texture, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
void DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
```

| 参数 | 规则 |
| --- | --- |
| destination | 逻辑点目标外框；当前变换和裁剪继续生效；宽或高非正时跳过绘制 |
| source | 纹理像素坐标中的源矩形，原点在左上，必须完全落在纹理内；省略时使用整幅纹理 |
| rotation | 围绕 destination 中心顺时针旋转的角度，单位为度；须为有限数 |
| nearest | true 使用最近邻采样，false 使用线性采样；与 mipmap 正交 |
| tint | sRGB 色调，按分量乘到纹理 RGB 和 alpha 上，再输出预乘画布；默认白色表示不着色 |
| 失效句柄 | 空 Texture 或属于其他 Vulkan 设备的纹理抛 `UsageError` |

```cpp
const vk_window_lib::Texture icon = window.LoadTexture("icon.png");
const auto size = icon.GetSize();

if (window.Redraw(vk_window_lib::color_white))
{
    // Stretch the whole texture to 160×160 logical points.
    window.DrawTexture({20, 20, 160, 160}, icon);
    // Take only the top-left quarter, rotate 30 degrees, and sample with nearest neighbor.
    window.DrawTexture({220, 20, 160, 160}, icon, vk_window_lib::Rect{0, 0, size.width / 2.0f, size.height / 2.0f}, 30, true);
    window.Present();
}
```

#### 寿命与设备归属

- `Texture` 是可复制的共享句柄，复制不复制像素。
- `Reset()` 只清除当前句柄；最后一个句柄重置或销毁时回收 GPU 纹理。
- 纹理绑定创建它的共享设备；用其他设备的窗口绘制会抛 `UsageError`。
- 只要仍有 `Texture` 或 `GraphicsDevice` 句柄，后续新窗口会自动复用该设备。
- 设备丢失后旧纹理不会迁移；必须在新设备上重新创建。

### 图形设备

`GraphicsDevice` 表示一台共享 Vulkan 设备及其管线、上传上下文、字体图集和纹理资源。

```cpp
enum class GraphicsDeviceStatus { Unavailable, Ready, Lost };

class GraphicsDevice
{
public:
    bool IsValid() const noexcept;
    bool IsUsable() const noexcept;
    GraphicsDeviceStatus GetStatus() const noexcept;
    std::uint64_t GetGeneration() const noexcept;
    bool IsSameDevice(const GraphicsDevice& other) const noexcept;
    bool CanUse(const Texture& texture) const noexcept;

    Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {}) const;
    Texture LoadTexture(std::string_view path, TextureOptions options = {}) const;
    TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {}) const;
};
```

#### 显式设备共享

- `WindowOptions::device` 为空：窗口自动取得当前共享设备；没有可用设备时创建。
- `WindowOptions::device` 非空：窗口绑定该设备；设备不可用时构造抛 `Error`。
- `Window::GetGraphicsDevice()` 返回当前窗口使用的设备。
- 显式传入同一设备可保证多个窗口共享纹理、字形图集和上传上下文。

```cpp
vk_window_lib::Window first({.width = 320, .height = 200, .title = "First"});
vk_window_lib::Window second({.width = 320, .height = 200, .title = "Second", .device = first.GetGraphicsDevice()});
```

#### 设备状态与恢复

| 状态 | 含义 | 应用动作 |
| --- | --- | --- |
| `Unavailable` | 空句柄、初始化未完成或上传状态不可用 | 不要继续提交；检查构造和错误 |
| `Ready` | 设备和共享资源可提交工作 | 正常绘制 |
| `Lost` | 收到过 `VK_ERROR_DEVICE_LOST` | 停止使用旧窗口/纹理，销毁后重新创建 |

设备丢失后**不会自动迁移**旧窗口和纹理。恢复步骤：

1. 停止使用旧 `GraphicsDevice`、窗口和纹理。
2. 销毁旧窗口（或不再使用它们）。
3. 用不带 `device` 的 `WindowOptions` 创建新窗口。
4. 检查 `GetGeneration()` 已变化，并重新创建纹理和字体缓存。

`GetGeneration()` 只用于诊断和确认新设备代次，不能跨进程持久化。

#### 异步图片加载

```cpp
vk_window_lib::TextureLoadTask task = window.LoadTextureAsync("photo.jpg", vk_window_lib::TextureOptions{.generate_mipmaps = true});

if (task.IsReady())
{
    if (auto texture = task.TryTake(window.GetGraphicsDevice()))
    {
        // Draw *texture inside the frame.
    }
}
```

`TextureLoadTask` 是 move-only 的一次性任务：

- 后台线程只做 ImageIO 解码，不接触 Vulkan。
- `Wait(device)` 阻塞并创建纹理；`TryTake(device)` 未完成时返回 `nullopt`。
- 任务不持有设备；调用方必须传入仍有效的设备。
- 销毁仍在解码的任务会等待后台线程结束。

### 输入、事件与多窗口

#### 事件队列与容量

每条原生通知由库转换为 `WindowEvent` 并排入对应窗口的事件队列。原生回调内不执行用户代码。

每次 `Application::PollEvents` 依次执行以下步骤：

1. 泵送原生事件，把通知排入各窗口的事件队列。
2. 发布所有窗口的输入快照，同步绘制尺寸，再报告待处理的原生回调异常。
3. 返回退出状态。应用随后对每个窗口循环 `PollEvent`，更新状态，按需调用 `Redraw → Draw* → Present`。

`Application::WaitEvents` 是两轮之间的阻塞等待。等待期间收到的原生通知已进入事件队列，但输入快照仍由下一次 `PollEvents` 发布。窗口操作也可能同步排入事件。原生事件派发期间直接或间接析构任何 `Window`，库会输出诊断并终止进程；应在主循环消费 `CloseRequested` 后决定隐藏或销毁。

`PollEvent` 按入队顺序取出事件；带参数重载在队列为空时返回 `false`，无参数重载返回 `nullopt`。事件按值保存，`PollEvent` 返回后仍可复制和保存。

| 规则 | 行为 |
| --- | --- |
| 默认容量 | 每窗口 4096 |
| 配置容量 | `WindowOptions::event_queue_capacity`，必须为正 |
| 容量耗尽 | 丢弃最旧事件，累计到 `GetDroppedEventCount()` |
| 连续 `PointerMove` | 只保留最新位置 |
| 连续 `Refresh` / `CloseRequested` | 合并为一条 |
| 键盘、文字、滚动等 | 逐条保留 |

应用应每轮清空各窗口队列。

`IsKeyDown` 和 `IsMouseButtonDown` 是保持状态，Pressed/Released 是自上次轮询以来累计的按下/释放边沿。一次轮询内先按下再释放时，Pressed 与 Released 可以同时为 true，Down 为 false；系统按键重复不产生新的 Pressed，重复事件通过 `repeat` 区分。`Key::Count`、`MouseButton::Count` 是计数哨兵，不能用于查询，非法枚举值抛 `UsageError`。

| 数据 | 何时更新 | 寿命或消费规则 |
| --- | --- | --- |
| 键鼠 Down / Pressed / Released、GetTextInput、GetScrollDelta | 全局 PollEvents 完成原生派发后，统一发布所有窗口的快照 | 同一轮重复查询不消费；下一轮清除边沿、文本和滚动，保留仍按住的 Down |
| GetMousePosition、GetMousePixelPosition、IsFocused、窗口尺寸和可见性等 | 调用时查询当前原生状态 | 不属于上述稳定输入快照 |
| WindowEvent | 原生通知发生时入队 | 由 PollEvent 逐条取出；条目是值，不借用窗口存储 |

GetTextInput 返回已提交的 UTF-32 Unicode 码点，包含重复输入，不包含输入法预编辑文本。返回的 string_view 借用窗口内部存储，应在下一次全局 PollEvents 前使用或复制，不能留到窗口析构后。窗口失焦会清除待发布的键鼠保持状态及瞬时输入；不会人为补发 Released 边沿。

处理一次点击时应使用该次 `MousePress` 的 `event.position`，因为轮询后的 `GetMousePosition()` 可能已经反映随后发生的移动。其他 `WindowEvent` 字段见[事件载荷](#事件载荷)。`precise` 表示原生事件带精确滚动增量，不表示它必处于惯性滚动阶段；接口不单独报告手势/惯性阶段。

精确滚动的增量为逻辑点，普通滚轮为步数；x/y 保留原生滚动方向，没有按应用内容坐标翻转。GetScrollDelta 直接累加本轮两轴增量，不携带 precise 标记；需要区分单位时使用 Scroll 事件。

#### 实时缩放

刷新、帧缓冲尺寸和显示倍率变化也会入队。拖动窗口边缘时，AppKit 可能在松开鼠标前一直处于交互缩放循环，常规主循环不会返回。可调用 `SetLiveResizeCallback` 注册一个在原生尺寸回调内同步执行的回调，在缩放过程中直接 `Redraw → Draw* → Present`；未注册回调时窗口继续显示上次提交的画面。例如：

```cpp
window.SetLiveResizeCallback([&] {
    if (window.Redraw(color_white))
    {
        // Re-layout and draw using the current window size.
        window.Present();
    }
});
```

循环结束后队列中可取得 `Refresh`、`FramebufferResized`、`ContentScaleChanged` 等事件，应用据此重新布局并提交整帧。

窗口提交后，应用可查询 `NeedsPresentationRetry()`，决定何时再次调用 `Redraw`。获取交换链图像时遇到失效，`Redraw` 返回 `false`，下次显式调用时再尝试重建。

#### 关闭与退出

| 接口 | 关闭与退出行为 |
| --- | --- |
| Application::PollEvents | 泵送全局事件并同步所有窗口；仅应用级退出时返回 false，不因某个窗口的关闭请求而停止 |
| RequestClose | 向本窗口队列排入 CloseRequested，不立即隐藏或销毁，不请求应用级退出 |
| PollEvent | 取出队首事件；CloseRequested 由应用决定如何响应 |
| Application::IsQuitRequested | 只查询应用级退出请求，不消费窗口事件 |

主循环每轮调用一次 Application::PollEvents，再清空各窗口的事件队列并处理输入快照。每次 Application::PollEvents 都会发布所有窗口的新输入快照。Application 不会因所有窗口都隐藏而自动退出。

#### 多窗口资源与队列

| 资源 | 共享范围 | 说明 |
| --- | --- | --- |
| Vulkan 实例、逻辑设备、管线 | 整个设备 | 多个窗口复用 |
| 上传上下文、字形图集 | 整个设备 | 字体按路径和 `FontConfig` 共享 |
| Metal 表面、交换链、线性画布、帧同步 | 每个窗口 | 窗口独立拥有 |
| 提交/呈现队列 | 每窗口优先 | 设备有多个兼容队列族时独立；不足时回退共享队列 |
| `Texture` | 整个设备 | 可在所有使用同一设备的窗口绘制 |

设备提供多个兼容队列族时，窗口析构和交换链重建只等待所属窗口队列，不再直接等待整个设备。`Texture::Update` 仍需等待设备空闲，避免覆盖其他窗口的在途采样。单队列设备上这些操作仍会造成全局耦合。

共享设备丢失后已有窗口保持不可用；新建窗口会创建新的设备代次。恢复步骤见[设备状态与恢复](#设备状态与恢复)。

带超时的 `WaitEvents` 要求有限正秒数，事件可以提前唤醒。等待返回后，调用 `PollEvents` 发布快照。`Wake` 可从工作线程唤醒已初始化的事件循环。

应用自行维护截止时间和帧间隔，可用 `Application::Now()` 读取当前秒数，并把剩余时间传给 `WaitEvents(seconds)`。

多窗口示例：关闭任一窗口时只隐藏该窗口，两个窗口都隐藏时退出。

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application app;
    vk_window_lib::Window first({.title = "First"});
    vk_window_lib::Window second({.title = "Second"});
    bool first_open = true;
    bool second_open = true;
    while ((first_open || second_open) && app.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (first.PollEvent(event))
        {
            if (event.type != vk_window_lib::WindowEventType::CloseRequested) continue;

            first_open = false;
            first.Hide();
        }
        while (second.PollEvent(event))
        {
            if (event.type != vk_window_lib::WindowEventType::CloseRequested) continue;

            second_open = false;
            second.Hide();
        }
        if (!first_open && !second_open) break;

        for (vk_window_lib::Window* window : {&first, &second})
        {
            if (!window->IsVisible()) continue;

            if (!window->Redraw(vk_window_lib::color_white)) continue;

            window->DrawCircle({80, 80}, 30, vk_window_lib::color_blue);
            window->Present();
        }
        // Set the maximum wait for the next draw; native events can wake it early.
        app.WaitEvents(1.0 / 60.0);
    }
}
```

### 错误与资源寿命

| 异常或查询 | 含义 |
| --- | --- |
| UsageError | 调用约定错误，包括参数、资源归属、调用顺序和窗口状态冲突 |
| FontUsageError | 字体或字形缓存错误，例如未缓存文字、字号非法或字形位图超限；派生自 UsageError |
| WindowError | 原生窗口错误；GetCode 保留 GLFW 错误码 |
| Error | 通用资源或平台失败；上述异常均继承它 |
| IsDrawingUsable | 查询后端/设备健康状态，不表示窗口当前可见、可取得帧，也不表示已开始绘制 |

`Draw*` 和 `ClearRect` 在活动帧中抛出 `UsageError` 时，撤销该次调用录制的命令，调用方可以继续当前帧。绘制命令录制中出现其他异常，或提交阶段出现异常，都会结束当前绘制。Present 在返回或抛出异常时都结束本次绘制，每帧只能调用一次。

CancelDrawing 和析构取消不抛异常，不会清除后端健康故障。取消未提交的录制不会发布其中内容；已提交给后端的工作无法撤销，即使后续呈现失败。清理与主操作同时失败时，后端保留主异常类别并附带取消诊断。

原生回调中的异常不会跨越原生回调栈；库保存首个异常，先发布所有窗口的输入快照，再在全局 PollEvents 报告。异常可能在触发回调的同一次 PollEvents 返回前重抛，也可能来自此前 WaitEvents 或其他原生操作。待报告期间继续记录输入快照所需的数据；捕获异常后可继续轮询。需要在调用 PollEvents 的外层捕获这类异常。

Window 与 Application 均不可复制、不可移动。窗口和应用共享原生运行环境，最后一个 Application 或 Window 释放时清理该环境。

| 对象或返回值 | 所有权与寿命 |
| --- | --- |
| Window | 拥有绘图实现、事件队列和原生窗口；须在原生事件派发结束后析构，析构时取消未结束的绘制并解除原生回调 |
| Texture | 共享句柄；最后一个句柄释放时回收 GPU 纹理。与创建时的共享设备绑定，不能用于其他设备上的窗口 |
| GetNativeHandle() | 以 `void*` 返回借用的 `NSWindow*`；Window 析构后不可使用 |
| 文本参数 | 输入在对应调用期间必须有效；调用方可在调用返回后释放或修改原输入 |

库异常均可通过 `catch (const vk_window_lib::Error&)` 统一捕获；标准容器分配等操作也可能抛 `std::bad_alloc`，不保证所有 C++ 异常都包装为 Error。

### Window 接口

以下均为 Window 成员声明。省略私有字段，保留全部公开重载、默认参数、显式特殊成员与 noexcept。

#### 构造与析构

窗口拥有 Vulkan 绘图实现与原生资源。构造完成后无需保留 WindowOptions 对象；构造失败通过异常报告。隐藏窗口也会创建原生窗口和 Metal 图层，并在需要时初始化共享的 Vulkan 后端。

```cpp
explicit Window(const WindowOptions& options = {});
~Window();
Window(const Window&) = delete;
Window& operator=(const Window&) = delete;
```

#### 重绘与提交

`Redraw` 返回是否成功开始整帧绘制。默认背景 `{}` 为透明黑色；需要不透明背景时可显式传入颜色。

```cpp
void Present();
void CancelDrawing() noexcept;
bool Redraw(Color background = {});
bool RedrawRegion(Rect region, Color background = {});
bool IsDrawingUsable() const noexcept;
bool NeedsPresentationRetry() const;
RenderStats GetRenderStats() const;
std::vector<std::uint8_t> ReadPixels(PixelRegion region) const;
std::size_t GetDroppedEventCount() const noexcept;
void SetLiveResizeCallback(std::function<void()> callback);
```

| 接口 | 精确含义 |
| --- | --- |
| Redraw | 清除整幅画布，再合成 background |
| RedrawRegion | 清除 region 内的像素并合成 background，区域外保留上次成功提交呈现的像素 |
| Present | 提交当前窗口帧并请求呈现；显示器可能稍后才显示画面 |
| NeedsPresentationRetry | 查询窗口呈现是否待重试；应用决定下次调用 Redraw 的时间 |
| CancelDrawing | 放弃当前未提交的录制，保留上次画布内容 |
| GetRenderStats | 本窗口后端的累计计数；不是上一帧的单帧统计 |
| ReadPixels | 帧外等待所属窗口队列后，把画布物理像素区域回读为左上原点、直通 sRGB RGBA8；要求已经成功提交过画面 |
| GetDroppedEventCount | 自窗口创建以来因事件队列容量上限丢弃的事件数量 |
| SetLiveResizeCallback | 在 AppKit 交互缩放的原生尺寸回调内同步调用；回调异常延迟到下一次 PollEvents 报告 |

`ReadPixels` 的 `region` 使用帧缓冲物理像素坐标，原点在左上，右边界和下边界为开区间。`x`、`y` 必须非负，`width`、`height` 必须为正，且区域不能超出 `GetPixelSize()`。调用时窗口不能处于活动绘制，并且至少成功提交过一帧；不满足时抛 `UsageError`。返回值按行排列、每像素 4 字节，长度为 `width * height * 4`，颜色为直通 sRGB RGBA8。该函数会等待所属窗口队列空闲，适合截图和测试，不适合每帧采集。

`region` 使用窗口左上角为原点的逻辑坐标。四边舍入到最近像素，再裁到帧缓冲范围。分量及边界必须有限，宽高必须非负，非法值抛出 `UsageError`。区域外的像素也受保护，包括调用 `ClearScissor` 或 `ClearRect` 时。

首次呈现前、帧缓冲尺寸或显示倍率变化后，以及呈现请求失败后，`RedrawRegion` 需要一次成功的 `Redraw` 和 `Present` 才能开始。区域裁剪后为空时也返回 `false`。例如，当指标区域有内容变化时，可以先尝试局部重绘，再用整帧恢复画布：

```cpp
if (window.RedrawRegion(indicator_bounds, background))
{
    draw_indicator(window);
    window.Present();
}
else if (window.Redraw(background))
{
    draw_scene(window);
    window.Present();
}
```

`indicator_bounds` 应覆盖上一次和本次绘制影响的像素，包括阴影和抗锯齿边缘。局部区域内如果还有其他内容，应按原来的层次顺序一起重画。

#### 基础图形

以下接口均须在活动绘制期间调用。绘制按调用顺序合成，后画的内容覆盖或混合到先画的内容上。圆角接口接受单一半径或四角独立半径；矩形填充和描边在同次绘制中完成。

```cpp
void DrawRect(Rect rect, Color fill, Color border = {}, float thickness = 0);
void DrawRoundedRect(Rect rect, float radius, Color fill, Color border = {}, float thickness = 0);
void DrawRoundedRect(Rect rect, CornerRadii radii, Color fill, Color border = {}, float thickness = 0);
void DrawCircle(Point center, float radius, Color color);
void DrawCircleOutline(Point center, float radius, Color color, float thickness = 1);
void DrawTriangle(Point a, Point b, Point c, Color color);
void DrawLine(Point from, Point to, Color color, float thickness = 1);
void DrawRoundedOutline(Rect rect, float radius, Color color, float thickness = 1);
void DrawRoundedOutline(Rect rect, CornerRadii radii, Color color, float thickness = 1);
void DrawShadow(Rect rect, float radius, Color color, float spread);
void DrawShadow(Rect rect, CornerRadii radii, Color color, float spread);
```

| 图形 / 参数 | 行为 |
| --- | --- |
| DrawRect、DrawRoundedRect | rect 是外边界，border 描边向内；thickness 夹紧到 `[0, min(w, h)/2]`，零宽不描边。无边框色时仅设置 thickness 不会产生可见边框 |
| DrawRoundedOutline | 只描边，内部透明；外边界和线宽规则与圆角矩形相同 |
| 四角半径 | 顺序为左上、右上、右下、左下；每角独立夹紧到 `[0, min(w, h)/2]`，不按相邻半径总和等比缩放 |
| 矩形空尺寸 | 上述矩形的 w 或 h 小于等于零时不录制图形；负尺寸不会翻转 |
| DrawCircle | 保留亚像素圆心和半径；半径为零时不绘制，负半径抛 UsageError |
| DrawCircleOutline | 描边在圆半径内侧；负线宽抛 UsageError，零线宽不绘制；线宽大于等于半径时为实心圆 |
| DrawTriangle | 填充三角形，使用三角形覆盖各像素的面积抗锯齿；三点共线时不绘制 |
| DrawLine | thickness 是完整线宽，分布于中心线两侧，端点为圆头；零/负线宽不绘制，起终点重合时形成圆点。不做像素对齐 |
| DrawShadow | 绘制圆角矩形外侧的淡出阴影，spread 为向外扩展距离；主体宽高或 spread 小于等于零时不绘制。需要偏移时由调用方偏移 rect，通常先画阴影再画主体 |

变换栈为空时，矩形和阴影主体的边界会对齐到最近的物理像素。对齐后为空的主体不产生矩形或阴影。使用 PushTransform 后按变换后的几何绘制，圆和圆环始终保留亚像素圆心与半径。抗锯齿可能覆盖边界外邻近像素。上述“不绘制”的入口仍要求活动帧和有限参数，不能依靠零尺寸绕过状态检查。

#### 变换与裁剪

变换右乘组合，裁剪和清除仍以目标画布为坐标系。几何先按逻辑坐标变换再呈现；非均匀缩放会同时改变图形、描边和文字的外观，不会自动保持屏幕线宽或文字字号。

```cpp
void PushTransform(const Transform2D& transform);
void PopTransform();
void ResetTransform();
void SetScissor(Rect rect);
void PushScissor(Rect rect);
void PopScissor();
void ClearScissor();
void ClearRect(Rect rect);
Transform2D GetTransform() const;
```

| 操作 | 对当前状态的影响 |
| --- | --- |
| PushTransform(t) | 保存当前矩阵并设为 `当前矩阵 * t`；GetTransform 返回当前合成后的逻辑矩阵 |
| PopTransform / ResetTransform | 恢复最近保存的矩阵 / 恢复单位矩阵并清空整个变换栈 |
| SetScissor(rect) | 替换当前用户裁剪，并限制在本帧重绘范围内；不清空已有 PushScissor 栈，因此可扩大先前用户裁剪 |
| PushScissor(rect) | 保存当前裁剪，并设为与 rect 的交集 |
| PopScissor | 恢复最近保存的裁剪；栈空时抛 UsageError |
| ClearScissor | 恢复本帧重绘范围；不清空 PushScissor 栈，之后 PopScissor 仍恢复保存的层 |
| ClearRect(rect) | 将 rect 与本帧重绘范围的交集清成透明黑色；忽略当前用户裁剪和变换 |

裁剪和清除的 w/h 必须非负。空裁剪屏蔽后续图形，空清除保留原有像素。库把裁剪和清除的四边舍入到最近像素，再限制在帧缓冲内。

#### 文字与缓存

缓存、可用性检查和度量在帧前执行；DrawText 在帧内只读取已缓存字形。排版、缓存键、对齐和度量的完整规则见[文字与字符缓存](#文字与字符缓存)。

```cpp
void CacheText(std::string_view text, float font_size);
void DrawText(Rect rect, std::string_view text, Color color, float font_size,
                  TextAlign align = TextAlign::Left, float line_spacing = 1);
void RemoveTextCache(std::string_view text, float font_size);
bool IsFontCached(std::string_view text, float font_size);
float GetTextWidth(std::string_view text, float font_size);
float GetLineHeight(float font_size);
LineMetrics GetLineMetrics(float font_size);
TextInkBounds GetTextInkBounds(std::string_view text, float font_size);
```

#### 纹理操作

创建纹理在帧外执行；DrawTexture 在活动帧内只记录命令。像素格式、共享范围和采样规则见[纹理](#纹理)。

```cpp
GraphicsDevice GetGraphicsDevice() const;
Texture CreateTexture(PixelSize size, std::span<const std::uint8_t> rgba8, TextureOptions options = {});
Texture LoadTexture(std::string_view path, TextureOptions options = {});
TextureLoadTask LoadTextureAsync(std::string path, TextureOptions options = {});
void DrawTexture(Rect destination, const Texture& texture, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
void DrawTexture(Rect destination, const Texture& texture, Rect source, float rotation = 0, bool nearest = false, Color tint = {1, 1, 1, 1});
```

#### 事件循环与关闭

轮询和等待由调用方分别调用。需要按固定节奏更新时，可在主循环用 `Application::Now()` 计算时间差。

```cpp
void RequestClose();
bool PollEvent(WindowEvent& event);
std::optional<WindowEvent> PollEvent();
```

`RequestClose` 只向队列排入 `CloseRequested`，不改变窗口可见性。`PollEvent` 逐条取出原生通知和关闭请求；带参数的重载在队列为空时返回 false，无参数重载返回 `nullopt`。事件循环、窗口注册和窗口事件队列只能在创建运行环境的主线程使用，其他线程调用抛 `UsageError`。原生关闭按钮同样产生 `CloseRequested`。入队规则、快照发布时间和多窗口顺序见[输入、事件与多窗口](#输入事件与多窗口)。

下面的主循环把输入事件和尺寸变化交给同一个处理函数，并在收到 `CloseRequested` 时退出。

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window({.decorated = false});
    bool running = true;
    while (running && application.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) running = false;

            if (event.type == vk_window_lib::WindowEventType::Resized) window.SetTitlebarRegion({0, 0, event.size.width, 32});
        }
        if (!running) break;

        if (window.Redraw(vk_window_lib::color_white))
        {
            window.DrawRect({0, 0, window.GetSize().width, 32}, vk_window_lib::color_blue);
            window.Present();
        }
        application.WaitEvents(1.0 / 60.0);
    }
}
```

#### 窗口操作

以下操作使用主线程。调用约定和状态冲突通过 UsageError 报告，原生调用失败通过 WindowError 或 Error 报告。

```cpp
void Show(bool activate = true);
void Hide();
void Focus();
void RequestAttention();
void Minimize();
void Maximize();
void Restore();
void SetFloating(bool enabled);
void SetResizable(bool enabled);
void SetMousePassthrough(bool enabled);
void Move(int x, int y);
void Resize(int width, int height);
void SetSizeLimits(const WindowSizeLimits& limits);
void SetTitle(std::string_view title);
void SetTitlebarRegion(Rect region);
void SetBackdrop(const WindowBackdropOptions& options);
```

| 操作 | 前提与效果 |
| --- | --- |
| Show(activate) | 显示窗口；true 请求激活并恢复最小化窗口，false 不主动激活 |
| Hide | 隐藏窗口 |
| Focus | 仅可激活已显示窗口；隐藏时抛 UsageError，须先 Show |
| RequestAttention | 请求系统提示用户关注，不自动显示窗口 |
| Minimize / Restore | 最小化 / 恢复最小化或最大化状态 |
| Maximize | 要求窗口化、可缩放且非 modal；设置 resizable=false 不妨碍程序 Resize，但会禁止 Maximize |
| SetFloating | 设置置顶层级 |
| SetResizable | 全屏期间不允许；禁用前会恢复最大化窗口。影响用户边缘缩放能力，不禁用 Resize |
| SetMousePassthrough | 保持可见性，将指针输入交给下方窗口。不会自动隐藏或取消已有焦点 |
| Move | 移动内容区左上角到屏幕逻辑坐标；全屏期间禁止 |
| Resize | 调整内容区逻辑尺寸，须为正且满足当前限制；全屏期间禁止 |
| SetSizeLimits | 校验并应用限制，窗口化时夹紧当前尺寸；系统全屏期间仅更新限制 |
| SetTitle | 复制标题文本，禁止包含 NUL；title_visible=false 时仍可修改系统标题值 |
| SetTitlebarRegion | 设置自绘标题栏的命中区域；左键按下命中时自动拖动窗口，双击执行系统标题栏动作。宽或高非正时禁用 |
| SetBackdrop | 切换窗口背景效果并重建原生视图；非 None 材质要求窗口创建时启用透明帧缓冲。None 只移除效果，不改变透明能力 |

#### 窗口查询

IsPresentable 表示可见且未最小化，是否可以开始绘制以 Redraw 的返回值为准。IsFullscreen 查询系统窗口的全屏状态。

GetPosition / GetSize 是内容区在屏幕中的逻辑位置/尺寸，GetPixelSize 为窗口帧缓冲的物理像素尺寸。GetDisplayScale 是当前原生 backingScaleFactor；GetTitlebarRegion 返回内容区逻辑坐标中的自绘标题栏命中区域；GetBackdrop 返回当前背景效果配置；GetNativeHandle 的类型和寿命见[错误与资源寿命](#错误与资源寿命)。

```cpp
bool IsVisible() const;
bool IsPresentable() const;
bool IsHovered() const;
bool IsMinimized() const;
bool IsMaximized() const;
bool IsFullscreen() const;
bool IsFloating() const;
bool IsResizable() const;
bool IsMousePassthrough() const;
bool IsFocused() const;
float GetDisplayScale() const;
Rect GetTitlebarRegion() const;
WindowBackdropOptions GetBackdrop() const;
PixelSize GetPixelSize() const;
Point GetPosition() const;
Size GetSize() const;
WindowSizeLimits GetSizeLimits() const;
void* GetNativeHandle() const;
```

#### 窗口事件与输入快照

键鼠保持状态、边沿、文本和滚动读取最近发布的输入快照；鼠标位置为原生即时查询。GetMousePosition 允许位于窗口外，不会夹到内容区；GetMousePixelPosition 按各轴帧缓冲尺寸/内容区尺寸换算为物理像素，返回浮点值，不取整。

```cpp
bool IsKeyDown(Key key) const;
bool IsKeyPressed(Key key) const;
bool IsKeyReleased(Key key) const;
bool IsMouseButtonDown(MouseButton button) const;
bool IsMouseButtonPressed(MouseButton button) const;
bool IsMouseButtonReleased(MouseButton button) const;
std::u32string_view GetTextInput() const;
Point GetMousePosition() const;
Point GetMousePixelPosition() const;
Point GetScrollDelta() const;
```

### Application 接口

#### `Application`

Application 只管理共享原生运行环境，不拥有使用方创建的 Window，也不代为绘图。若要在创建窗口前查询主屏，先构造 Application。`Now`、`GetPrimaryWorkArea` 和 `GetPrimaryRefreshRate` 依赖已初始化的运行环境，应在至少一个 Application 或 Window 存活期间调用；运行环境关闭后不得继续使用旧时钟基准。

```cpp
class Application
{
public:
    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    void WaitEvents() const;
    void WaitEvents(double seconds) const;
    static void Wake() noexcept;
    bool PollEvents();
    bool IsQuitRequested() const;
    static double Now();
    static Rect GetPrimaryWorkArea();
    static std::optional<int> GetPrimaryRefreshRate();
};
```

| 方法 | 补充约定 |
| --- | --- |
| PollEvents、IsQuitRequested | 应用级退出与单窗口关闭是两类状态，见[输入、事件与多窗口](#输入事件与多窗口) |
| WaitEvents / WaitEvents(seconds) | 分别为无超时等待 / 最多等待指定秒数；等待期间的通知进入窗口事件队列，但需另行 PollEvents 发布输入快照 |
| Now | 当前 GLFW 运行环境的时钟秒数，用于计算时间差；不是 Unix 时间戳，不用于日期时间 |
| GetPrimaryWorkArea | 主屏可用工作区的屏幕逻辑矩形；无有效主屏或工作区时抛 Error |
| GetPrimaryRefreshRate | 主屏当前模式的整数刷新率；无法取得模式时返回 nullopt，原生查询失败仍可抛 WindowError。不是窗口所在屏幕的刷新率，也不是实时呈现速率 |
| Wake | 仅唤醒等待，不发布快照、不请求退出；须在共享环境仍存活时调用，可从工作线程调用，且不抛异常 |

### 窗口配置与事件

#### `WindowBackdropOptions`

背景效果使用 `NSVisualEffectView`。`material = Glass` 在 macOS 26 及以上使用 `NSGlassEffectView`，旧系统或旧 SDK 回退到 `UnderWindowBackground`。

```cpp
enum class BackdropMaterial
{
    None, Titlebar, Selection, Menu, Popover, Sidebar, HeaderView, Sheet,
    WindowBackground, HudWindow, FullScreenUI, ToolTip, ContentBackground,
    UnderWindowBackground, UnderPageBackground, Glass, Count
};
enum class BackdropBlending { BehindWindow, WithinWindow, Count };
enum class BackdropState { FollowsWindowActiveState, Active, Inactive, Count };
enum class GlassEffectStyle { Regular, Clear, Count };

struct WindowBackdropOptions
{
    BackdropMaterial material = BackdropMaterial::None;
    BackdropBlending blending = BackdropBlending::BehindWindow;
    BackdropState state = BackdropState::FollowsWindowActiveState;
    bool emphasized = false;
    float corner_radius = 0.0f;
    GlassEffectStyle glass_style = GlassEffectStyle::Regular;
    std::optional<Color> tint = std::nullopt;
    bool interactive = false;
};
```

| 字段 | 作用 |
| --- | --- |
| material | 系统材质语义；`Glass` 在 macOS 26+ 使用 Liquid Glass，旧系统回退为 `UnderWindowBackground`。`UnderWindowBackground` 是传统整窗毛玻璃，`None` 关闭效果 |
| blending | `BehindWindow` 与桌面/其他窗口合成，适合窗口背景；`WithinWindow` 与窗口内下层内容合成 |
| state | 跟随窗口激活状态，或强制激活/非激活样式 |
| emphasized | 非 Glass 材质的强调样式 |
| corner_radius | 非负圆角；零表示不遮罩。非 Glass 材质用作 alpha 遮罩，Glass 用作原生圆角 |
| glass_style / tint / interactive | 仅 Glass 使用；`interactive` 需要 macOS 27 及以上 |

```cpp
vk_window_lib::Window window({.width = 800,
                              .height = 450,
                              .backdrop = {.material = vk_window_lib::BackdropMaterial::Glass}});
```

`material` 非 `None` 时窗口自动使用透明帧缓冲，因此无需同时设置 `transparent`，标题栏也会自动隐藏。效果视图位于 Vulkan 内容下方；非 Glass 的整窗背景通常使用 `BehindWindow`，只有透明或半透明的绘制像素才会露出模糊。系统“降低透明度”辅助功能生效。`blending`、`state` 和 `emphasized` 仅用于非 Glass 材质（含 Glass 的旧系统回退）；Glass 使用 `glass_style`、`tint`、`interactive` 和 `corner_radius`。

`SetBackdrop` 可在运行时切换材质并重建原生效果视图；非 `None` 材质要求窗口创建时已启用透明帧缓冲（`transparent=true` 或非 `None` 的 `backdrop`）。切换回 `None` 只移除效果视图，窗口仍保持透明帧缓冲。Glass 在旧系统回退为 `UnderWindowBackground`，此时 `glass_style`、`tint` 和 `interactive` 不生效。

模糊半径由系统材质决定，AppKit 不提供任意半径参数；本库只使用公开 API。

#### `WindowOptions`

C++20 指定初始化器须遵守声明顺序。透明、窗口按钮和标题栏样式在创建时指定，标题、位置、大小、自绘标题栏区域和背景效果可在运行时通过 Window 方法更新。

```cpp
struct WindowOptions
{
    int width = 800;
    int height = 450;
    std::string title = "VK Window Lib";
    std::optional<Point> position = std::nullopt;
    WindowSizeLimits size_limits{};
    bool resizable = true;
    bool allow_fullscreen = true;
    bool mouse_passthrough = false;
    bool visible = true;
    bool focus_on_show = true;
    bool floating = false;
    bool maximized = false;
    bool decorated = true;
    bool title_visible = true;
    bool window_controls_visible = true;
    bool full_size_content = false;
    Rect titlebar_region{};
    bool shadow = true;
    bool transparent = false;
    WindowBackdropOptions backdrop{};
    bool vsync = true;
    FontOptions font{};
    GraphicsDevice device{};
    std::size_t event_queue_capacity = 4096;
};
```

以下组合在构造时有额外限制，违反时抛 UsageError：

| 配置 | 必须满足 |
| --- | --- |
| width、height、size_limits | 宽高为正且在限制内；min_width/min_height > 0，最大值为 0 或大于等于相应最小值 |
| position | 两轴为有限且可用 int 表示的数；创建原生窗口时向零截断为整数屏幕坐标 |
| title | 标题不含 NUL |
| titlebar_region | 分量均为有限数；宽或高非正时禁用 |
| backdrop | 枚举值有效；corner_radius 为有限非负数；tint 分量均为有限数 |
| full_size_content | decorated=true；title_visible 与系统标题值独立 |
| maximized=true | resizable=true |
| font.font_config | atlas_size >= 16、max_pages >= 1、max_size_caches >= 1；该配置即使 Lazy 也会在构造时检查 |
| device | 空句柄自动取得共享设备；非空时要求 `IsUsable()` 为 true，否则抛 Error |
| event_queue_capacity | 必须为正；达到上限时丢弃最旧事件，可通过 `GetDroppedEventCount()` 观察 |

`vsync` 默认为 `true`，使用 Vulkan FIFO 呈现模式。设为 `false` 时优先使用 IMMEDIATE 模式，可能出现画面撕裂；surface 不支持时回退 FIFO，因此仍可能等待垂直同步。`transparent=true` 且保持 `decorated=true` 时，系统标题栏背景和标题文字自动隐藏，内容区延伸到标题栏下方；`window_controls_visible` 控制 macOS 交通灯（关闭、最小化、缩放）按钮，默认为 `true`。`decorated=false` 时没有系统标题栏，`window_controls_visible` 无效。`backdrop.material` 非 `None` 时也会自动启用透明帧缓冲并隐藏标题栏。透明背景还应使用带 alpha 的绘图颜色，设置透明能力不会自动把不透明图元变透明。

`titlebar_region` 使用内容区逻辑坐标描述自绘标题栏。左键按下命中该区域时，库在原生回调内自动启动系统窗口拖动；双击则按系统“双击标题栏”偏好执行缩放、最小化或不操作，应用仍会在事件队列中收到对应的 MousePress。宽或高非正时禁用，窗口缩放后须调用 `SetTitlebarRegion` 更新；系统全屏时忽略。该区域只影响标题栏交互，不裁剪绘制内容，也不模拟标题栏右键菜单。

#### `WindowSizeLimits`

```cpp
struct WindowSizeLimits
{
    int min_width = 1;
    int min_height = 1;
    int max_width = 0;
    int max_height = 0;
};
```

#### `WindowEventType`

```cpp
enum class WindowEventType
{
    PointerMove,
    MousePress,
    MouseRelease,
    Scroll,
    KeyPress,
    TextInput,
    FocusLost,
    Refresh,
    Minimized,
    Restored,
    KeyRelease,
    FocusGained,
    PointerEnter,
    PointerLeave,
    CloseRequested,
    Moved,
    Resized,
    FramebufferResized,
    ContentScaleChanged,
    Maximized,
    Unmaximized
};
```

#### `WindowEvent`

```cpp
struct WindowEvent
{
    WindowEventType type = WindowEventType::Refresh;
    Point position{};
    MouseButton button = MouseButton::Left;
    Point scroll{};
    bool precise = false;
    Key key = Key::Escape;
    KeyModifiers modifiers{};
    bool repeat = false;
    char32_t codepoint = 0;
    Point window_position{};
    Size size{};
    PixelSize pixel_size{};
    Point content_scale{};
};
```

#### 事件载荷

只读取对应事件的有效字段。未列出的字段保留结构体默认值，不能据此判断真实状态；尤其是 TextInput、FocusLost 和刷新事件的 position 不代表鼠标位置。

| type | 有效载荷 | 触发含义 |
| --- | --- | --- |
| PointerMove | position | 原生指针移动位置 |
| MousePress / MouseRelease | position、button | 支持的左、右、中键按下/释放；没有鼠标修饰键载荷 |
| Scroll | position、scroll、precise | 精确输入为逻辑点增量，普通滚轮为步数 |
| KeyPress | position、key、modifiers、repeat | 首次按下或系统重复；position 为入队时取得的位置，不是按键命中目标 |
| TextInput | codepoint | 已提交的 Unicode 码点，不携带预编辑串或修饰键状态 |
| KeyRelease | position、key、modifiers | 支持的按键释放，包含 GLFW 在失焦时报告的释放 |
| FocusGained | 无 | 窗口获得输入焦点 |
| PointerEnter / PointerLeave | 无 | 指针进入或离开窗口内容区 |
| CloseRequested | 无 | 系统关闭按钮或 RequestClose 请求关闭；由应用决定隐藏或销毁 |
| Moved | window_position | 内容区在屏幕中的位置变化 |
| Resized | size | 内容区逻辑尺寸变化 |
| FramebufferResized | pixel_size | 帧缓冲物理尺寸变化 |
| ContentScaleChanged | content_scale | 水平或垂直显示倍率变化 |
| Maximized / Unmaximized | 无 | 进入或退出最大化状态 |
| FocusLost | 无 | 窗口失焦；下一次快照不再保留失焦前的按住状态 |
| Refresh | 无 | 原生请求重画或显示倍率变化；连续刷新会合并 |
| Minimized / Restored | 无 | 最小化状态进入/退出；Restored 不表示退出最大化或退出全屏 |

文字输入使用 TextInput 或 GetTextInput。按键释放同时更新下一轮的 IsKeyReleased 快照。关闭请求通过 PollEvent 取出；调用 RequestClose 只排入事件，不改变窗口状态。窗口尺寸、帧缓冲尺寸和倍率分别按原生通知入队，顺序由平台决定。

### 基础类型与变换

#### `Color`

```cpp
struct Color
{
    float r;
    float g;
    float b;
    float a;
};
```

#### `MakeColor`

```cpp
inline constexpr Color MakeColor(float r, float g, float b, float a);
inline constexpr Color MakeColorFromHex(std::uint32_t rgb, float alpha = 1.0f);
inline constexpr Color WithAlpha(Color color, float alpha);
```

`MakeColorFromHex` 将打包的 `0xRRGGBB` 转为直通 sRGB 通道。`WithAlpha` 替换线性不透明度并保留 RGB。

可选 [color_palette.hpp](../include/vk_window_lib/color_palette.hpp) 提供以下 `inline constexpr Color` 常量：

| 命名族 | 可用名称或档位 |
| --- | --- |
| 基础色 | color_black、color_white、color_transparent、color_red、color_green、color_blue、color_yellow、color_cyan、color_magenta |
| 阶调色 | `color_{blue,sky,green,amber,orange,red,pink,purple,brown,gray}_{50,100,200,300,400,500,600,700,800,900}`；花括号表示可选词，并非 C++ 标识符的一部分 |
| 语义别名 | color_primary = color_blue_500；color_success = color_green_500；color_warning = color_amber_500；color_danger = color_red_500；color_info = color_sky_500 |

基础色及阶调色的 alpha 均为 1，只有 color_transparent 为 `{0, 0, 0, 0}`。50 档最浅，900 档最深；色板不随系统外观自动变化。

#### `Point`

```cpp
struct Point
{
    Point() = default;
    constexpr Point(float x, float y);
    float x = 0.0f;
    float y = 0.0f;
    constexpr Point operator+(Point o) const;
};
```

#### `Rect`

Rect 是普通几何值类型，构造时不做合法性检查。其构造函数和几何运算为 `constexpr`。Contains 包含左上边界，排除右下边界；宽高为零时不包含任何点，负尺寸不会自动归一化。GetRight/GetBottom 分别为 `x+w` / `y+h`，FromSize(w, h) 等价于 `Rect{0, 0, w, h}`。

```cpp
struct Rect
{
    Rect() = default;
    constexpr Rect(float x, float y, float w, float h);
    constexpr bool Contains(float px, float py) const;
    constexpr float GetRight() const;
    constexpr float GetBottom() const;
    constexpr float GetCenterX() const;
    constexpr float GetCenterY() const;
    constexpr Point GetTopLeft() const;
    static constexpr Rect FromSize(float w, float h);
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};
```

#### `Size`

```cpp
struct Size
{
    float width = 0.0f;
    float height = 0.0f;
};
```

#### `PixelSize`

```cpp
struct PixelSize
{
    int width = 0;
    int height = 0;
};
```

#### `CornerRadii`

```cpp
struct CornerRadii
{
    float top_left = 0.0f;
    float top_right = 0.0f;
    float bottom_right = 0.0f;
    float bottom_left = 0.0f;
};
```

#### `Transform2D`

使用列向量约定：`x' = m00*x + m01*y + tx`，`y' = m10*x + m11*y + ty`。`A * B` 表示先 B 后 A；在向下为正的 Y 轴中，Rotation 的正角度为顺时针，单位为度。默认构造为单位矩阵。

IsIdentity 精确比较分量，不使用浮点容差。TryInvert 在不可逆、含非法数值或结果不可表示时返回 false，并保持输出对象不变；其他变换计算遇到不可表示的结果抛 UsageError。Scale 允许零或负缩放，不保证得到可逆矩阵。

```cpp
struct Transform2D
{
    float m00 = 1;
    float m01 = 0;
    float m10 = 0;
    float m11 = 1;
    float tx = 0;
    float ty = 0;
    bool IsIdentity() const noexcept;
    bool TryInvert(Transform2D& inverse) const noexcept;
    Point ToTransformed(Point point) const;
    static Transform2D Translation(float x, float y);
    static Transform2D Rotation(float degrees);
    static Transform2D Scale(float x, float y);
    Transform2D operator*(const Transform2D& other) const;
};
```

#### `Key`

```cpp
enum class Key
{
    Escape,
    Space,
    Enter,
    Left,
    Right,
    Up,
    Down,
    A,
    D,
    S,
    W,
    B,
    C,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    T,
    U,
    V,
    X,
    Y,
    Z,
    Zero,
    One,
    Two,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    Nine,
    Tab,
    Backspace,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    LeftAlt,
    RightAlt,
    LeftSuper,
    RightSuper,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Apostrophe,
    Comma,
    Minus,
    Period,
    Slash,
    Semicolon,
    Equal,
    LeftBracket,
    Backslash,
    RightBracket,
    Grave,
    Count
};
```

#### `MouseButton`

```cpp
enum class MouseButton
{
    Left,
    Right,
    Middle,
    Count
};
```

#### `KeyModifiers`

```cpp
struct KeyModifiers
{
    bool shift = false;
    bool control = false;
    bool alt = false;
    bool super = false;
};
```

### 字体类型

#### `FontOptions`

font_path 非空时按 UTF-8 路径加载该文件中的首个字体；加载失败抛出 Error。空路径依次尝试 PingFang、Hiragino Sans GB 和 STHeiti Light。CoreText 负责排版，CoreGraphics 将字形光栅化为单通道覆盖率。

```cpp
struct FontOptions
{
    std::string font_path;
    FontConfig font_config{};
    FontInitialization font_initialization = FontInitialization::Lazy;
};
```

#### `FontConfig`

atlas_size 单位为像素，最小为 16；max_pages 和 max_size_caches 最小为 1。max_pages 限制每个整数像素字号发布的图集页数，事务和在途后端资源可能临时占用更多实际内存；max_size_caches 限制已发布的字号数量。配置过小可能使一次完整文本无法缓存，从而抛 Error。

```cpp
struct FontConfig
{
    int atlas_size = 1024;
    int max_pages = 4;
    int max_size_caches = 8;
};
```

#### `FontInitialization`

Eager 在 Window 构造期间加载并验证字体，不预缓存任何文本；Lazy 推迟到第一次需要字体的操作。CacheText 的非空请求、度量查询和 DrawText 都可触发字体加载；DrawText 只使用已缓存字形，不会光栅化或自动缓存缺失字形，缺字仍抛 `FontUsageError`。IsFontCached 只查询已存在的共享字体缓存，不触发加载。同一设备上使用相同字体路径和 `FontConfig` 的窗口共享图集与文本缓存，`RemoveTextCache` 的影响范围也是整台设备。

```cpp
enum class FontInitialization
{
    Eager,
    Lazy
};
```

#### `TextAlign`

```cpp
enum class TextAlign
{
    Left,
    Center,
    Right,
};
```

#### `LineMetrics`

```cpp
struct LineMetrics
{
    float ascent = 0.0f;
    float descent = 0.0f;
    float line_gap = 0.0f;
};
```

#### `TextInkBounds`

```cpp
struct TextInkBounds
{
    float top = 0.0f;
    float bottom = 0.0f;
};
```

### 异常与统计

#### `Error`

```cpp
class Error : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};
```

#### `UsageError`

```cpp
class UsageError : public Error
{
public:
    using Error::Error;
};
```

#### `FontUsageError`

```cpp
class FontUsageError : public UsageError
{
public:
    using UsageError::UsageError;
};
```

#### `WindowError`

```cpp
class WindowError : public Error
{
public:
    WindowError(const std::string& message, int code);
    int GetCode() const noexcept;
};
```

#### `RenderStats`

RenderStats 是后端自创建以来的累计快照，无清零接口。比较两次快照的差值可估算一个时间段内的工作量。Vulkan 按合批后写入命令缓冲的绘制和整幅呈现转换计数，上传字节包含暂存缓冲对齐填充。后端开始执行前取消的帧不增加绘制计数，提交失败前已经完成的后端录制或执行仍计入。

```cpp
struct RenderStats
{
    uint64_t recorded_draws = 0;
    uint64_t texture_upload_bytes = 0;
    uint64_t upload_submissions = 0;
    double upload_wait_ms = 0;
    uint64_t presentation_copy_pixels = 0;
};
```

### 验证层与测试

#### 启用 validation layer

validation layer 通过 Vulkan loader 加载。运行时设置 `VK_WINDOW_LIB_VALIDATION=1`，库会要求以下两项可用，否则在创建设备前抛 `Error`：

- `VK_LAYER_KHRONOS_validation`
- `VK_EXT_debug_utils`

构建、layer manifest 和测试运行命令见 [构建与安装：启用 validation layer](BUILDING.md#启用-validation-layer)。validation 构建中的 GPU 和 soak 测试还会检查验证层 error 计数；若 layer 不可用或报告 error，测试会失败。

#### 内部诊断

`GetValidationErrorCount()` 和 `DebugMarkDeviceLost()` 是 `src/` 下的内部测试钩子，不属于公开兼容 API。公开应用应使用 `GraphicsDeviceStatus`、`IsUsable()` 和正常异常处理。

### 常见问题速查

| 现象 | 检查与处理 |
| --- | --- |
| Redraw 返回 false | 当前没有活动帧；跳过 Draw/Present，继续泵送事件。检查隐藏、最小化和目标暂不可取得的情况 |
| DrawText 抛未缓存异常 | 在帧前把完整文本和逻辑字号传给 CacheText；检查是否调用 RemoveTextCache，或被其他字号/图集请求淘汰 |
| 帧内查询文字宽度或 IsFontCached 抛异常 | 将查询移到 Redraw 之前；公开 Window 字体入口须同步倍率 |
| 透明矩形无法擦除已有像素 | alpha=0 的图元不会擦除目标；使用 ClearRect，其忽略用户裁剪 |
| 毛玻璃或背景模糊不显示 | 确认 backdrop.material 非 None，或窗口创建时 transparent=true；检查 Redraw 背景是否完全不透明。运行时不能为不透明窗口启用效果 |
| DrawTexture 抛 UsageError | 确认纹理有效且由同一共享设备创建；source 必须完全落在纹理内，旋转角必须有限 |
| 纹理或图片不显示 | 确认 LoadTexture 或 CreateTexture 未抛异常，并检查纹理是否与目标窗口属于同一共享设备 |
| 多窗口漏掉按键边沿或文字 | 每轮只用一次 Application::PollEvents，再处理全部窗口 |
| Present 或 Draw 抛异常后无法开始下一帧 | 先 CancelDrawing；检查 IsDrawingUsable，再修正调用或重建窗口与资源 |

### 接口边界

库内部负责逻辑点到像素的转换、纹理上传和命令录制，应用通过 Window 绘图。

### 命名迁移

以下旧接口已统一命名，调用方需要同步替换；参数、返回值和行为保持原有契约。

`Window::PollEvents` 已移除：单窗口循环改用 `Application::PollEvents`，再对每个窗口调用 `PollEvent` 取出 `CloseRequested`。同步事件回调和刷新回调已由每窗口事件队列取代。`FontUsageError` 现在只表示字体或字形缓存错误；其他调用约定错误改用 `UsageError`。

| 旧名称 | 当前名称 |
| --- | --- |
| `Application::QuitRequested` | `Application::IsQuitRequested` |
| `Application::PrimaryWorkArea` | `Application::GetPrimaryWorkArea` |
| `Application::PrimaryRefreshRate` | `Application::GetPrimaryRefreshRate` |
| `Window::ConsumeCloseRequest` | `Window::PollEvent` + `WindowEventType::CloseRequested` |
| `Window::BindEventCallback` | `Window::PollEvent` |
| `Window::BindRefreshCallback` | `WindowEventType::Refresh` |
| `Window::BeginNativeDrag` | `WindowOptions::titlebar_region` 或 `Window::SetTitlebarRegion` |
| `Window::DrawRoundedRectEx` | `Window::DrawRoundedRect(Rect, CornerRadii, ...)` |
| `Window::DrawRoundedOutlineEx` | `Window::DrawRoundedOutline(Rect, CornerRadii, ...)` |
| `Window::DrawShadowEx` | `Window::DrawShadow(Rect, CornerRadii, ...)` |
