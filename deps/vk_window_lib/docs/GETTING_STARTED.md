# Getting Started

English | [中文](#中文)

This document is for readers using VK Window Lib for the first time. It assumes you can write C++ and run commands in a terminal, but are not familiar with CMake or Vulkan. If you work through this document in order, you will end up with a runnable macOS 2D window program that you can keep extending.

After reading it you will be able to:

- Inspect the macOS build environment;
- Run the bundled Sum Studio example;
- Create your own project either with in-tree sources or with an installed package;
- Draw primitives, text, and images, and handle keyboard and mouse input;
- Quickly locate the cause when you hit a common error.

The complete interface, resource, and error rules still follow the [API documentation](API.md). For build options, tests, and the validation layer, see [Building and Installing](BUILDING.md).

## Concepts at a Glance

| Concept | One-line description |
| --- | --- |
| Logical point | The unit for drawing coordinates and sizes. The library converts it to physical pixels by the display scale, so callers do not multiply by 2 or 3 themselves. |
| Frame | A drawing span that starts with `Redraw` or `RedrawRegion` and ends with `Present` or `CancelDrawing`. |
| Canvas | The 2D buffer inside the window. `Redraw` redraws the entire canvas, while `RedrawRegion` updates only the specified region. |
| Event queue | A per-window queue of native notifications, drained one by one by the main loop. |
| Text cache | `DrawText` only uses glyphs prepared in advance by `CacheText`; it never loads missing glyphs automatically inside a frame. |
| Shared graphics device | The Vulkan device shared by multiple windows. Textures and font caches on the same device can be used across windows. |

> The library only handles windows, input, and 2D drawing. It does not provide buttons, text boxes, layout, or theming. The calculator interface in the example is drawn pixel by pixel as well.

## Getting the Source

Clone the repository and enter its root:

```sh
git clone https://github.com/OwlWaker/vk_window_lib.git
cd vk_window_lib
```

All commands in this document run from the repository root.

## Preparing the Environment

### Verify System and Command-Line Tools

The library currently supports macOS only. Run the following commands in a terminal.

First, confirm that a C++ compiler is available:

```sh
xcode-select -p
```

If this command reports an error, install the Xcode Command Line Tools:

```sh
xcode-select --install
```

Confirm that Homebrew is available:

```sh
brew --version
```

If Homebrew is not installed yet, install it as described at [brew.sh](https://brew.sh).

### Install Dependencies

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

What each dependency is for:

| Dependency | Purpose |
| --- | --- |
| CMake 3.25+ | Configure and build the project. |
| MoltenVK | Provides the Vulkan implementation on macOS; required at runtime. |
| Vulkan-Headers | Vulkan headers required at compile time. |
| Shaderc (`glslc`) | Compiles shaders to SPIR-V at build time. |

The project bundles the GLFW Cocoa sources needed for building, so you do not need to install GLFW separately.

### Verify Dependencies

```sh
cmake --version
glslc --version
brew --prefix
ls "$(brew --prefix)/lib/libMoltenVK.dylib"
ls "$(brew --prefix)/include/vulkan/vulkan_core.h"
```

`cmake --version` should show 3.25 or later. On Apple Silicon, `brew --prefix` is usually `/opt/homebrew`; on Intel Macs it is usually `/usr/local`. If either of the last two `ls` commands reports an error, go back to the previous step and confirm that the dependencies are fully installed.

### Environment Troubleshooting

| Symptom | Resolution |
| --- | --- |
| `xcode-select: error` | Run `xcode-select --install`, then reopen the terminal. |
| `glslc: command not found` | Run `brew install shaderc` and confirm that `$(brew --prefix)/bin` is on `PATH`. |
| CMake cannot find `vulkan/vulkan_core.h` | Run `brew install vulkan-headers`. |
| CMake cannot find MoltenVK | Run `brew install molten-vk`; for a non-standard install path, set `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib`. |
| CMake reports that the current system is unsupported | The library currently supports macOS only; it cannot be built on Linux or Windows. |

## Run the Bundled Example

First run the bundled desktop example to confirm that the environment, compilation, and Vulkan runtime all work. Run the following commands from the repository root:

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

About these commands:

- `cmake --preset macos` uses the Release configuration from [CMakePresets.json](../CMakePresets.json); the build directory is `out/macos`.
- `-DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON` enables the desktop example; by default only the library is built.
- `cmake --build --preset macos` builds the library and the example.
- The last line runs the resulting example.

A **Sum Studio** calculator appears in the window. You can click the buttons, or type digits and `+`, `-`, `*`, `/` directly; `Enter` evaluates, `Backspace` deletes the last digit, `Esc` or **Clear** resets to zero, and `Tab` / `Shift+Tab` cycles focus. Close the window with the red close button in the top-left corner.

The first build compiles GLFW, the library, and the shaders, so it takes longer than later incremental builds. The example binary is at `out/macos/vk_window_lib`; the library file is `out/macos/libvk_window_lib.a`.

If this step fails, first check the [Common Errors Quick Reference](#common-errors-quick-reference), or check dependencies and build options in [Building and Installing](BUILDING.md).

## Creating Your Own Project

The following creates a small program: an 800×450 window with a white background, a blue rectangle, and a red circle. Both integration approaches use the same `main.cpp`; only `CMakeLists.txt` and the build commands differ.

First, prepare the program file `main.cpp`:

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window({.width = 800, .height = 450, .title = "My First Window"});

    bool running = true;
    while (running && application.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) running = false;
        }
        if (window.IsKeyPressed(vk_window_lib::Key::Escape)) running = false;
        if (!running) break;

        // When the window is hidden, minimized, or temporarily cannot obtain a draw target, Redraw returns false.
        if (!window.Redraw(vk_window_lib::color_white))
        {
            application.WaitEvents(1.0 / 60.0);
            continue;
        }

        window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
        window.DrawCircle({520, 220}, 80, vk_window_lib::color_red);
        window.Present();
    }
}
```

### Option 1: add_subdirectory

Suited to a single application that wants to keep the library sources together with the project, with no separate installation.

Directory structure:

```text
my_app/
├── CMakeLists.txt
├── main.cpp
└── third_party/
    └── vk_window_lib/      # this repository's sources
```

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

add_subdirectory(third_party/vk_window_lib)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

Place this repository at `third_party/vk_window_lib`, then run the following from the `my_app` directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/my_app
```

If the library sources live outside the project directory, pass a second argument to `add_subdirectory` to specify the build directory, for example:

```cmake
add_subdirectory(../vk_window_lib vk_window_lib-build)
```

### Option 2: find_package after Installation

Suited to multiple projects reusing the same prebuilt library. First build and install from the repository root:

```sh
cmake --preset macos
cmake --build --preset macos
cmake --install out/macos --prefix /Users/you/vk_window_lib-install
```

Replace `/Users/you/vk_window_lib-install` with the directory where you want to put the installed files. After installation you get:

```text
vk_window_lib-install/
├── include/vk_window_lib/          # public headers
└── lib/
    ├── libvk_window_lib.a
    ├── libvk_window_lib_glfw.a
    └── cmake/vk_window_lib/        # CMake package configuration
```

In the consumer project's `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

Configure, build, and run from the `my_app` directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/Users/you/vk_window_lib-install"
cmake --build build
./build/my_app
```

`CMAKE_PREFIX_PATH` must point to the install directory, not the repository source directory. If you install into `/usr/local` or the default Homebrew prefix, you usually do not need to specify it manually.

### Expected Result

Both approaches open an 800×450 window: white background, a blue rectangle in the upper-left area, and a red circle on the right. Press `Esc` or click the red close button to exit.

If you use the Xcode generator (`-G Xcode`), add `--config Release` to the build command, and the executable is located at `build/Release/my_app`. The remaining examples in this document assume Makefiles by default.

## Understanding the First Window Program

### Main Loop

| Code | Purpose |
| --- | --- |
| `Application application;` | Manages the shared native runtime environment and event pump. Application-level polling goes through it. |
| `Window window({...});` | Creates the native window and drawing resources. The three fields are width, height, and title. |
| `application.PollEvents()` | Pumps system events and publishes this round's input snapshots; returns `false` when the application receives an exit request. |
| `window.PollEvent(event)` | Retrieves the current window's events one at a time. Ordinary input and window notifications do not call application code directly; they enter a queue consumed by the main loop. |
| `CloseRequested` | The user clicked the window close button. The main loop decides when to exit. |
| `IsKeyPressed(Key::Escape)` | Reads the press edge published by this round's `PollEvents`. |
| `window.Redraw(color_white)` | Starts a frame and clears the entire canvas. When it returns `false`, no drawing has started. |
| `DrawRect`, `DrawCircle` | Record drawing commands inside the active frame. |
| `window.Present()` | Submits and presents this frame. After every successful drawing start you must call `Present` or `CancelDrawing`. |
| `application.WaitEvents(1.0 / 60.0)` | Waits at most 1/60 second to avoid spinning while the window temporarily cannot be drawn. |

The drawing loop can be summarized as:

```text
PollEvents ──► Handle events ──► Redraw ──► Draw* ──► Present ──► Next round
     ▲                                                                     │
     └────────────────────── System events / VSync ◄───────────────────────┘
```

`Redraw` returning `false` means the window is hidden, minimized, or temporarily cannot obtain a presentable target. In that case do not call `Draw*` or `Present`; keep pumping events and try again on the next round.

`WaitEvents` only waits for native events to enter the queue; it does not publish input snapshots. New key and mouse states are published the next time the loop calls `PollEvents`.

`WindowOptions::vsync` defaults to `true`. During normal drawing, `Present` is throttled to the display refresh rate, so the main loop waits only when `Redraw` returns `false`. If you disable vertical sync, control the frame rate yourself with `WaitEvents` or a timer.

### Add Exception Handling

The library throws derived classes of `std::exception` on invalid arguments, resource creation failures, or device errors. During development, it is recommended to catch and print errors around `main`:

```cpp
#include <cstdio>
#include <exception>

int main()
{
    try
    {
        // Put the window and main loop above here.
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ERROR] %s\n", error.what());
        return 1;
    }
}
```

Common exception types:

| Type | Meaning |
| --- | --- |
| `vk_window_lib::UsageError` | Call order or arguments violate the contract, for example calling `Draw*` without starting a drawing. |
| `vk_window_lib::FontUsageError` | The font size is invalid, or the text is missing cached glyphs. |
| `vk_window_lib::WindowError` | A native window call failed, with a GLFW error code. |
| `vk_window_lib::Error` | Other library errors, including image decoding and resource creation failures. |

`UsageError` and `FontUsageError` both derive from `Error`, and `Error` derives from `std::runtime_error`. Catching `std::exception` covers all cases.

## Drawing Primitives

The drawing origin is the top-left corner of the window content area, with `x` to the right and `y` downward. All coordinates, sizes, and line widths use logical points:

```cpp
window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
```

This line draws a rectangle 240 wide and 120 high at `(40, 40)`. On Retina displays the library converts automatically by the display scale; callers must not multiply by 2 themselves.

Common primitives:

```cpp
window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
window.DrawRoundedRect({320, 40, 240, 120}, 24, vk_window_lib::color_green);
window.DrawCircleOutline({180, 300}, 70, vk_window_lib::color_red, 6);
window.DrawTriangle({300, 360}, {370, 240}, {440, 360}, vk_window_lib::color_purple_500);
window.DrawLine({520, 280}, {700, 380}, vk_window_lib::color_black, 3);

// The shadow is drawn before the body; here only the shadow is drawn, and the body can then be painted over it with DrawRoundedRect.
window.DrawShadow({540, 40, 180, 120}, 16, vk_window_lib::color_gray_400, 18);
```

Colors use `Color{r, g, b, a}`, with components usually in the range `0` to `1`; RGB values are sRGB-encoded and alpha is linear opacity. `color_palette.hpp` provides common and semantic colors; without that header you can also write `vk_window_lib::Color{0.2f, 0.4f, 1.0f, 1.0f}` directly.

The default background of `Redraw` is transparent black. For ordinary opaque windows, pass an opaque background explicitly, for example `color_white`; otherwise the transparent canvas may look black after compositing with the window. A primitive's alpha only affects its blending with existing canvas content; it cannot erase existing pixels. Use `ClearRect` when you need to erase.

Drawing is composited in call order; later content covers or blends over earlier content. For interface details and empty-size rules, see [API documentation: Basic Shapes](API.md#basic-shapes).

## Displaying Text

Text takes two steps: prepare glyphs outside a frame, then draw inside a frame.

```cpp
#include <string_view>

constexpr float kFontSize = 28;
constexpr std::string_view kTitle = "Hello, VK Window Lib";

// Outside the frame: prepare the whole text. Call again after the text or font size changes.
window.CacheText(kTitle, kFontSize);

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawText({40, 220, 720, 60}, kTitle, vk_window_lib::color_black, kFontSize, vk_window_lib::TextAlign::Center);
    window.Present();
}
```

Key rules:

- `CacheText` must be called while no drawing is active, that is, before `Redraw`.
- `DrawText` does not rasterize or cache missing glyphs automatically. If any required glyph is missing from the whole text, it throws `FontUsageError` before drawing any part of it.
- The font size passed to `DrawText` must be the same logical font size used by `CacheText`; re-cache after the text, font size, or display scale changes. The simplest approach is to cache the current round's text before every `Redraw`; already cached text is not rasterized again.
- It is recommended to cache the complete text you are going to draw. Caching only an alphabet may not cover shaping results such as ligatures.
- In the `DrawText` rectangle, `x` and `w` define the horizontal alignment range of each line, `y` is the top of the first line's layout, and `h` does not participate in vertical centering or clipping.
- Only `\n` starts a new line; the library does not wrap automatically or add ellipses.

When text changes frequently, cache the complete text for the current round before every `Redraw`:

```cpp
window.CacheText(text, kFontSize);

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawText({40, 40, 720, 80}, text, vk_window_lib::color_black, kFontSize);
    window.Present();
}
```

Use `GetTextWidth`, `GetLineHeight`, or `GetLineMetrics` when you need to measure text; these calls also belong outside a frame. For the complete rules, see [API documentation: Text and Glyph Cache](API.md#text-and-glyph-cache).

## Displaying Images

Images are loaded as a `Texture` outside a frame and drawn inside a frame.

Assume the project directory looks like this, with the image at `assets/example.png`:

```text
my_app/
├── CMakeLists.txt
├── main.cpp
└── assets/
    └── example.png
```

Load and draw:

```cpp
const vk_window_lib::Texture image = window.LoadTexture("assets/example.png");

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawTexture({40, 240, 320, 180}, image);
    window.Present();
}
```

- `LoadTexture` uses ImageIO to decode PNG, JPEG, HEIC, and other formats supported by the system, and applies EXIF orientation automatically; it throws `Error` on failure.
- Relative paths are resolved against the process working directory, not the directory containing `main.cpp`. The command above runs `./build/my_app` from the `my_app` directory, so `assets/example.png` is found correctly. If you launch from an IDE, set the working directory to the project root.
- The `destination` of `DrawTexture` is a rectangle in logical points; the image is scaled to that rectangle. Drawing is skipped when the width or height is not positive.
- Create and load textures outside a frame; call `DrawTexture` inside the active frame.
- Textures can be used across windows on the same shared device. Drawing with a window on another device throws `UsageError`.

You can also create a texture from RGBA8 pixels in memory:

```cpp
const vk_window_lib::Texture checker = window.CreateTexture({2, 2}, pixels);
```

`pixels` must be contiguous data of length `width * height * 4`, with the origin at the top-left and RGB values sRGB-encoded. When you need to downscale, you can pass `vk_window_lib::TextureOptions{.generate_mipmaps = true}` at load time. For more parameters, see [API documentation: Textures](API.md#textures).

## Handling Input

Call `Application::PollEvents` once per round, then drain each window's event queue. The loop below adds mouse click recording:

```cpp
#include <optional>

std::optional<vk_window_lib::Point> last_click;

while (running && application.PollEvents())
{
    vk_window_lib::WindowEvent event;
    while (window.PollEvent(event))
    {
        switch (event.type)
        {
        case vk_window_lib::WindowEventType::CloseRequested: running = false; break;

        case vk_window_lib::WindowEventType::KeyPress:

            if (event.key == vk_window_lib::Key::Escape)
            {
                running = false;
            }
            break;

        case vk_window_lib::WindowEventType::MousePress:

            if (event.button == vk_window_lib::MouseButton::Left)
            {
                last_click = event.position;
            }
            break;

        default: break;
        }
    }
    if (!running) break;

    if (!window.Redraw(vk_window_lib::color_white))
    {
        application.WaitEvents(1.0 / 60.0);
        continue;
    }

    if (last_click) window.DrawCircle(*last_click, 18, vk_window_lib::color_orange_500);

    window.Present();
}
```

Input conventions:

- When handling a click, use the `event.position` of that `MousePress`. `GetMousePosition()` is an immediate query after polling and may already reflect later movement.
- `IsKeyDown`, `IsKeyPressed`, and `IsKeyReleased` read the snapshot published by the most recent `PollEvents`. Poll once per round, then process all windows.
- Characters committed by the input method are read through the `TextInput` event and `GetTextInput()`; pre-edit text does not trigger `TextInput`.
- Drain the event queue every round to avoid event buildup. The queue capacity defaults to 4096; when it overflows, the oldest events are dropped, which you can check with `GetDroppedEventCount()`.
- Ordinary input and window notifications do not run your handler code directly; they enter the event queue and are consumed by the main loop. AppKit live resize is the exception; register a callback with `SetLiveResizeCallback`.

For the complete rules on multiple windows, event coalescing, and live resize, see [API documentation: Input, Events, and Multiple Windows](API.md#input-events-and-multiple-windows).

## Redrawing on Demand

The earlier program calls `Redraw` every round, which suits learning and simple animated scenes. Desktop applications usually redraw only when content changes, to reduce CPU and GPU usage.

| API | Use case |
| --- | --- |
| `Redraw(background)` | Full-frame redraws such as first display, window size or display scale changes, and page switches. |
| `RedrawRegion(region, background)` | Updates only a rectangular region; pixels outside it keep the last successfully presented content. |
| `NeedsPresentationRetry()` | After a presentation request fails, decides whether to redraw on the next round. |

A simplified event-driven loop:

```cpp
bool dirty = true;

while (running && application.PollEvents())
{
    // Set dirty to true while handling events.

    if (!dirty)
    {
        application.WaitEvents();
        continue;
    }

    if (!window.Redraw(vk_window_lib::color_white))
    {
        application.WaitEvents(1.0 / 60.0);
        continue;
    }

    window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
    window.Present();
    dirty = window.NeedsPresentationRetry();
}
```

`RedrawRegion` requires one frame to have been presented successfully first; after the first display, framebuffer size changes, and display scale changes, restore the whole canvas with a single `Redraw`. The partial region must cover every pixel affected by the current and previous drawing, including shadows and antialiased edges. For a complete example, see [examples/main.cpp](../examples/main.cpp); for the rules, see [API documentation: Redraw and Present](API.md#redraw-and-present).

## Common Errors Quick Reference

| Symptom | Common cause | Resolution |
| --- | --- | --- |
| `cmake --preset macos` reports an unknown preset | CMake is too old, or the current directory is not the repository root | Upgrade to CMake 3.25+ and run from the repository root. |
| Configuration reports that Vulkan headers are missing | `vulkan-headers` is not installed | `brew install vulkan-headers`. The Intel Homebrew prefix is `/usr/local`. |
| Configuration reports that `glslc` is missing | `shaderc` is not installed, or Homebrew's `bin` is not on `PATH` | `brew install shaderc`, and check that `$(brew --prefix)/bin` is on `PATH`. |
| Configuration reports that MoltenVK is missing | `molten-vk` is not installed, or the install path is not in the default prefix | `brew install molten-vk`, and set `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib` if needed. |
| `find_package(vk_window_lib CONFIG REQUIRED)` fails | The library is not installed, or the install directory is not passed to `CMAKE_PREFIX_PATH` | Run `cmake --install` first, then reconfigure with `-DCMAKE_PREFIX_PATH=...`. |
| Linking reports missing `vk_window_lib` symbols | The `.a` file is linked directly instead of using the imported target | Link `vk_window_lib::vk_window_lib` instead. |
| The window is black after opening | `Redraw` used the default transparent black background | Pass an opaque background, for example `window.Redraw(vk_window_lib::color_white)`. |
| `Draw*` is called but the picture does not change | Drawing is not between `Redraw` and `Present`, or `Redraw` returned `false` | Check the call order and the `Redraw` return value; call `Present` every frame. |
| `DrawText` throws `FontUsageError` | The complete text was not cached before the frame, or the font size differs | Call `CacheText` with the same logical font size before `Redraw`. |
| `CacheText` or `LoadTexture` throws `UsageError` | The current window still has an unfinished drawing | Call `Present` or `CancelDrawing` first, and prepare resources outside the frame. |
| The image does not appear | Wrong working directory, wrong path, or `LoadTexture` already threw | Run the program from the directory containing `assets`, and check exceptions and the texture's owning device. |
| `Redraw` keeps returning `false` | The window is hidden, minimized, or temporarily cannot obtain a presentation target | Keep calling `PollEvents` and `WaitEvents`, and try again on the next round. |
| CPU usage is high | Nothing waits and the main loop spins | Use `WaitEvents` or switch to redraw on demand. |
| The program cannot exit | `CloseRequested` is not handled, or the main loop ignores the `PollEvents` return value | Handle close events in the inner loop and check `PollEvents()` in the outer loop. |

For more interface-level issues, see [API documentation: Common Issues Quick Reference](API.md#common-issues-quick-reference).

## Next Steps

- To see a complete application directly: read [examples/main.cpp](../examples/main.cpp) and [examples/view.hpp](../examples/view.hpp).
- To look up the exact behavior of a function: read the [API documentation](API.md).
- To run tests, enable the validation layer, format, or install: read [Building and Installing](BUILDING.md).
- To learn about versions, compatibility, and threading contracts: read [Versioning and Compatibility Policy](COMPATIBILITY.md).
- To see the capabilities of the current version: read the [CHANGELOG](../CHANGELOG.md).

---

## 中文

[English](#getting-started) | 中文

本文面向第一次使用 VK Window Lib 的读者。假设你会写 C++、能在终端执行命令，但不熟悉 CMake 或 Vulkan。按顺序完成本文后，你会得到一个可运行、可继续扩展的 macOS 2D 窗口程序。

读完后你将能够：

- 检查 macOS 构建环境；
- 运行仓库自带的 Sum Studio 示例；
- 用源码内嵌或安装包两种方式创建自己的工程；
- 绘制图元、文字和图片，并处理键盘与鼠标输入；
- 在遇到常见错误时快速定位原因。

完整的接口、资源和错误规则仍以 [API 文档](API.md) 为准。构建选项、测试和 validation 见 [构建与安装](BUILDING.md)。

### 先认识这些概念

| 概念 | 一句话说明 |
| --- | --- |
| 逻辑点 | 绘图坐标和尺寸的单位。库会按显示倍率换算成物理像素，调用方不需要自己乘 2 或 3。 |
| 帧 | 从 `Redraw` 或 `RedrawRegion` 开始，到 `Present` 或 `CancelDrawing` 结束的一段绘制。 |
| 画布 | 窗口内部的 2D 缓冲区。`Redraw` 重画整幅画布，`RedrawRegion` 只更新指定区域。 |
| 事件队列 | 每个窗口各自保存原生通知的队列，由主循环逐条取出。 |
| 文字缓存 | `DrawText` 只使用 `CacheText` 预先准备好的字形，不会在帧内自动加载缺字。 |
| 共享图形设备 | 多个窗口共用的 Vulkan 设备，同一设备上的纹理和字体缓存可以跨窗口使用。 |

> 本库只负责窗口、输入和 2D 绘制，不提供按钮、文本框、布局或主题。示例中的计算器界面也是逐像素自绘的。

### 获取源码

克隆仓库并进入仓库根目录：

```sh
git clone https://github.com/OwlWaker/vk_window_lib.git
cd vk_window_lib
```

本文其余命令均在仓库根目录执行。

### 准备环境

#### 确认系统与命令行工具

本库目前只支持 macOS。下面的命令在终端中执行。

先确认 C++ 编译器可用：

```sh
xcode-select -p
```

如果这条命令报错，安装 Xcode Command Line Tools：

```sh
xcode-select --install
```

确认 Homebrew 可用：

```sh
brew --version
```

如果尚未安装 Homebrew，按 [brew.sh](https://brew.sh) 的说明安装。

#### 安装依赖

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

各依赖的作用：

| 依赖 | 用途 |
| --- | --- |
| CMake 3.25+ | 配置和构建工程。 |
| MoltenVK | 在 macOS 上提供 Vulkan 实现，运行时需要。 |
| Vulkan-Headers | 编译时需要的 Vulkan 头文件。 |
| Shaderc（`glslc`） | 构建时把着色器编译成 SPIR-V。 |

项目自带构建所需的 GLFW Cocoa 源码，不需要另外安装 GLFW。

#### 验证依赖

```sh
cmake --version
glslc --version
brew --prefix
ls "$(brew --prefix)/lib/libMoltenVK.dylib"
ls "$(brew --prefix)/include/vulkan/vulkan_core.h"
```

`cmake --version` 应显示 3.25 或更高版本。Apple Silicon 上 `brew --prefix` 通常是 `/opt/homebrew`，Intel Mac 上通常是 `/usr/local`。如果后两条 `ls` 报错，回到上一步确认依赖已经安装完成。

#### 环境问题速查

| 现象 | 处理 |
| --- | --- |
| `xcode-select: error` | 执行 `xcode-select --install`，完成后重新打开终端。 |
| `glslc: command not found` | 执行 `brew install shaderc`，并确认 `$(brew --prefix)/bin` 在 `PATH` 中。 |
| CMake 报找不到 `vulkan/vulkan_core.h` | 执行 `brew install vulkan-headers`。 |
| CMake 报找不到 MoltenVK | 执行 `brew install molten-vk`；非标准安装路径可设置 `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib`。 |
| CMake 提示不支持当前系统 | 本库目前只支持 macOS，不能在 Linux 或 Windows 上构建。 |

### 跑通自带示例

先运行仓库自带的桌面示例，确认环境、编译和 Vulkan 运行时都正常。以下命令都在仓库根目录执行：

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

命令说明：

- `cmake --preset macos` 使用 [CMakePresets.json](../CMakePresets.json) 中的 Release 配置，构建目录为 `out/macos`。
- `-DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON` 打开桌面示例；默认只构建库。
- `cmake --build --preset macos` 编译库和示例。
- 最后一行运行生成的示例。

窗口中会出现 **Sum Studio** 计算器。可以点击按键，也可以直接键入数字和 `+`、`-`、`*`、`/`；`Enter` 求值，`Backspace` 删除末位，`Esc` 或 **Clear** 清零，`Tab` / `Shift+Tab` 切换焦点。关闭窗口使用左上角的红色关闭按钮。

第一次构建需要编译 GLFW、库和着色器，耗时比后续增量构建长。示例输出位置是 `out/macos/vk_window_lib`；库文件是 `out/macos/libvk_window_lib.a`。

如果这一步失败，先看[常见错误速查](#常见错误速查)，或按 [构建与安装](BUILDING.md) 检查依赖和构建选项。

### 创建自己的工程

下面创建一个小程序：800×450 的窗口，白色背景，一个蓝色矩形和一个红色圆形。两种接入方式使用同一份 `main.cpp`，只是 `CMakeLists.txt` 和构建命令不同。

先准备程序文件 `main.cpp`：

```cpp
#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

int main()
{
    vk_window_lib::Application application;
    vk_window_lib::Window window({.width = 800, .height = 450, .title = "My First Window"});

    bool running = true;
    while (running && application.PollEvents())
    {
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            if (event.type == vk_window_lib::WindowEventType::CloseRequested) running = false;
        }
        if (window.IsKeyPressed(vk_window_lib::Key::Escape)) running = false;
        if (!running) break;

        // When the window is hidden, minimized, or temporarily cannot obtain a draw target, Redraw returns false.
        if (!window.Redraw(vk_window_lib::color_white))
        {
            application.WaitEvents(1.0 / 60.0);
            continue;
        }

        window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
        window.DrawCircle({520, 220}, 80, vk_window_lib::color_red);
        window.Present();
    }
}
```

#### 方式一：add_subdirectory

适合只有一个应用、希望把库源码和工程放在一起的情况，不需要单独安装库。

目录结构：

```text
my_app/
├── CMakeLists.txt
├── main.cpp
└── third_party/
    └── vk_window_lib/      # this repository's sources
```

`CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

add_subdirectory(third_party/vk_window_lib)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

把本仓库放到 `third_party/vk_window_lib`，然后在 `my_app` 目录执行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/my_app
```

如果库源码在工程目录之外，需要给 `add_subdirectory` 第二个参数指定构建目录，例如：

```cmake
add_subdirectory(../vk_window_lib vk_window_lib-build)
```

#### 方式二：安装后 find_package

适合多个工程复用同一份已构建库的情况。先在仓库根目录构建并安装：

```sh
cmake --preset macos
cmake --build --preset macos
cmake --install out/macos --prefix /Users/you/vk_window_lib-install
```

把 `/Users/you/vk_window_lib-install` 换成你想放置安装文件的目录。安装后会得到：

```text
vk_window_lib-install/
├── include/vk_window_lib/          # public headers
└── lib/
    ├── libvk_window_lib.a
    ├── libvk_window_lib_glfw.a
    └── cmake/vk_window_lib/        # CMake package configuration
```

在调用方工程中使用 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

在 `my_app` 目录配置、构建并运行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/Users/you/vk_window_lib-install"
cmake --build build
./build/my_app
```

`CMAKE_PREFIX_PATH` 要指向安装目录，而不是仓库源码目录。如果安装到 `/usr/local` 或 Homebrew 默认前缀，通常不需要手动指定。

#### 运行结果

两种方式都会打开一个 800×450 的窗口：白色背景，左上角区域是蓝色矩形，右侧是红色圆形。按 `Esc` 或点击红色关闭按钮退出。

如果使用 Xcode 生成器（`-G Xcode`），构建命令需要加 `--config Release`，可执行文件位于 `build/Release/my_app`。本文其余示例默认使用 Makefiles。

### 看懂第一个窗口程序

#### 主循环

| 代码 | 作用 |
| --- | --- |
| `Application application;` | 管理共享的原生运行环境和事件泵。应用级轮询通过它完成。 |
| `Window window({...});` | 创建原生窗口和绘制资源。三个字段依次是宽、高和标题。 |
| `application.PollEvents()` | 泵送系统事件、发布本轮输入快照；应用收到退出请求时返回 `false`。 |
| `window.PollEvent(event)` | 逐条取出当前窗口的事件。普通输入和窗口通知不会直接回调应用代码，而是进入队列由主循环消费。 |
| `CloseRequested` | 用户点击了窗口关闭按钮。主循环决定何时退出。 |
| `IsKeyPressed(Key::Escape)` | 读取本轮 `PollEvents` 发布的按下边沿。 |
| `window.Redraw(color_white)` | 开始一帧并清空整幅画布。返回 `false` 时没有开始绘制。 |
| `DrawRect`、`DrawCircle` | 在活动帧内录制绘制命令。 |
| `window.Present()` | 提交并呈现本帧。每次成功开始绘制后都必须调用 `Present` 或 `CancelDrawing`。 |
| `application.WaitEvents(1.0 / 60.0)` | 最多等待 1/60 秒，避免在窗口暂时不能绘制时空转。 |

绘制循环可以概括为：

```text
PollEvents ──► 处理事件 ──► Redraw ──► Draw* ──► Present ──► 下一轮
     ▲                                                        │
     └────────────────── 系统事件 / 垂直同步 ◄────────────────┘
```

`Redraw` 返回 `false` 表示窗口隐藏、最小化或暂时无法取得可呈现目标。此时不要调用 `Draw*` 或 `Present`，继续泵送事件，等下一轮再试。

`WaitEvents` 只负责等待原生事件进入队列；它不会发布输入快照。下一次循环调用 `PollEvents` 时才会发布新的按键和鼠标状态。

`WindowOptions::vsync` 默认为 `true`，正常绘制时 `Present` 会按显示器刷新节奏限速，所以主循环只在 `Redraw` 返回 `false` 时等待。如果关闭垂直同步，需要自己用 `WaitEvents` 或计时控制帧率。

#### 建议加上异常处理

库在参数错误、资源创建失败或设备异常时抛出 `std::exception` 的派生类。开发阶段建议在 `main` 外层捕获并打印错误：

```cpp
#include <cstdio>
#include <exception>

int main()
{
    try
    {
        // Put the window and main loop above here.
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ERROR] %s\n", error.what());
        return 1;
    }
}
```

常见异常类型：

| 类型 | 含义 |
| --- | --- |
| `vk_window_lib::UsageError` | 调用顺序或参数不符合约定，例如没有开始绘制就调用 `Draw*`。 |
| `vk_window_lib::FontUsageError` | 字号无效，或文字缺少已缓存字形。 |
| `vk_window_lib::WindowError` | 原生窗口调用失败，带 GLFW 错误码。 |
| `vk_window_lib::Error` | 其他库错误，包括图片解码和资源创建失败。 |

`UsageError` 和 `FontUsageError` 都派生自 `Error`，`Error` 派生自 `std::runtime_error`。捕获 `std::exception` 可以覆盖全部情况。

### 画图元

绘图原点在窗口内容区左上角，`x` 向右，`y` 向下。所有坐标、尺寸和线宽都使用逻辑点：

```cpp
window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
```

这行代码在 `(40, 40)` 处画一个宽 240、高 120 的矩形。Retina 屏幕上库会自动按显示倍率转换，调用方不要自己乘 2。

常用图元：

```cpp
window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
window.DrawRoundedRect({320, 40, 240, 120}, 24, vk_window_lib::color_green);
window.DrawCircleOutline({180, 300}, 70, vk_window_lib::color_red, 6);
window.DrawTriangle({300, 360}, {370, 240}, {440, 360}, vk_window_lib::color_purple_500);
window.DrawLine({520, 280}, {700, 380}, vk_window_lib::color_black, 3);

// The shadow is drawn before the body; here only the shadow is drawn, and the body can then be painted over it with DrawRoundedRect.
window.DrawShadow({540, 40, 180, 120}, 16, vk_window_lib::color_gray_400, 18);
```

颜色使用 `Color{r, g, b, a}`，分量范围通常是 `0` 到 `1`，RGB 是 sRGB 编码值，alpha 是线性不透明度。`color_palette.hpp` 提供了常用色和语义色，不包含该头文件时也可以直接写 `vk_window_lib::Color{0.2f, 0.4f, 1.0f, 1.0f}`。

`Redraw` 的默认背景是透明黑色。普通不透明窗口建议显式传入不透明背景，例如 `color_white`；否则透明画布与窗口合成后可能看起来是黑色。图元的 alpha 只影响它与画布上已有内容的混合，不能用来擦除已有像素；需要擦除时使用 `ClearRect`。

绘制按调用顺序合成，后画的内容覆盖或混合到先画的内容上。接口细节和空尺寸规则见 [API 文档：基础图形](API.md#基础图形)。

### 显示文字

文字需要两步：帧外准备字形，帧内绘制。

```cpp
#include <string_view>

constexpr float kFontSize = 28;
constexpr std::string_view kTitle = "你好，VK Window Lib";

// Outside the frame: prepare the whole text. Call again after the text or font size changes.
window.CacheText(kTitle, kFontSize);

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawText({40, 220, 720, 60}, kTitle, vk_window_lib::color_black, kFontSize, vk_window_lib::TextAlign::Center);
    window.Present();
}
```

关键规则：

- `CacheText` 必须在没有活动绘制时调用，也就是 `Redraw` 之前。
- `DrawText` 不会自动光栅化或缓存缺失字形。整段文字缺少任一所需字形时，会在绘制任何部分之前抛出 `FontUsageError`。
- 传给 `DrawText` 的字号要和 `CacheText` 使用同一个逻辑字号；文本、字号或显示倍率变化后重新缓存。最简单的做法是每轮 `Redraw` 前都缓存本轮文本，已命中的文字不会重复光栅化。
- 推荐直接缓存将要绘制的完整文本。只缓存字母表不一定覆盖连字等排版结果。
- `DrawText` 的矩形中，`x` 和 `w` 决定每行水平对齐范围，`y` 是首行排版顶部，`h` 不参与垂直居中或裁剪。
- 只有 `\n` 会换行；库不会自动折行或添加省略号。

文字变化频繁时，在每轮 `Redraw` 之前缓存本轮要显示的完整文本：

```cpp
window.CacheText(text, kFontSize);

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawText({40, 40, 720, 80}, text, vk_window_lib::color_black, kFontSize);
    window.Present();
}
```

需要测量文字时使用 `GetTextWidth`、`GetLineHeight` 或 `GetLineMetrics`，这些调用也要放在帧外。完整规则见 [API 文档：文字与字符缓存](API.md#文字与字符缓存)。

### 显示图片

图片在帧外加载为 `Texture`，在帧内绘制。

假设工程目录如下，图片放在 `assets/example.png`：

```text
my_app/
├── CMakeLists.txt
├── main.cpp
└── assets/
    └── example.png
```

加载和绘制：

```cpp
const vk_window_lib::Texture image = window.LoadTexture("assets/example.png");

if (window.Redraw(vk_window_lib::color_white))
{
    window.DrawTexture({40, 240, 320, 180}, image);
    window.Present();
}
```

- `LoadTexture` 使用 ImageIO 解码 PNG、JPEG、HEIC 等系统支持的格式，并自动应用 EXIF 方向；失败时抛 `Error`。
- 相对路径以进程的工作目录为准，不是以 `main.cpp` 所在目录为准。上面从 `my_app` 目录运行 `./build/my_app`，所以 `assets/example.png` 能正确找到。如果从 IDE 启动，请把工作目录设置为工程根目录。
- `DrawTexture` 的 `destination` 是逻辑点矩形，图片会被缩放到该矩形。宽或高非正时跳过绘制。
- 纹理创建和加载要在帧外执行；`DrawTexture` 在活动帧内调用。
- 纹理可以跨同一共享设备上的窗口使用。用其他设备的窗口绘制会抛 `UsageError`。

也可以从内存中的 RGBA8 像素创建纹理：

```cpp
const vk_window_lib::Texture checker = window.CreateTexture({2, 2}, pixels);
```

`pixels` 必须是长度为 `width * height * 4` 的连续数据，原点在左上，RGB 为 sRGB 编码。需要缩小图片时，可在加载时传入 `vk_window_lib::TextureOptions{.generate_mipmaps = true}`。更多参数见 [API 文档：纹理](API.md#纹理)。

### 处理输入

`Application::PollEvents` 每轮只调用一次，然后把每个窗口的事件队列清空。下面的循环新增了鼠标点击记录：

```cpp
#include <optional>

std::optional<vk_window_lib::Point> last_click;

while (running && application.PollEvents())
{
    vk_window_lib::WindowEvent event;
    while (window.PollEvent(event))
    {
        switch (event.type)
        {
        case vk_window_lib::WindowEventType::CloseRequested: running = false; break;

        case vk_window_lib::WindowEventType::KeyPress:

            if (event.key == vk_window_lib::Key::Escape)
            {
                running = false;
            }
            break;

        case vk_window_lib::WindowEventType::MousePress:

            if (event.button == vk_window_lib::MouseButton::Left)
            {
                last_click = event.position;
            }
            break;

        default: break;
        }
    }
    if (!running) break;

    if (!window.Redraw(vk_window_lib::color_white))
    {
        application.WaitEvents(1.0 / 60.0);
        continue;
    }

    if (last_click) window.DrawCircle(*last_click, 18, vk_window_lib::color_orange_500);

    window.Present();
}
```

输入相关的约定：

- 处理点击时使用该次 `MousePress` 的 `event.position`。轮询后的 `GetMousePosition()` 是即时查询，可能已经反映随后的移动。
- `IsKeyDown`、`IsKeyPressed`、`IsKeyReleased` 读取最近一轮 `PollEvents` 发布的快照。每轮只轮询一次，再处理所有窗口。
- 输入法提交的字符通过 `TextInput` 事件和 `GetTextInput()` 读取；预编辑文本不会触发 `TextInput`。
- 每轮都要清空事件队列，避免事件堆积。队列容量默认 4096，溢出时会丢弃最旧事件，可用 `GetDroppedEventCount()` 检查。
- 普通输入和窗口通知不会直接执行你的处理代码；它们进入事件队列，由主循环消费。AppKit 交互缩放是例外，可通过 `SetLiveResizeCallback` 注册回调。

多窗口、事件合并和实时缩放的完整规则见 [API 文档：输入、事件与多窗口](API.md#输入事件与多窗口)。

### 按需重绘

前面的程序每轮都调用 `Redraw`，适合学习和简单的动态画面。桌面应用通常只在内容变化时重绘，以减少 CPU 和 GPU 占用。

| 接口 | 适用场景 |
| --- | --- |
| `Redraw(background)` | 首次显示、窗口尺寸或显示倍率变化、页面切换等需要整帧重画的场景。 |
| `RedrawRegion(region, background)` | 只更新一个矩形区域，区域外保留上次成功呈现的像素。 |
| `NeedsPresentationRetry()` | 呈现请求失败后，决定是否在下一轮补画。 |

简化的事件驱动循环：

```cpp
bool dirty = true;

while (running && application.PollEvents())
{
    // Set dirty to true while handling events.

    if (!dirty)
    {
        application.WaitEvents();
        continue;
    }

    if (!window.Redraw(vk_window_lib::color_white))
    {
        application.WaitEvents(1.0 / 60.0);
        continue;
    }

    window.DrawRect({40, 40, 240, 120}, vk_window_lib::color_blue);
    window.Present();
    dirty = window.NeedsPresentationRetry();
}
```

`RedrawRegion` 需要先成功呈现过一帧；首次显示、帧缓冲尺寸变化和显示倍率变化后，应先用一次 `Redraw` 恢复整幅画布。局部区域要覆盖本次和上次绘制影响的所有像素，包括阴影和抗锯齿边缘。完整示例见 [examples/main.cpp](../examples/main.cpp)，规则见 [API 文档：重绘与提交](API.md#重绘与提交)。

### 常见错误速查

| 现象 | 常见原因 | 处理 |
| --- | --- | --- |
| `cmake --preset macos` 报未知 preset | CMake 版本过低，或当前目录不是仓库根目录 | 升级到 CMake 3.25+，并在仓库根目录执行。 |
| 配置时报找不到 Vulkan 头文件 | 未安装 `vulkan-headers` | `brew install vulkan-headers`。Intel Homebrew 前缀是 `/usr/local`。 |
| 配置时报找不到 `glslc` | 未安装 `shaderc`，或 PATH 中没有 Homebrew 的 `bin` | `brew install shaderc`，检查 `$(brew --prefix)/bin` 是否在 `PATH` 中。 |
| 配置时报找不到 MoltenVK | 未安装 `molten-vk`，或安装路径不在默认前缀 | `brew install molten-vk`，必要时设置 `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib`。 |
| `find_package(vk_window_lib CONFIG REQUIRED)` 失败 | 没有安装库，或没有把安装目录传给 `CMAKE_PREFIX_PATH` | 先执行 `cmake --install`，再带 `-DCMAKE_PREFIX_PATH=...` 重新配置。 |
| 链接时报找不到 `vk_window_lib` 符号 | 直接链接了 `.a` 文件，没有使用导入目标 | 改为链接 `vk_window_lib::vk_window_lib`。 |
| 窗口打开后是黑色 | `Redraw` 使用了默认透明黑背景 | 传入不透明背景，例如 `window.Redraw(vk_window_lib::color_white)`。 |
| 调用了 `Draw*` 但画面没有变化 | 绘制不在 `Redraw` 和 `Present` 之间，或 `Redraw` 返回了 `false` | 检查调用顺序和 `Redraw` 返回值；每帧都要 `Present`。 |
| `DrawText` 抛 `FontUsageError` | 帧前没有缓存完整文本，或字号不一致 | 在 `Redraw` 之前对同一逻辑字号调用 `CacheText`。 |
| `CacheText`、`LoadTexture` 抛 `UsageError` | 当前窗口还有未结束的绘制 | 先调用 `Present` 或 `CancelDrawing`，资源准备放在帧外。 |
| 图片不显示 | 工作目录不对、路径错误，或 `LoadTexture` 已经抛异常 | 从包含 `assets` 的目录运行程序，检查异常和纹理所属设备。 |
| `Redraw` 一直返回 `false` | 窗口隐藏、最小化或暂时无法取得呈现目标 | 继续调用 `PollEvents` 和 `WaitEvents`，下一轮再试。 |
| CPU 占用很高 | 没有任何等待，主循环在空转 | 使用 `WaitEvents` 或改成按需重绘。 |
| 程序无法退出 | 没有处理 `CloseRequested`，或主循环忽略了 `PollEvents` 的返回值 | 内层循环处理关闭事件，外层检查 `PollEvents()`。 |

更多接口级问题见 [API 文档：常见问题速查](API.md#常见问题速查)。

### 下一步

- 想直接看完整应用：阅读 [examples/main.cpp](../examples/main.cpp) 和 [examples/view.hpp](../examples/view.hpp)。
- 想查某个函数的精确行为：阅读 [API 文档](API.md)。
- 想运行测试、启用 validation layer、格式化或安装：阅读 [构建与安装](BUILDING.md)。
- 想了解版本、兼容和线程契约：阅读 [版本与兼容策略](COMPATIBILITY.md)。
- 想了解当前版本能力：阅读 [CHANGELOG](../CHANGELOG.md)。
