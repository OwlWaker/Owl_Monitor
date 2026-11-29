# VK Window Lib

English | [中文](#中文)

[![build](https://github.com/OwlWaker/vk_window_lib/actions/workflows/ci.yml/badge.svg)](https://github.com/OwlWaker/vk_window_lib/actions/workflows/ci.yml)

VK Window Lib is a C++20 2D drawing library for macOS. It uses AppKit to create windows, Vulkan and MoltenVK for presentation, and CoreText for typesetting, and provides a per-window event queue, basic primitives, and text and texture drawing interfaces. It targets projects that want to manage their own state and drawing loop in application code. The current version is 1.0.0, the first public release; for versioning and compatibility policy, see [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

The library only handles windows, input, and 2D drawing. It does not provide buttons, text fields, layout, or themes. The liquid-glass calculator interface in the example is likewise drawn pixel by pixel by application code.

## Design Philosophy

VK Window Lib aims to be a thin, controllable macOS 2D drawing foundation: it does the low-level work of windows, input, text, textures, and frame submission well, and leaves interface structure, layout, and interaction state to the application.

- **The main loop belongs to the application**: The library does not hide the event pump or the frame loop. The application decides when to call `PollEvents`, `Redraw`, `Present`, and when to wait, so it can plug in its own update cadence and state model.
- **Serial on the main thread**: Windows, input, fonts, and drawing run serially on the main thread by default; only `Application::Wake` may be called from a worker thread, which avoids implicit synchronization and cross-thread resource races.
- **Explicit resource preparation**: Text is cached with `CacheText` first, textures are loaded with `LoadTexture` or created with `CreateTexture` first, and a frame only records drawing commands. There is no implicit glyph fallback and no resource creation hidden inside a drawing call.
- **Fail early**: Wrong call order throws `UsageError`, missing glyphs throw `FontUsageError`, and device loss is exposed through `GraphicsDeviceStatus`. The library does not degrade silently; problems stop where they occur.
- **Keep the canvas, update on demand**: Each window keeps its own 2D canvas. `Redraw` rebuilds the whole frame and `RedrawRegion` updates only the given region, which suits desktop-style interfaces with local changes.
- **Shared device, independent windows**: Windows own independent event queues and swapchains, while textures and font caches on the same `GraphicsDevice` can be reused across windows.
- **macOS native first**: Windows and text are built on AppKit, CoreText, and CoreGraphics, and presentation on Vulkan and MoltenVK. macOS native behavior is not hidden behind a cross-platform abstraction.
- **A foundation layer only**: No widgets, themes, or layout system. Applications compose primitives, text, and textures into their own interfaces, and the library stays small, predictable, and easy to combine.

These trade-offs mean VK Window Lib does not chase an out-of-the-box widget ecosystem; it chases explicit lifetimes, predictable drawing behavior, and enough low-level control.

## Documentation Map

| Goal | Document |
| --- | --- |
| First use, creating a project from scratch | [Getting Started](docs/GETTING_STARTED.md) |
| Understanding design trade-offs | [Design Philosophy](#design-philosophy) in this document |
| Running the example quickly | [Quick Start](#quick-start) in this document |
| Complete interfaces, resources, and error rules | [API Documentation](docs/API.md) |
| Build options, tests, validation, formatting, and installation | [Building and Installing](docs/BUILDING.md) |
| Single-window drawing and input | [API Documentation: Drawing Lifecycle](docs/API.md#drawing-lifecycle) |
| Displaying images | [API Documentation: Textures](docs/API.md#textures) |
| Sharing resources across multiple windows | [API Documentation: Graphics Device](docs/API.md#graphics-device) and [Input, Events, and Multiple Windows](docs/API.md#input-events-and-multiple-windows) |
| Common errors | [Getting Started: Common Errors Quick Reference](docs/GETTING_STARTED.md#common-errors-quick-reference) and [API Documentation: Common Issues Quick Reference](docs/API.md#common-issues-quick-reference) |
| Device loss and version upgrades | [Versioning and Compatibility Policy](docs/COMPATIBILITY.md) |
| Viewing the change log | [CHANGELOG](CHANGELOG.md) |
| Source code, issues, and releases | [GitHub repository](https://github.com/OwlWaker/vk_window_lib) |
| Looking at a complete desktop application directly | [examples/main.cpp](examples/main.cpp) |

## Capability Overview

| Category | What it does | Main entry points |
| --- | --- | --- |
| Drawing | Rectangles, rounded rectangles, circles, rings, triangles, lines, and shadows | `Redraw`, `RedrawRegion`, `Draw*` |
| Text | UTF-8, multi-line, horizontal alignment, font metrics, and explicit glyph caching | `CacheText`, `DrawText` |
| Textures | Files/raw pixels, mipmaps, nearest/linear, tint, region updates, readback | `LoadTexture`, `CreateTexture`, `DrawTexture`, `Texture::Update` |
| Events | Per-window event queue, keyboard and mouse snapshots, Unicode input, queue capacity limit | `Application::PollEvents`, `Window::PollEvent` |
| Multiple windows and devices | Shared device, texture and font caches, explicit device handle, window queues | `GraphicsDevice`, `WindowOptions::device` |
| Diagnostics | Canvas readback, render statistics, device status, and validation layer | `Window::ReadPixels`, `RenderStats`, `GraphicsDeviceStatus` |

## Quick Start

### 1. Clone the Repository

```sh
git clone https://github.com/OwlWaker/vk_window_lib.git
cd vk_window_lib
```

The remaining commands run from the repository root.

### 2. Install Dependencies

CMake 3.25+, a C++20 compiler, Vulkan headers, glslc, and MoltenVK are required. With Homebrew:

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

The project ships the GLFW Cocoa sources needed for the build, so GLFW does not need to be installed separately. For a complete environment check and common issues, see [Getting Started: Preparing the Environment](docs/GETTING_STARTED.md#preparing-the-environment).

### 3. Run the Bundled Example

Run from the repository root:

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

A **Sum Studio** calculator appears in the window, demonstrating primitives, text, textures, partial redraws, and interactive scaling. For controls and drawing strategy, see [Building and Installing: Desktop Demo](docs/BUILDING.md#desktop-demo).

### 4. Install the Library

Using the build from the previous step, install the library to your home directory from the repository root:

```sh
cmake --install out/macos --prefix "$HOME/vk_window_lib-install"
```

### 5. Create Your Own Project

Integrate the installed library in your own `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

Minimal program:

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

        // When the window is hidden, minimized, or temporarily cannot obtain a drawing target, Redraw returns false.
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

Configure, build, and run in the `my_app` directory:

```sh
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$HOME/vk_window_lib-install"
cmake --build build
./build/my_app
```

For installation steps, `add_subdirectory` integration, a section-by-section walkthrough, and more examples, see [Getting Started: Creating Your Own Project](docs/GETTING_STARTED.md#creating-your-own-project).

### Core Conventions

- Drawing coordinates, sizes, font sizes, and input positions use logical points; the library converts them to pixels by the display scale factor, so callers should not apply scaling themselves.
- After every successful `Redraw` or `RedrawRegion` call, the drawing must be finished with `Present` or `CancelDrawing`.
- Text must be prepared with `CacheText` before the frame; `DrawText` does not cache missing glyphs automatically and throws `FontUsageError` when a glyph is missing.
- Window creation, event pumping, font caching, and drawing run serially on the main thread by default; `Application::Wake` may be called from a worker thread.

When an image already exists, use `window.RedrawRegion(rect, background)` to clear and redraw the given region. Refreshes, size changes, and display scale changes enter the event queue; after handling `Resized`, `FramebufferResized`, or `Refresh`, redo the layout and submit a full frame. During AppKit interactive resizing, you can register `SetLiveResizeCallback` to redraw synchronously. See [Redraw and Present](docs/API.md#redraw-and-present) and [Input, Events, and Multiple Windows](docs/API.md#input-events-and-multiple-windows).

## Build

For complete environment preparation, build options, local debugging, tests, validation, formatting, and installation integration, see [Building and Installing](docs/BUILDING.md).

### Build the Library

Use the default options to build only the library:

```sh
cmake -S . -B out/build
cmake --build out/build
```

### Build the Desktop Demo

Run from the repository root:

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

The desktop demo **Sum Studio** is a WinUI 3 style macOS calculator that demonstrates primitives, text, textures, partial redraws, and interactive scaling. For controls and drawing strategy, see [Building and Installing: Desktop Demo](docs/BUILDING.md#desktop-demo).

## License

VK Window Lib is released under the [zlib License](LICENSE). The GLFW sources shipped with the source code are covered by [its own license](deps/glfw/LICENSE.md).

---

## 中文

[English](#vk-window-lib) | 中文

[![build](https://github.com/OwlWaker/vk_window_lib/actions/workflows/ci.yml/badge.svg)](https://github.com/OwlWaker/vk_window_lib/actions/workflows/ci.yml)

VK Window Lib 是一个面向 macOS 的 C++20 2D 绘图库。它使用 AppKit 创建窗口、Vulkan 与 MoltenVK 呈现、CoreText 排版，提供窗口事件队列、基础图元、文字和纹理绘制接口，面向希望在应用代码中自行管理状态与绘制循环的项目。当前版本为 1.0.0，是首个公开版本；版本与兼容策略见 [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md)。

本库只负责窗口、输入和 2D 绘制，不提供按钮、文本框、布局或主题。示例中的液态玻璃背景的计算器界面同样由应用代码逐像素绘制。

### 设计理念

VK Window Lib 希望做一层薄而可控的 macOS 2D 绘制基础层：把窗口、输入、文字、纹理和帧提交这些底层能力做好，把界面结构、布局和交互状态留给应用。

- **主循环归应用所有**：库不隐藏事件泵和帧循环。应用决定何时调用 `PollEvents`、`Redraw`、`Present` 和等待，便于接入自己的更新节奏和状态模型。
- **主线程串行**：窗口、输入、字体和绘制默认在主线程串行执行；只有 `Application::Wake` 可以从工作线程调用，避免隐式同步和跨线程资源竞争。
- **资源准备显式化**：文字先 `CacheText`，纹理先 `LoadTexture` 或 `CreateTexture`，帧内只录制绘制命令。没有隐式字形回退，也没有藏在绘制调用里的资源创建。
- **错误尽早暴露**：调用顺序错误抛 `UsageError`，缺字抛 `FontUsageError`，设备丢失通过 `GraphicsDeviceStatus` 暴露。库不静默降级，让问题停在发生的位置。
- **保留画布，按需更新**：每个窗口保留自己的 2D 画布。`Redraw` 重建整帧，`RedrawRegion` 只更新指定区域，适合构建桌面式、局部变化的界面。
- **共享设备，独立窗口**：窗口拥有独立的事件队列和交换链，同一 `GraphicsDevice` 上的纹理与字体缓存可以跨窗口复用。
- **macOS 原生优先**：窗口和文字基于 AppKit、CoreText 与 CoreGraphics，呈现基于 Vulkan 和 MoltenVK。不为跨平台抽象掩盖 macOS 的原生行为。
- **只做基础层**：不提供控件、主题和布局系统。应用用图元、文字和纹理组合出自己的界面，库保持小巧、可预测、易组合。

这些取舍意味着 VK Window Lib 不追求开箱即用的控件生态，而追求明确的生命周期、可预测的绘制行为和足够底层的控制力。

### 文档导航

| 目标 | 文档 |
| --- | --- |
| 第一次使用、从零创建工程 | [从零开始](docs/GETTING_STARTED.md) |
| 了解设计取舍 | 本文[设计理念](#设计理念) |
| 快速跑通示例 | 本文[快速开始](#快速开始) |
| 完整接口、资源和错误规则 | [API 文档](docs/API.md) |
| 构建选项、测试、validation、格式化和安装 | [构建与安装](docs/BUILDING.md) |
| 单窗口绘图和输入 | [API 文档：绘制生命周期](docs/API.md#绘制生命周期) |
| 显示图片 | [API 文档：纹理](docs/API.md#纹理) |
| 多个窗口共享资源 | [API 文档：图形设备](docs/API.md#图形设备) 和 [输入、事件与多窗口](docs/API.md#输入事件与多窗口) |
| 常见错误 | [从零开始：常见错误速查](docs/GETTING_STARTED.md#常见错误速查) 和 [API 文档：常见问题速查](docs/API.md#常见问题速查) |
| 设备丢失和版本升级 | [版本与兼容策略](docs/COMPATIBILITY.md) |
| 查看变更记录 | [CHANGELOG](CHANGELOG.md) |
| 源码、问题和版本发布 | [GitHub 仓库](https://github.com/OwlWaker/vk_window_lib) |
| 直接看完整桌面应用 | [examples/main.cpp](examples/main.cpp) |

### 能力概览

| 类别 | 能做什么 | 主要入口 |
| --- | --- | --- |
| 绘图 | 矩形、圆角矩形、圆、圆环、三角形、线条和阴影 | `Redraw`、`RedrawRegion`、`Draw*` |
| 文字 | UTF-8、多行、水平对齐、字体度量和显式字形缓存 | `CacheText`、`DrawText` |
| 纹理 | 文件/原始像素、mipmap、最近邻/线性、色调、区域更新、回读 | `LoadTexture`、`CreateTexture`、`DrawTexture`、`Texture::Update` |
| 事件 | 每窗口事件队列、键鼠快照、Unicode 输入、队列容量上限 | `Application::PollEvents`、`Window::PollEvent` |
| 多窗口与设备 | 共享设备、纹理和字体缓存，显式设备句柄，窗口队列 | `GraphicsDevice`、`WindowOptions::device` |
| 诊断 | 画布回读、渲染统计、设备状态和 validation layer | `Window::ReadPixels`、`RenderStats`、`GraphicsDeviceStatus` |

### 快速开始

#### 1. 克隆仓库

```sh
git clone https://github.com/OwlWaker/vk_window_lib.git
cd vk_window_lib
```

后续命令均在仓库根目录执行。

#### 2. 安装依赖

需要 CMake 3.25+、C++20 编译器、Vulkan 头文件、glslc 和 MoltenVK。使用 Homebrew 时：

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

项目自带构建所需的 GLFW Cocoa 源码，不需要单独安装 GLFW。完整的环境检查和常见问题见 [从零开始：准备环境](docs/GETTING_STARTED.md#准备环境)。

#### 3. 运行自带示例

在仓库根目录执行：

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

窗口中出现 **Sum Studio** 计算器，展示图元、文字、纹理、局部重绘和交互缩放。操作方式和绘制策略见 [构建与安装：桌面示例](docs/BUILDING.md#桌面示例)。

#### 4. 安装库

沿用上一步的构建，在仓库根目录把库安装到用户目录：

```sh
cmake --install out/macos --prefix "$HOME/vk_window_lib-install"
```

#### 5. 创建自己的工程

在自己的 `CMakeLists.txt` 中接入已安装的库：

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

最小程序：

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

        // When the window is hidden, minimized, or temporarily cannot obtain a drawing target, Redraw returns false.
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

在 `my_app` 目录配置、构建并运行：

```sh
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$HOME/vk_window_lib-install"
cmake --build build
./build/my_app
```

安装步骤、`add_subdirectory` 接入方式、逐段解释和更多示例见 [从零开始：创建自己的工程](docs/GETTING_STARTED.md#创建自己的工程)。

#### 核心约定

- 绘图坐标、尺寸、字号和输入位置使用逻辑点，库会按显示倍率转换为像素，调用方不要自行缩放。
- 每次成功调用 `Redraw` 或 `RedrawRegion` 后，必须用 `Present` 或 `CancelDrawing` 结束本次绘制。
- 文字必须在帧前用 `CacheText` 准备；`DrawText` 不会自动缓存缺失字形，缺字时抛 `FontUsageError`。
- 窗口创建、事件泵送、字体缓存和绘图默认在主线程串行执行；`Application::Wake` 可以从工作线程调用。

已有画面时，用 `window.RedrawRegion(rect, background)` 清理并重画指定区域。刷新、尺寸和显示倍率变化会进入事件队列；处理 `Resized`、`FramebufferResized` 或 `Refresh` 后重新布局并提交整帧。AppKit 交互缩放期间可注册 `SetLiveResizeCallback` 同步重绘。用法见 [重绘与提交](docs/API.md#重绘与提交) 和 [输入、事件与多窗口](docs/API.md#输入事件与多窗口)。

### 构建

完整的环境准备、构建选项、本地调试、测试、validation、格式化和安装接入见 [构建与安装](docs/BUILDING.md)。

#### 构建库

只构建库时使用默认选项：

```sh
cmake -S . -B out/build
cmake --build out/build
```

#### 构建桌面示例

在仓库根目录执行：

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

桌面示例 **Sum Studio** 是一个 WinUI 3 风格的 macOS 计算器，展示图元、文字、纹理、局部重绘和交互缩放。操作方式和绘制策略见 [构建与安装：桌面示例](docs/BUILDING.md#桌面示例)。

### 许可证

VK Window Lib 采用 [zlib 许可证](LICENSE)。随源码提供的 GLFW 适用其[自身的许可证](deps/glfw/LICENSE.md)。
