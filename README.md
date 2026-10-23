# OwlMonitor

A macOS task-manager UI built with **visual_ui** (Vulkan on top of Metal through MoltenVK) and **GLFW**, styled after the Windows 11 Task Manager. It uses visual_ui's immediate-mode primitive and glyph renderer plus a small immediate-mode widget layer, and is fast and fluid. **The interface language follows the macOS system language** (Chinese on zh systems, English otherwise).

> Currently targeting Apple Silicon macOS. Rendering goes through **visual_ui**, whose sources are merged into `src/` and which needs the Vulkan toolchain (MoltenVK + glslc); no Metal shader source is compiled at runtime.

**Performance page** (Overview):

![Performance](P1.png)

**Processes page**:

![Processes](P2.png)

## Motivation

The built-in macOS **Activity Monitor** cannot distinguish between **foreground and background apps** (all processes are listed together), and per-process CPU / memory / disk usage is shown as **raw numbers only**, making it hard to see at a glance which app is consuming resources.

OwlMonitor draws inspiration from the Windows 11 Task Manager: it groups processes into **Apps / Background processes** and presents each process's resource usage with **colored icons + color bars / curves**, making resource consumption clear at a glance.

## Features

### Top navigation
- **Horizontal top navbar** with **Performance** / **Processes** / **Settings** / **About** pages
- Selected item is a **white rounded rect** with a **smooth sliding animation**
- Borderless window: **transparent title bar + native traffic lights** (close / minimize / zoom)
- Drag the window by the **top bar**

### Performance page
- **CPU**: S / P / E logical-core grid (Apple's official naming) with a per-core usage sparkline
- **Memory**: usage curve + App / Wired / Compressed / Cached segments
- **GPU**: usage curve + architecture / memory info

### Processes page
- **Apps / Background processes** grouping (by window ownership, not just focus; minimized apps included)
- **Colored app icons** for both foreground and background processes
- Real-time **CPU / Memory / Disk** (disk shown as per-process I/O rate)
- **Click column headers to sort** (descending first, toggling asc/desc on re-click; defaults to CPU usage descending)
- **Search box** (self-drawn immediate-mode text field: caret, ←/→/Home/End, ⌘V, Esc clears) to filter by process name / publisher / PID
- **Pinned header and Total row**: the column header and the summary row stay fixed at the top and touch each other; only the groups below scroll
- **Scrollbar + mouse-wheel clamping** (no blank space after collapsing groups)
- **End process**: selecting a row enables a **self-drawn button** in the top bar; it shows a native confirmation sheet, first requests a graceful exit (SIGTERM), then offers a force end (SIGKILL) if it doesn't exit in time
- **Dark / light theme** (follows system) and **interface language follows system**

### Settings page
- **Refresh intervals** as segmented options: performance page 0.5 / 1 / 2 / 5 s, process list 1 / 2 / 5 / 10 s
- **End-process wait time** (1 / 2 / 5 / 10 s) before the force-quit offer kicks in
- Shows the active theme (follows the system) and offers **Reset to defaults**
- Values apply immediately; they are kept for the current session only (not persisted yet)

### About page
- Application name, **version** (taken from the latest git tag at build time) and license
- **Tech stack** and **runtime environment** (macOS version, chip, physical/logical cores, memory, GPU)
- A button that opens the **GitHub project page** in the default browser

## Tech stack

- **C++20**
- **visual_ui** (Vulkan on MoltenVK): immediate-mode rects, rounded outlines, shadows, lines, text, RGBA images and GPU scissor; shaders are compiled to SPIR-V at build time
- **GLFW** (`GLFW_NO_API`, used purely for windowing/input; visual_ui attaches its own `CAMetalLayer`)
- System sampling: `libproc` / `mach` / `IOKit` / `AppKit` / `CoreGraphics`
- **No native widgets in the UI**: the search box and the end-process button are drawn by the custom immediate-mode widget layer; AppKit is used only for the window itself (traffic lights) and the confirmation sheet

## Build (macOS)

```sh
cmake --preset macos
cmake --build --preset macos
./target/owl_monitor
ctest --test-dir build/macos --output-on-failure
```

Pass `-DOWL_BUILD_TESTS=OFF` to configure the app without the unit tests. The `visual_ui` sources are merged into the same `src/` directory as the app and built as a static library; there is no separate `Visual_UI` checkout and no `third_party/` tree. Pass `-DOWL_BUILD_VISUAL_UI_TESTS=ON` to also build visual_ui's GPU/pixel tests. The Vulkan toolchain comes from Homebrew:

```sh
brew install molten-vk vulkan-headers shaderc
```

`visual_ui` extracts its GLSL from `src/visual_ui_shaders.h` and compiles it to SPIR-V at build time with `glslc`, so the app has no runtime shader compilation. GLFW is the copy in `deps/glfw` (3.4), built in-tree; configuring and building the project does not download anything.

The merged snapshot and what was renamed during the merge are recorded in [`docs/visual_ui/VENDORED.md`](docs/visual_ui/VENDORED.md). Updating visual_ui means replacing its files in `src/` (and `tests/visual_ui/` / `docs/visual_ui/` when relevant).

## Package (.app / DMG)

```sh
./scripts/package_dmg.sh --app   # dist/OwlMonitor.app only
./scripts/package_dmg.sh         # dist/OwlMonitor.app + dist/OwlMonitor.dmg
```

The script assembles `OwlMonitor.app` (Info.plist, `AppIcon.icns` generated from `icon/*.png`), copies the Homebrew `libMoltenVK.dylib` into `Contents/Frameworks` and rewrites the executable's reference to it, then signs the bundle and clears the quarantine attribute. Version numbers come from the latest git tag (`v0.2.3` → `0.2.3`), the same source the About page uses. Without `CODESIGN_IDENTITY` it applies an **ad-hoc signature**, which is enough for macOS to offer *Open Anyway* instead of reporting a damaged app:

```sh
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" ./scripts/package_dmg.sh
```

## Directory structure

The source tree stays flat: one `src/`, a public umbrella header, an internal umbrella header, and a
small set of headers + implementation units grouped by layer.

```
src/                              # the only project src/ tree
├── main.cpp                     # entry point & main loop
├── owl_monitor.hpp              # public app header (types, window, renderer, task manager)
├── owl_monitor_internal.hpp     # internal umbrella
├── core.hpp                     # Color / Point / Rect / easing / history
├── cf_ref.hpp                   # CoreFoundation RAII, used by the .mm units
│
├── system.hpp                   # system-layer declarations
├── process_control.cpp          # kill(2) wrappers
├── sampler.cpp                  # overall / per-core / per-process sampling
├── apps.mm                      # app queries + icon cache
├── environment.mm               # language / OS version / appearance
│
├── platform.hpp                 # window + input declarations
├── window.cpp                   # GLFW window lifecycle + native chrome
├── input.cpp                    # pointer / keyboard / scroll state
├── cocoa_native.hpp             # native window + confirmation sheet declarations
├── cocoa_window.mm              # NSWindow chrome, drag, IME anchor
├── confirm_sheet.mm             # native confirmation sheet
│
├── renderer.hpp / renderer.cpp  # visual_ui front end (points→pixels, text, scissor, icons)
│
├── task_manager.hpp             # UI state machine
├── task_manager_update.cpp      # cross-frame update + process actions
├── task_manager_draw.cpp        # frame composition + navbar/search/end button
├── chrome_layout.cpp            # UiLayout::Compute
├── ui.hpp                       # metrics / theme / drawing / widgets / charts declarations
├── widgets.cpp                  # immediate-mode widgets
├── charts.cpp                   # chart drawing
├── theme.cpp                    # dark/light palette
├── draw_util.cpp                # text-in-rect / formatting helpers
├── pages.hpp                    # the four page-panel declarations
├── overview_page.cpp            # Overview page
├── processes_page.cpp           # Processes page
├── settings_page.cpp            # Settings page
├── about_page.cpp               # About page
│
│   # visual_ui (merged rendering library, Vulkan/MoltenVK)
├── visual_ui.hpp / visual_ui_internal.hpp
├── color.hpp / color_palette.hpp
├── context.hpp / context_internal.hpp / context*.cpp   # device / swapchain / frame / texture
├── font.hpp / font.cpp
├── platform_glue.hpp / platform_glue.cpp
├── renderer_internal.hpp / vu_renderer.cpp
├── visual_ui_shaders.h
├── mouse_passthrough.hpp / visual_ui_example.cpp       # example, not part of the app build
tests/
├── test_owl_monitor.cpp         # pure unit tests (rect, color, easing, history)
└── visual_ui/                   # visual_ui GPU/pixel tests (opt-in)
cmake/                           # shader extraction / SPIR-V embedding scripts
deps/glfw/                       # GLFW 3.4 source
docs/visual_ui/                  # merged visual_ui docs + VENDORED.md
```

## Code structure

- **Public / internal headers**: `owl_monitor.hpp` is the app-level entry; `owl_monitor_internal.hpp`
  collects the headers only implementation units need, mirroring visual_ui's `visual_ui.hpp` and
  `visual_ui_internal.hpp`.
- **Implementation units**: one responsibility per file, following visual_ui's granularity: system layer
  (`process_control.cpp`, `sampler.cpp`, `apps.mm`, `environment.mm`), platform layer (`window.cpp`,
  `input.cpp`, `cocoa_window.mm`, `confirm_sheet.mm`), render front end (`renderer.cpp`), task manager
  (`task_manager_update.cpp`, `task_manager_draw.cpp`, `chrome_layout.cpp`), UI (`widgets.cpp`,
  `charts.cpp`, `theme.cpp`, `draw_util.cpp`), pages (`overview_page.cpp`, `processes_page.cpp`,
  `settings_page.cpp`, `about_page.cpp`) and `main.cpp` — 21 app units in total.
- **App headers** stay grouped by layer (`core.hpp`, `system.hpp`, `platform.hpp`, `cocoa_native.hpp`,
  `ui.hpp`) plus the per-panel `pages.hpp`, `task_manager.hpp`, `renderer.hpp` and `cf_ref.hpp`.
  Owl's `Color` stays in `core.hpp` instead of a separate `color.hpp`, because visual_ui already owns
  `src/color.hpp` (`vu::Color`). `cocoa_native.hpp` deliberately does **not** include `core.hpp`, so
  AppKit's global `Point`/`Rect` cannot clash with the project's types.
- **visual_ui**: its eight implementation units (`context*.cpp`, `platform_glue.cpp`, `font.cpp`,
  `vu_renderer.cpp`) and headers live in the same `src/` and are built as the separate `visual_ui`
  static library. `src/renderer.cpp` is the app's thin front end; `src/vu_renderer.cpp` is visual_ui's
  own renderer. `src/visual_ui_example.cpp` is the upstream example and is not built by the app.
- **Layout**: there is **no layout engine**. `UiLayout::Compute` (in `chrome_layout.cpp`) computes the
  navbar, content and device-list rectangles directly from the window width/height plus fixed paddings
  and gaps; the pages and widgets do the same for their rows, columns, cards and cells.
- **Naming**: types, free functions and methods are PascalCase; constants are `k` + PascalCase; member
  variables are snake_case with a trailing underscore; public struct fields stay plain snake_case.
- **RAII**: constructors acquire and destructors release. `platform::Window` owns GLFW and the
  `CocoaWindow`; `CocoaWindow` owns the IME view; `Renderer` owns the visual_ui renderer and the icon
  textures; `TaskManager` owns the sampler and page state. There is no global window pointer, no `Init`/`Shutdown`
  pair, and no manual `new`/`delete`.
- **Unit tests**: `tests/test_owl_monitor.cpp` is the pure, headless app test; `tests/visual_ui/` holds
  visual_ui's GPU/pixel tests and is built only with `-DOWL_BUILD_VISUAL_UI_TESTS=ON`.
- **Dependencies**: visual_ui is merged into `src/` and built as a static library; GLFW comes from
  `deps/glfw`. Apart from the Homebrew Vulkan toolchain, the build tree is self-contained.

## Rendering architecture

visual_ui is an **immediate-mode primitive renderer**: every rect, rounded outline, shadow, line, glyph
quad and image quad is recorded straight into the current frame, in physical pixels; there is no retained scene graph
and no per-frame primitive collection. This project keeps laying out in **points** (the macOS window
coordinate space) and has a thin front end in `src/renderer.*` that provides the pieces the UI
needs on top of that API:

- **Points → pixels**: every rect, radius, thickness and font size is multiplied by
  `drawable_pixels / window_points` (2 on Retina), so UI code stays in points while glyphs are rasterized
  at the native pixel size.
- **Text**: `DrawText` pre-caches each string through `FontRenderer::CacheText` before drawing it, and
  `GetTextWidth` / `GetTextMetrics` expose visual_ui's metrics back in points.
- **Clipping and icons**: `SetScissor` forwards the UI's point-space rect to visual_ui's dynamic
  `vkCmdSetScissor`, so primitives, text and images are all clipped exactly by the GPU; app icons
  are uploaded once as RGBA8 textures and drawn as textured quads.

The UI layer keeps its structure (widgets, charts, pages): it hit-tests while drawing,
keeps only persistent state, and never touches Vulkan.

## Known limitations

- Per-process **network / GPU** stats on macOS require private frameworks (`libtop` / `libIOReport`) or the `nettop` subprocess; currently **not implemented**. Disk / CPU / memory use public APIs.
- Some system / daemon processes (root, SIP-protected) may hide names and data, shown as **N/A**.
- Ending a process may fail for ones without permission (`EPERM`) or already gone (`ESRCH`); the UI handles this without side effects.

---

# OwlMonitor

一款基于 **visual_ui**（Vulkan / MoltenVK）与 **GLFW** 构建的 macOS 任务管理器界面。图元与文字由 visual_ui 的即时模式渲染器绘制，界面层保留自研的即时模式控件层，整体仿 Windows 11 任务管理器风格，性能出色、交互流畅。**界面语言自动跟随 macOS 系统语言**（中文系统显示中文，英文系统显示英文）。

> 面向 Apple 芯片 macOS。渲染走 **visual_ui**，它的源码已并入 `src/`；需要 Vulkan 工具链（MoltenVK + glslc），运行期不再编译 Metal 着色器。

**性能页**（概览）：

![性能页](P1.png)

**进程页**：

![进程页](P2.png)

## 项目动机

macOS 官方「活动监视器」**无法区分前后台应用**（所有进程混在一起），进程的 CPU / 内存 / 磁盘等资源占用**只有数字**，缺乏直观的图形化展示，很难一眼看出「哪个应用在吃资源」。

OwlMonitor 借鉴 Windows 11 任务管理器的体验，把进程按 **应用 / 后台进程** 分组，并用 **彩色图标 + 色块 / 曲线** 直观呈现每个进程的资源占用，让资源消耗一目了然。

## 特性

### 顶部导航
- **横向顶部导航栏**：性能 / 进程 / 设置 / 关于 四个页面
- 选中项为**白色圆角矩形**，切换页面带**平滑滑动动画**
- 无边框窗口：**透明标题栏 + 保留原生红绿灯**（关闭 / 最小化 / 缩放）
- 可在**顶部栏按住拖动窗口**

### 性能页
- **CPU**：S / P / E 逻辑核心网格（Apple 官方核心命名），每核带滚动占用曲线
- **内存**：使用曲线 + App / 联动 / 被压缩 / 已缓存 分段条
- **GPU**：使用率曲线 + 架构 / 显存信息

### 进程页
- **应用 / 后台进程** 分组（基于是否拥有窗口，非仅当前焦点，最小化应用也计入）
- **彩色应用图标**（前台/后台进程均可读取）
- 实时显示 **CPU / 内存 / 磁盘**（磁盘为 per-process I/O 速率）
- **点击表头列排序**（首次从大到小，再次点击切换升/降序；默认按 CPU 占用率降序）
- **搜索框**（自绘即时模式文本框：光标移动 / 退格 / 粘贴，Esc 清空）：按进程名 / 发布者 / PID 过滤
- **固定表头与 Total 行**：列标题与总计行固定在顶部并紧贴排列，只有下面的分组列表滚动
- **滚动条 + 滚轮滚动限位**（折叠分组后不会滚出空白）
- **结束进程**：选中进程后顶部栏的**自绘按钮**变为可用；点击弹出系统原生确认框，先请求正常退出（SIGTERM），超时未退出可强制结束（SIGKILL）
- **深浅色主题**（跟随系统）、**界面语言跟随系统**

### 设置页
- **刷新间隔**用分段选项调整：性能页 0.5 / 1 / 2 / 5 秒，进程列表 1 / 2 / 5 / 10 秒
- **结束进程等待时间**（1 / 2 / 5 / 10 秒）：超过该时间仍未退出才会提示强制结束
- 显示当前主题（跟随系统），并提供**恢复默认设置**按钮
- 改完立即生效；目前只在本次运行内保留（尚未持久化到磁盘）

### 关于页
- 应用名称、**版本号**（构建期取自最近的 git 标签）与许可协议
- **技术栈**与**运行环境**（macOS 版本、芯片、物理/逻辑核心、内存、GPU）
- 一键用系统默认浏览器打开 **GitHub 项目主页**

## 技术栈

- **C++20**
- **visual_ui**（Vulkan / MoltenVK）：即时模式矩形、圆角描边、阴影、线段、文字、RGBA 图像与 GPU scissor；着色器在构建期编成 SPIR-V
- **GLFW**（`GLFW_NO_API`，只用于窗口与输入；visual_ui 自行挂载 `CAMetalLayer`）
- 系统信息采集：`libproc` / `mach` / `IOKit` / `AppKit` / `CoreGraphics`
- **界面内不再使用原生控件**：搜索框与结束进程按钮都由自绘控件层绘制；AppKit 只负责窗口（红绿灯）与确认弹窗

## 构建（macOS）

```sh
cmake --preset macos
cmake --build --preset macos
./target/owl_monitor
ctest --test-dir build/macos --output-on-failure
```

加 `-DOWL_BUILD_TESTS=OFF` 可只构建应用。visual_ui 的源码已并入应用同一个 `src/`，单独编成静态库；不再需要并列的 `../Visual_UI`，也没有 `third_party/`。加 `-DOWL_BUILD_VISUAL_UI_TESTS=ON` 可一并构建 visual_ui 的 GPU/像素测试。Vulkan 工具链由 Homebrew 提供：

```sh
brew install molten-vk vulkan-headers shaderc
```

`visual_ui` 在构建期用 `glslc` 把它 `src/visual_ui_shaders.h` 里的 GLSL 编成 SPIR-V，应用运行期没有着色器编译步骤。GLFW 取自 `deps/glfw`（3.4）并在工程内构建，配置与构建阶段都不再下载任何东西。

合并进来的快照与合并时改名的文件记录在 [`docs/visual_ui/VENDORED.md`](docs/visual_ui/VENDORED.md)。更新 visual_ui 就是替换 `src/` 里的对应文件（必要时同步 `tests/visual_ui/` 与 `docs/visual_ui/`）。

## 打包（.app / DMG）

```sh
./scripts/package_dmg.sh --app   # 只产出 dist/OwlMonitor.app
./scripts/package_dmg.sh         # 产出 dist/OwlMonitor.app 与 dist/OwlMonitor.dmg
```

脚本会组装 `OwlMonitor.app`（Info.plist、由 `icon/*.png` 生成的 `AppIcon.icns`），把 Homebrew 的 `libMoltenVK.dylib` 拷进 `Contents/Frameworks` 并改写可执行文件对它的引用，然后签名并清除 quarantine 属性。版本号取自最近的 git 标签（`v0.2.3` → `0.2.3`，与关于页显示的一致）。未设置 `CODESIGN_IDENTITY` 时自动做 **ad-hoc 签名**，足以让 macOS 给出「仍要打开」而不是报「已损坏」：

```sh
CODESIGN_IDENTITY="Developer ID Application: 你的名字 (TEAMID)" ./scripts/package_dmg.sh
```

## 目录结构

源码树保持单层 `src/`：一个公开头、一个内部头；实现按职责拆分（仿 visual_ui），头文件按层合并。

```
src/                              # 唯一的项目源码树（GLFW 自己的 src/ 在 deps/glfw 内）
├── main.cpp                     # 程序入口与主循环
├── owl_monitor.hpp              # 应用层公开头（值类型、窗口、渲染前端、任务管理器）
├── owl_monitor_internal.hpp     # 内部头
├── core.hpp                     # 颜色 / 点 / 矩形 / 缓动 / 历史缓冲
├── cf_ref.hpp                   # CoreFoundation RAII，供 .mm 单元使用
│
├── system.hpp                   # 系统层声明
├── process_control.cpp          # kill(2) 封装
├── sampler.cpp                  # 总体 / 每核 / 每进程采样
├── apps.mm                      # 应用查询与图标缓存
├── environment.mm               # 语言 / 系统版本 / 外观
│
├── platform.hpp                 # 窗口与输入声明
├── window.cpp                   # GLFW 窗口生命周期 + 原生窗口
├── input.cpp                    # 指针 / 键盘 / 滚轮状态
├── cocoa_native.hpp             # 原生窗口与确认 sheet 声明
├── cocoa_window.mm              # NSWindow 标题栏 / 拖动 / 输入法锚点
├── confirm_sheet.mm             # 原生确认 sheet
│
├── renderer.hpp / renderer.cpp  # visual_ui 前端（点→像素、文字、scissor、图标）
│
├── task_manager.hpp             # UI 状态机
├── task_manager_update.cpp      # 跨帧更新与进程动作
├── task_manager_draw.cpp        # 整帧组合 + 导航栏/搜索框/结束按钮
├── chrome_layout.cpp            # UiLayout::Compute
├── ui.hpp                       # 尺寸常量 / 主题 / 绘制 / 控件 / 图表声明
├── widgets.cpp                  # 即时模式控件
├── charts.cpp                   # 图表绘制
├── theme.cpp                    # 深/浅色调色板
├── draw_util.cpp                # 矩形内文字 / 格式化工具
├── pages.hpp                    # 四个页面面板声明
├── overview_page.cpp            # 性能页
├── processes_page.cpp           # 进程页
├── settings_page.cpp            # 设置页
├── about_page.cpp               # 关于页
│
│   # visual_ui（并入的渲染库，Vulkan / MoltenVK）
├── visual_ui.hpp / visual_ui_internal.hpp
├── color.hpp / color_palette.hpp
├── context.hpp / context_internal.hpp / context*.cpp   # 设备 / 交换链 / 帧 / 纹理
├── font.hpp / font.cpp
├── platform_glue.hpp / platform_glue.cpp
├── renderer_internal.hpp / vu_renderer.cpp
├── visual_ui_shaders.h
├── mouse_passthrough.hpp / visual_ui_example.cpp       # 示例，不参与应用构建
tests/
├── test_owl_monitor.cpp         # 纯函数单元测试（矩形、颜色、缓动、历史）
└── visual_ui/                   # visual_ui 的 GPU/像素测试（按需开启）
cmake/                           # 着色器提取 / SPIR-V 嵌入脚本
deps/glfw/                       # GLFW 3.4 源码
docs/visual_ui/                  # 并入的 visual_ui 文档 + VENDORED.md
```

## 代码结构

- **公开 / 内部头**：`owl_monitor.hpp` 是应用层入口；`owl_monitor_internal.hpp` 收拢只有实现单元需要的
  头文件，对应 visual_ui 的 `visual_ui.hpp` / `visual_ui_internal.hpp`。
- **实现单元**：一个职责一个文件，粒度对齐 visual_ui：系统层（`process_control.cpp`、`sampler.cpp`、
  `apps.mm`、`environment.mm`）、平台层（`window.cpp`、`input.cpp`、`cocoa_window.mm`、
  `confirm_sheet.mm`）、渲染前端（`renderer.cpp`）、任务管理器（`task_manager_update.cpp`、
  `task_manager_draw.cpp`、`chrome_layout.cpp`）、UI（`widgets.cpp`、`charts.cpp`、`theme.cpp`、
  `draw_util.cpp`）、页面（`overview_page.cpp`、`processes_page.cpp`、`settings_page.cpp`、
  `about_page.cpp`）与 `main.cpp`，共 21 个应用实现单元。
- **应用头文件**按层合并：`core.hpp`、`system.hpp`、`platform.hpp`、`cocoa_native.hpp`、`ui.hpp`，
  加上 `pages.hpp`、`task_manager.hpp`、`renderer.hpp` 与 `cf_ref.hpp`。Owl 的 `Color` 留在 `core.hpp`
  而不是单独的 `color.hpp`，因为 visual_ui 已经占用 `src/color.hpp`（`vu::Color`）。
  `cocoa_native.hpp` 刻意**不**包含 `core.hpp`，避免 AppKit 的全局 `Point`/`Rect` 与项目类型冲突。
- **visual_ui**：8 个实现单元（`context*.cpp`、`platform_glue.cpp`、`font.cpp`、`vu_renderer.cpp`）与
  头文件同样在 `src/` 里，单独编成 `visual_ui` 静态库。`src/renderer.cpp` 是应用侧薄前端；
  `src/vu_renderer.cpp` 是 visual_ui 自己的渲染器；`src/visual_ui_example.cpp` 是上游示例，不参与应用构建。
- **布局**：**没有布局引擎**。`UiLayout::Compute`（在 `chrome_layout.cpp`）直接用窗口宽高加固定内边距/间距
  算出导航栏、内容区与设备列表矩形；页面与控件也按同样方式算自己的行、列、卡片与单元格。
- **命名**：类型、自由函数与方法一律帕斯卡；常量 `k` + 帕斯卡；成员变量蛇形加尾下划线；公开结构体字段
  用普通蛇形。
- **RAII**：构造获取、析构释放。`platform::Window` 拥有 GLFW 与 `CocoaWindow`；`CocoaWindow` 拥有 IME
  视图；`Renderer` 拥有 visual_ui 渲染器与图标纹理；`TaskManager` 拥有采样器与页面状态。没有全局窗口指针、没有 `Init`/`Shutdown` 对、也没有
  手写 `new`/`delete`。
- **单元测试**：`tests/test_owl_monitor.cpp` 是不建窗口的纯函数测试；`tests/visual_ui/` 是 visual_ui 的
  GPU/像素测试，只有加 `-DOWL_BUILD_VISUAL_UI_TESTS=ON` 才构建。
- **依赖**：visual_ui 已并入 `src/`，作为静态库一起构建；GLFW 取自 `deps/glfw`。除 Homebrew 的 Vulkan
  工具链外，工程源码树是自包含的。

## 渲染架构

visual_ui 是**即时模式图元渲染器**：每个矩形、圆角描边、阴影、线段、字形四边形与图像四边形都直接录进当前帧，坐标是
帧缓冲的物理像素；没有保留式场景树，也没有逐帧收集图元的中间层。本工程仍以**点**（macOS 窗口坐标）做布局，
由 `src/renderer.*` 这层薄前端补上 UI 需要的三件事：

- **点 → 像素**：矩形、圆角、线宽与字号都乘 `drawable_pixels / window_points`（Retina 上为 2），界面代码
  保持点坐标，字形按原生像素尺寸光栅化。
- **文字**：`DrawText` 先经 `FontRenderer::CacheText` 预缓存每句话的字形再绘制；`GetTextWidth` /
  `GetTextMetrics` 把 visual_ui 的度量换回点。
- **裁剪与图标**：`SetScissor` 把 UI 的点坐标矩形直接交给 visual_ui 的动态 `vkCmdSetScissor`，图元、文字与
  图像都由 GPU 精确裁剪；应用图标上传成 RGBA8 纹理后按纹理四边形绘制。

界面层的结构保持不变（控件、图表、页面）：绘制时就地判定悬停/点击，只保存跨帧状态，完全不碰 Vulkan。

## 已知限制

- macOS 上**按进程**读取「网络 / GPU」需要私有框架（`libtop` / `libIOReport`）或 `nettop` 子进程，当前**未实现**；磁盘 / CPU / 内存走公开 API。
- 部分系统 / 守护进程（root、SIP 保护）可能读不到名称与数据，界面显示 **N/A**。
- 结束进程对无权限（`EPERM`）或已退出（`ESRCH`）的进程会失败，界面不产生副作用。
