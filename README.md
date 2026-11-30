# OwlMonitor

[English](#owlmonitor) · [简体中文](#简体中文)

A macOS task-manager UI built with **vk_window_lib** (AppKit windows, Vulkan on top of Metal through MoltenVK, CoreText text) and a small immediate-mode widget layer, with a WinUI 3-inspired design for system monitoring. **The interface language follows the macOS system language** (Chinese on zh systems, English otherwise).

> Requires Apple Silicon and macOS 26.2 or later. Window, input and 2D drawing go through **vk_window_lib**, vendored under `deps/vk_window_lib`; it needs the Vulkan toolchain (MoltenVK + glslc) and compiles its shaders to SPIR-V at build time, with no runtime shader compilation.

## Screenshots

**Performance**

![Performance page with CPU history and per-core charts](P1.png)

**Processes**

![Processes page with search and CPU, memory, and disk usage](P2.png)

## Motivation

The built-in macOS **Activity Monitor** cannot distinguish between **foreground and background apps** (all processes are listed together), and per-process CPU / memory / disk usage is shown as **raw numbers only**, making it hard to see at a glance which app is consuming resources.

OwlMonitor draws inspiration from the Windows 11 Task Manager: it groups processes into **Apps / Background processes** and presents each process's resource usage with **colored icons + color bars / curves**, making resource consumption clear at a glance.

## Features

### Window and navigation

- **Performance**, **Processes**, **Settings** and **About** live in a left sidebar that switches to icons in narrower windows.
- **Liquid Glass** is on by default. The title bar and sidebar reveal the native macOS backdrop, and a more opaque surface keeps the content readable.
- The window uses the native macOS close, minimize and zoom buttons. Drag the window by its title area.

### Performance page
- **CPU**: overall utilization chart and an S / P / E logical-core grid with a per-core sparkline
- **Memory**: usage curve + App / Wired / Compressed / Cached segments
- **GPU**: usage curve + architecture / memory info

### Processes page
- **Apps / Background processes** grouping (by window ownership, not just focus; minimized apps included)
- **Colored app icons** for both foreground and background processes
- Real-time **CPU / Memory / Disk** (disk shown as per-process I/O rate)
- **Click column headers to sort** (descending first, toggling asc/desc on re-click; defaults to CPU usage descending)
- **Search box** (self-drawn immediate-mode text field: caret, ←/→/Home/End, ⌘V, Esc clears) to filter by process display name / process name / PID
- **Pinned header and Total row**: the column header and the summary row stay fixed at the top and touch each other; only the groups below scroll
- **Scrollbar + mouse-wheel clamping** (no blank space after collapsing groups)
- **End process**: selecting a row enables the **End process** button in the page header; it shows a native confirmation sheet, first requests a graceful exit (SIGTERM), then offers a force end (SIGKILL) if it doesn't exit in time
- **Dark / light theme** (follows system) and **interface language follows system**

### Settings page
- **Refresh intervals** as segmented options: performance page 0.5 / 1 / 2 / 5 s, process list 1 / 2 / 5 / 10 s
- **End-process wait time** (1 / 2 / 5 / 10 s) before the force-quit offer kicks in
- Shows the system theme, lets you turn **Liquid Glass** on or off under **Appearance**, and offers **Reset to defaults**
- Values apply immediately; they are kept for the current session only (not persisted yet)

### About page
- Application name, **version** (taken from the latest git tag at build time) and license
- **Tech stack** and **runtime environment** (macOS version, chip, physical/logical cores, memory, GPU)
- A button that opens the **GitHub project page** in the default browser

## Tech stack

- **C++20**
- **vk_window_lib** (AppKit + Vulkan on MoltenVK): windows, input, rects, rounded outlines, lines, text and RGBA textures with GPU scissor; its shaders are compiled to SPIR-V at build time
- **Theme colors** use Owl Monitor’s light and dark palettes
- System sampling: `libproc` / `mach` / `IOKit` / `AppKit` / `CoreGraphics`
- **No native widgets in the UI**: the search box and the end-process button are drawn by the custom immediate-mode widget layer; AppKit provides the window controls, native Liquid Glass, text input, clipboard and URL access, and confirmation sheets

## Build (macOS)

```sh
cmake --preset macos
cmake --build --preset macos
./target/owl_monitor
ctest --test-dir build/macos --output-on-failure
```

Pass `-DOWL_BUILD_TESTS=OFF` to configure the app without the unit tests. `vk_window_lib` is vendored in `deps/vk_window_lib` together with its trimmed GLFW Cocoa sources and built as a static library; there is no separate checkout and no `third_party/` tree. Pass `-DOWL_BUILD_GPU_TESTS=ON` to also build the GPU readback smoke test. The Vulkan toolchain comes from Homebrew:

```sh
brew install molten-vk vulkan-headers shaderc
```

`vk_window_lib` compiles its GLSL to SPIR-V at build time with `glslc`, so the app has no runtime shader compilation. Configuring and building the project does not download anything.

See [`docs/VENDORED.md`](docs/VENDORED.md) for the snapshot version and update instructions.

See [`docs/BUILDING.md`](docs/BUILDING.md) for the full build and packaging guide and [`docs/API.md`](docs/API.md) for application coordinate, lifecycle, sampling, and error contracts.

## Package (.app / DMG)

```sh
./scripts/package_dmg.sh --app   # dist/OwlMonitor.app; refresh dist/OwlMonitor.zip if present
./scripts/package_dmg.sh         # dist/OwlMonitor.app + dist/OwlMonitor.dmg
```

The script assembles `OwlMonitor.app` (Info.plist, `AppIcon.icns` generated from `icon/*.png`), copies the Homebrew `libMoltenVK.dylib` into `Contents/Frameworks` and rewrites the executable's reference to it, then signs the bundle and clears the quarantine attribute. If `dist/OwlMonitor.zip` already exists, it refreshes the archive from that same app bundle. The app version comes from the latest git tag (`v0.2.3` → `0.2.3`); without a tag, the executable displays `dev` and the bundle metadata uses `1.0`. Without `CODESIGN_IDENTITY` it applies an **ad-hoc signature**, which is enough for macOS to offer *Open Anyway* instead of reporting a damaged app:

```sh
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" ./scripts/package_dmg.sh
```

## Directory structure

The source tree stays flat: public headers stay in `src/`, while implementation files are split
by application responsibility.

```
src/
├── main.cpp                     # application entry point and event loop
├── input.cpp                    # event-to-input state translation
├── owl_monitor.cpp              # task manager lifecycle and frame submission
├── overview.cpp                 # overview page and charts
├── platform_macos.mm            # AppKit icons, clipboard, URL and confirmation sheet
├── processes.cpp                # process table and process actions
├── settings.cpp                 # settings and about pages
├── ui.cpp                       # shared widgets, layout, and chart drawing
├── ui_internal.hpp              # private drawing context and theme definitions
└── system.mm                    # system sampling and native AppKit integration
tests/
├── test_owl_monitor.cpp         # pure unit tests (rect, color, history)
├── test_input.cpp               # input bridge tests (event translation, per-frame reset)
└── render_smoke.cpp             # GPU readback smoke test (opt-in, OWL_BUILD_GPU_TESTS)
deps/vk_window_lib/              # vendored vk_window_lib 1.1.0 + its trimmed GLFW sources
docs/API.md                      # application API and behavior contract
docs/BUILDING.md                 # build, check, and packaging instructions
docs/VENDORED.md                 # the vendored snapshot and update notes
scripts/package_dmg.sh           # .app / DMG packaging
```

## Code structure

- **Application code**: the app and existing tests link the same implementation target.
  `main.cpp` supplies the desktop entry point.
- **UI implementation**: `ui.cpp` owns shared widgets and chart primitives; page-specific
  drawing lives in `overview.cpp`, `processes.cpp` and `settings.cpp`. `ui_internal.hpp` is
  private to these implementation files.
- **vk_window_lib**: the vendored static library owns windows, native input, text shaping and
  the Vulkan/MoltenVK backend.
- **Layout**: there is **no layout engine**. `UiLayout::Compute` computes the sidebar, title bar
  and content rectangles directly from the window width/height plus fixed paddings and gaps; each page
  and widget does the same for its rows, columns, cards and cells.
- **Naming**: types, free functions and methods are PascalCase; constants are `k` + PascalCase; member
  variables are snake_case with a trailing underscore; public struct fields stay plain snake_case.
- **Resource ownership**: the entry point owns the application and window. `TaskManager` owns
  the sampler, page state and process icon textures.
- **Unit tests**: `tests/test_owl_monitor.cpp` is the pure, headless value-type test;
  `tests/test_input.cpp` covers the vk_window_lib event bridge; `tests/render_smoke.cpp` is the
  opt-in GPU readback test (`-DOWL_BUILD_GPU_TESTS=ON`).
- **Dependencies**: vk_window_lib is vendored and built as a static library (zlib license, see
  `deps/vk_window_lib/LICENSE`); the only external toolchain dependency is the Homebrew Vulkan
  stack. Configure and build never download anything.

## Rendering architecture

The app handles clicks before preparing the visible page. It queries text metrics, prepares glyphs, and uploads new process
icons before drawing the page through the library.

- **Text**: the app prepares the visible page's labels with `CacheText` before `Redraw`.
  The library handles horizontal alignment and reports missing cached glyphs as `FontUsageError`.
- **Drawing**: the app calls drawing methods between `Redraw` and `Present`.
  The library handles drawing in logical points and clipping via `PushScissor` and `PopScissor`.
- **Icons**: AppKit supplies the icons. The library converts and uploads them as straight sRGB RGBA8.
  The app caches textures until their processes leave the sampled list.

## Known limitations

- Per-process **network / GPU** stats on macOS require private frameworks (`libtop` / `libIOReport`) or the `nettop` subprocess; currently **not implemented**. Disk / CPU / memory use public APIs.
- Some system / daemon processes (root, SIP-protected) may hide names and data, shown as **N/A**.
- Ending a process may fail for ones without permission (`EPERM`) or already gone (`ESRCH`); the UI handles this without side effects.

---

## 简体中文

[English](#owlmonitor) · [简体中文](#简体中文)

一款基于 **vk_window_lib**（AppKit 窗口、Vulkan / MoltenVK 呈现、CoreText 排版）构建的 macOS 任务管理器界面，界面层保留自研的即时模式控件层，采用受 WinUI 3 启发的任务管理界面。**界面语言自动跟随 macOS 系统语言**（中文系统显示中文，英文系统显示英文）。

> 需要 Apple 芯片和 macOS 26.2 或更新版本。窗口、输入与 2D 绘制走 **vk_window_lib**（随仓库放在 `deps/vk_window_lib`）；需要 Vulkan 工具链（MoltenVK + glslc），着色器在构建期编成 SPIR-V，运行期没有编译步骤。

## 界面截图

**性能页**

![性能页展示 CPU 历史用量和各核心曲线](P1.png)

**进程页**

![进程页展示搜索框和 CPU、内存、磁盘用量](P2.png)

## 项目动机

macOS 官方「活动监视器」**无法区分前后台应用**（所有进程混在一起），进程的 CPU / 内存 / 磁盘等资源占用**只有数字**，缺乏直观的图形化展示，很难一眼看出「哪个应用在吃资源」。

OwlMonitor 借鉴 Windows 11 任务管理器的体验，把进程按 **应用 / 后台进程** 分组，并用 **彩色图标 + 色块 / 曲线** 直观呈现每个进程的资源占用，让资源消耗一目了然。

## 特性

### 窗口与导航

- **性能、进程、设置、关于**位于左侧导航栏。窗口较窄时，导航栏切换为图标模式。
- **液态玻璃**默认开启。标题栏和侧栏透出 macOS 原生背景效果，内容区则使用不透明度更高的底色，方便阅读。
- 窗口使用 macOS 原生的关闭、最小化和缩放按钮。按住标题区域即可拖动窗口。

### 性能页
- **CPU**：总体利用率曲线和 S / P / E 逻辑核心网格，每核单独显示占用曲线
- **内存**：使用曲线 + App / 联动 / 被压缩 / 已缓存 分段条
- **GPU**：使用率曲线 + 架构 / 显存信息

### 进程页
- **应用 / 后台进程** 分组（基于是否拥有窗口，非仅当前焦点，最小化应用也计入）
- **彩色应用图标**（前台/后台进程均可读取）
- 实时显示 **CPU / 内存 / 磁盘**（磁盘为 per-process I/O 速率）
- **点击表头列排序**（首次从大到小，再次点击切换升/降序；默认按 CPU 占用率降序）
- **搜索框**（自绘即时模式文本框：光标移动 / 退格 / 粘贴，Esc 清空）：按显示名称 / 进程名 / PID 过滤
- **固定表头与 Total 行**：列标题与总计行固定在顶部并紧贴排列，只有下面的分组列表滚动
- **滚动条 + 滚轮滚动限位**（折叠分组后不会滚出空白）
- **结束进程**：选中进程后，页面标题旁的**结束进程**按钮变为可用；点击弹出系统原生确认框，先请求正常退出（SIGTERM），超时未退出可强制结束（SIGKILL）
- **深浅色主题**（跟随系统）、**界面语言跟随系统**

### 设置页
- **刷新间隔**用分段选项调整：性能页 0.5 / 1 / 2 / 5 秒，进程列表 1 / 2 / 5 / 10 秒
- **结束进程等待时间**（1 / 2 / 5 / 10 秒）：超过该时间仍未退出才会提示强制结束
- 显示系统主题，可从**外观**里开启或关闭**液态玻璃**，并提供**恢复默认设置**按钮
- 改完立即生效；目前只在本次运行内保留（尚未持久化到磁盘）

### 关于页
- 应用名称、**版本号**（构建期取自最近的 git 标签）与许可协议
- **技术栈**与**运行环境**（macOS 版本、芯片、物理/逻辑核心、内存、GPU）
- 一键用系统默认浏览器打开 **GitHub 项目主页**

## 技术栈

- **C++20**
- **vk_window_lib**（AppKit + Vulkan / MoltenVK）：窗口、输入、矩形、圆角描边、线段、文字与 RGBA 纹理，以及 GPU scissor；着色器在构建期编成 SPIR-V
- **主题配色**使用 Owl Monitor 的浅色和深色配色
- 系统信息采集：`libproc` / `mach` / `IOKit` / `AppKit` / `CoreGraphics`
- **界面内不再使用原生控件**：搜索框与结束进程按钮都由自绘控件层绘制；AppKit 提供窗口控制按钮、原生液态玻璃、文字输入、剪贴板、链接打开与确认弹窗

## 构建（macOS）

```sh
cmake --preset macos
cmake --build --preset macos
./target/owl_monitor
ctest --test-dir build/macos --output-on-failure
```

加 `-DOWL_BUILD_TESTS=OFF` 可只构建应用。`vk_window_lib` 随仓库放在 `deps/vk_window_lib`（连同它精简过的 GLFW Cocoa 源码），单独编成静态库；不再需要并列的渲染库检出，也没有 `third_party/`。加 `-DOWL_BUILD_GPU_TESTS=ON` 可一并构建 GPU 读回冒烟测试。Vulkan 工具链由 Homebrew 提供：

```sh
brew install molten-vk vulkan-headers shaderc
```

`vk_window_lib` 在构建期用 `glslc` 把它的 GLSL 编成 SPIR-V，应用运行期没有着色器编译步骤；配置与构建阶段都不下载任何东西。

快照版本和更新步骤见 [`docs/VENDORED.md`](docs/VENDORED.md)。

完整构建与打包步骤见 [`docs/BUILDING.md`](docs/BUILDING.md)；应用坐标、生命周期、采样和错误约定见 [`docs/API.md`](docs/API.md)。

## 打包（.app / DMG）

```sh
./scripts/package_dmg.sh --app   # 产出 dist/OwlMonitor.app；若 zip 已存在也会同步更新
./scripts/package_dmg.sh         # 产出 dist/OwlMonitor.app 与 dist/OwlMonitor.dmg
```

脚本会组装 `OwlMonitor.app`（Info.plist、由 `icon/*.png` 生成的 `AppIcon.icns`），把 Homebrew 的 `libMoltenVK.dylib` 拷进 `Contents/Frameworks` 并改写可执行文件对它的引用，然后签名并清除 quarantine 属性。如果 `dist/OwlMonitor.zip` 已存在，脚本会用同一个应用包更新归档。应用版本取自最近的 git 标签（`v0.2.3` → `0.2.3`）；无标签时，可执行文件显示 `dev`，应用包元数据使用 `1.0`。未设置 `CODESIGN_IDENTITY` 时自动做 **ad-hoc 签名**，足以让 macOS 给出「仍要打开」而不是报「已损坏」：

```sh
CODESIGN_IDENTITY="Developer ID Application: 你的名字 (TEAMID)" ./scripts/package_dmg.sh
```

## 目录结构

源码树保持单层 `src/`：公开头文件留在 `src/`，实现文件按应用职责拆分。

```
src/
├── main.cpp                     # 应用入口与事件循环
├── input.cpp                    # 窗口事件到输入状态的转换
├── owl_monitor.cpp              # TaskManager 生命周期与帧提交
├── overview.cpp                 # 总览页与图表
├── platform_macos.mm            # AppKit 图标、剪贴板、URL 与确认面板
├── processes.cpp                # 进程表格与进程操作
├── settings.cpp                 # 设置页与关于页
├── ui.cpp                       # 通用控件、布局与图表绘制
├── ui_internal.hpp              # 私有绘制上下文与主题定义
└── system.mm                    # 系统采样与原生 AppKit 接入
tests/
├── test_owl_monitor.cpp         # 纯函数单元测试（矩形、颜色、历史）
├── test_input.cpp               # 输入桥测试（事件翻译、每帧清零）
└── render_smoke.cpp             # GPU 读回冒烟测试（按需开启，OWL_BUILD_GPU_TESTS）
deps/vk_window_lib/              # 随仓库分发的 vk_window_lib 1.1.0 + 精简 GLFW 源码
docs/API.md                      # 应用 API 与行为约定
docs/BUILDING.md                 # 构建、检查与打包说明
docs/VENDORED.md                 # 随仓库快照与更新说明
scripts/package_dmg.sh           # .app / DMG 打包
```

## 代码结构

- **应用代码**：桌面应用和现有测试链接同一份实现，`main.cpp` 提供桌面入口。
- **界面实现**：`ui.cpp` 集中通用控件和图表基础绘制；页面绘制分别放在 `overview.cpp`、`processes.cpp` 与
  `settings.cpp`。`ui_internal.hpp` 仅供这些实现文件使用。
- **vk_window_lib**：随仓库分发的静态库负责窗口、原生输入、文字排版与 Vulkan/MoltenVK 后端。
- **布局**：**没有布局引擎**。`UiLayout::Compute`直接用窗口宽高加固定内边距/间距
  算出侧栏、标题栏与内容区；各页面与控件按同样方式算自己的行、列、卡片与单元格。
- **命名**：类型、自由函数与方法一律帕斯卡；常量 `k` + 帕斯卡；成员变量蛇形加尾下划线；公开结构体字段
  用普通蛇形。
- **资源所有权**：应用入口持有应用对象与窗口，`TaskManager` 持有采样器、页面状态和进程图标纹理。
- **单元测试**：`tests/test_owl_monitor.cpp` 是不建窗口的纯函数测试；`tests/test_input.cpp` 覆盖
  vk_window_lib 事件桥；`tests/render_smoke.cpp` 是加 `-DOWL_BUILD_GPU_TESTS=ON` 才构建的 GPU 读回测试。
- **依赖**：vk_window_lib 随仓库分发并作为静态库构建（zlib 许可，见 `deps/vk_window_lib/LICENSE`）；
  外部工具链只依赖 Homebrew 的 Vulkan 栈。配置与构建阶段都不下载任何东西。

## 渲染架构

应用先处理点击，再准备当前页面。通过库绘制页面前，应用查询文字度量、准备字形并上传新的进程图标。

- **文字**：应用在 `Redraw` 前通过 `CacheText` 准备当前页面的文字。库负责水平对齐，缺少缓存字形时会抛出 `FontUsageError`。
- **绘制**：应用在 `Redraw` 与 `Present` 之间提交绘制调用。库按逻辑点绘制，并通过 `PushScissor` 和 `PopScissor` 裁剪。
- **图标**：AppKit 提供原始图标。库将它们转换为直通 sRGB RGBA8 并上传。应用缓存纹理，直到进程离开采样列表。

## 已知限制

- macOS 上**按进程**读取「网络 / GPU」需要私有框架（`libtop` / `libIOReport`）或 `nettop` 子进程，当前**未实现**；磁盘 / CPU / 内存走公开 API。
- 部分系统 / 守护进程（root、SIP 保护）可能读不到名称与数据，界面显示 **N/A**。
- 结束进程对无权限（`EPERM`）或已退出（`ESRCH`）的进程会失败，界面不产生副作用。
