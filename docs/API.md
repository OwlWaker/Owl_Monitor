# OwlMonitor Application API

[English](#owlmonitor-application-api) · [简体中文](#简体中文)

This document defines the application-facing interfaces and behavior in `src/`. It is the source of truth for the app's coordinate use, object lifetime, sampling results, and error handling. OwlMonitor does not currently publish an installable C++ package; these declarations are used by the desktop executable and the in-tree tests. For the vendored drawing library's complete public API, see [`vk_window_lib` API](../deps/vk_window_lib/docs/API.md).

## Interfaces

| Header | Purpose |
| --- | --- |
| [`src/owl_monitor.hpp`](../src/owl_monitor.hpp) | Application state and `TaskManager`, window-event translation, drawing helpers, and process table and termination interfaces |
| [`src/system.hpp`](../src/system.hpp) | macOS system and process sampling, native icons, clipboard, links, and confirmation sheets |

`TaskManager` borrows the `vk_window_lib::Window&` passed to its constructor. The window must remain alive for the entire lifetime of the manager. `TaskManager` is non-copyable. The normal order is to create the application and window, create the manager, deliver resize and input updates, draw frames, then destroy the manager before the window.

The event loop calls `Application::PollEvents`, drains `Window::PollEvent` into `TaskManager::HandleEvent` in queue order, then calls `Update` and `DrawFrame`. Handle `CloseRequested` in the loop. Call `Resize` at startup, and call `Resize`, `RequestFullRedraw`, and `DrawFrame` from the native live-resize callback. See [`src/main.cpp`](../src/main.cpp).

## Coordinates and values

| Value | Contract |
| --- | --- |
| `Color` | Alias of `vk_window_lib::Color`; RGB uses unpremultiplied sRGB values and alpha is opacity. |
| `RectF` | Alias of `vk_window_lib::Rect`; UI rectangles are in logical points with a top-left origin, positive X right and positive Y down. |
| `WindowEvent::position` | Pointer position in logical points relative to the window content area. |
| `UiLayout::Compute(w, h)` | Takes logical point dimensions. |
| `History::kHist` | Maximum number of stored samples per history series (60). |
| `History::Sample::time` | Monotonic seconds from `SampleClockSeconds()`, including time spent asleep. The performance charts share the time range of the retained performance samples. |
| `ScrollDelta(event)` | Vertical scroll distance for one event. Precise events supply logical points, and wheel steps are scaled for the UI. |
| `now`, `NextDeadline()` | Clock seconds on the same time base as `vk_window_lib::Application::Now()`. |

Do not multiply UI coordinates by the display scale. The window library converts logical points to framebuffer pixels. See [`vk_window_lib` coordinates](../deps/vk_window_lib/docs/API.md#coordinates-and-colors) for the library-level details.

## Frame and input lifecycle

`TaskManager::Resize` recalculates layout and the draggable titlebar area when the logical window size changes. It returns `true` when the layout changed and `false` for an unchanged or non-positive size.

`TaskManager::HandleEvent(event)` updates hover, page, focus, scroll, and search state in event order. A left press uses its event coordinates. An `EditAction::InsertText` carries UTF-8 text. Enter, Escape, or window focus loss ends editing. Clicking the search box can start editing again later in the same poll round.

`TaskManager::Update(now)` runs due sampling, caret blink, and process-exit checks. `NextDeadline()` returns the earliest scheduled time. Pass the positive difference between that value and `Application::Now()` to `Application::WaitEvents`. Use a shorter timeout for a pending presentation in a visible window.

The first update with a visible Processes page refreshes the process list immediately. While another page is selected or the window is hidden or minimized, detailed process sampling runs at five times the configured interval. A failed enumeration preserves the last process snapshot.

`TaskManager::DrawFrame()` prepares textures and glyphs while the window is idle, then submits the visible content that intersects the accumulated redraw region. `Window::RedrawRegion` clips drawing to that region. It falls back to `Window::Redraw` when the partial frame cannot start. The first frame, changes to canvas size or appearance, and presentation retries use a full redraw. It returns `true` when the canvas is up to date, including when a clean canvas needs no submission. It returns `false` when the window cannot present or has no valid layout, or when presentation needs another attempt.

`TaskManager::RequestFullRedraw` marks the whole window for the next draw. `HandleEvent` does this for native refresh, framebuffer resize, content scale change, restore, and maximize or unmaximize events. `Resize` does it when the layout changes.

## System sampling

`Sampler` is stateful and non-copyable. Its previous CPU and disk counters are used to calculate rates, so keep one sampler alive across consecutive samples. Sample methods should run serially on the main thread with the rest of the UI and native window operations.

| Method | Output and result |
| --- | --- |
| `SampleOverview(out)` | Updates memory, system disk throughput, disk capacity, and the count of positive PIDs returned by process enumeration where system queries succeed. Returns `void`. |
| `SampleCores(out)` | Writes per-logical-core utilization percentages. Returns `false` if the macOS CPU query fails. |
| `SampleProcs(out)` | Writes process identity, resident memory, CPU percentage, disk I/O rate, and app/window classification. Returns `false` if the process list cannot be read. |
| `SampleCpuInfo(out)` | Writes CPU model, core counts, and cache sizes when corresponding system properties are available. Returns `void`. Unavailable properties may leave default or previous values. |
| `SampleGpuInfo(out)` | Writes GPU name, architecture, core count, and memory when available. Returns `void`. Some reported values are estimates or unavailable. |
| `SampleGpuUtilization()` | Returns a system-wide GPU utilization percentage from macOS IOKit performance statistics when available; a negative value means unavailable. |

If `SampleCores` or `SampleProcs` returns `false`, callers must not treat its output as a fresh reading. `SampleOverview`, `SampleCpuInfo`, and `SampleGpuInfo` fill available fields on a best-effort basis. If an individual system query fails, affected fields can remain zero, default, or unchanged from the previous call. CPU and disk rates need a previous sample and may be zero on the first call. Process names, process metrics, GPU details, and app classification can be unavailable because macOS restricts access to some processes and system counters.

`ProcInfo::identity` combines the PID with the process start time. It is invalid when macOS does not provide the start time, and process actions are disabled for such rows. `ProcInfo::cpu_percent` is the process's measured CPU time rate, so multi-core work can exceed 100%. `disk_read_bs` and `disk_write_bs` are bytes per second. `mem_bytes` is resident memory, not the process's total virtual memory. PIDs can be reused after exit; process identity checks prevent confirmation delays from silently switching the target to a different process.

## Resources and native callbacks

`vk_window_lib::Texture` is an owning value handle. `TaskManager` owns its process icon textures and releases them when entries are erased or when the manager is destroyed. Do not keep references to entries in `TaskManager`'s private icon map.

`ConfirmSheet` is asynchronous. The caller must keep the callback's `user` object alive until the completion callback runs. `TaskManager` meets this requirement by living through the confirmation flow. `ErrorSheet` presents a native error message without a completion callback. `LoadAppIcon` returns an owning texture handle; clipboard text and process display names are returned as owning `std::string` values.

## Errors

Errors from `vk_window_lib` drawing and cache operations can propagate out of `TaskManager::DrawFrame`. A drawing failure after frame start cancels the active drawing before the error is rethrown. The application entry point catches `std::exception`, writes a startup/runtime error to standard error, and returns a non-zero exit code.

Text glyphs must be explicitly prepared before drawing. OwlMonitor collects the visible strings and calls `Window::CacheText` before `Redraw` or `RedrawRegion`. A missing glyph is an API error (`vk_window_lib::FontUsageError`); `DrawText` must not rasterize, cache automatically, or draw a fallback glyph. Prepare each full string at the size that will be drawn. See [`vk_window_lib` text and glyph cache](../deps/vk_window_lib/docs/API.md#text-and-glyph-cache).

Process termination is only attempted after explicit confirmation. Before sending a signal, the app checks that the PID still has the sampled start time. It first requests `SIGTERM`, then offers a second confirmation before `SIGKILL` if that same process remains alive after the selected wait interval. The End process button is disabled throughout this flow. If the flow clears a selection, it clears only the targeted process. Failed signal requests are shown in a native error sheet; a failed request does not imply the process was ended. macOS does not provide an atomic signal-by-process-identity operation here, so the identity check cannot remove the tiny race between checking and sending the signal.

---

## 简体中文

[English](#owlmonitor-application-api) · [简体中文](#简体中文)

本文定义 `src/` 中面向应用的接口和行为，是应用坐标、对象生命周期、采样结果与错误处理的规范来源。OwlMonitor 目前没有发布可安装的 C++ 包；这些声明供桌面程序和仓库内测试使用。随仓库提供的绘图库完整公开 API 见 [`vk_window_lib` API 文档](../deps/vk_window_lib/docs/API.md)。

## 接口

| 头文件 | 用途 |
| --- | --- |
| [`src/owl_monitor.hpp`](../src/owl_monitor.hpp) | 应用状态和 `TaskManager`、窗口事件转换、绘制辅助函数、进程表和结束进程接口 |
| [`src/system.hpp`](../src/system.hpp) | macOS 系统与进程采样、原生图标、剪贴板、链接和确认面板 |

`TaskManager` 借用构造时传入的 `vk_window_lib::Window&`。管理器的整个生命周期内，窗口都必须保持有效。`TaskManager` 不可复制。通常应先创建 application 和 window，再创建 manager，随后传递尺寸变化和输入、绘制帧，最后先销毁 manager，再销毁 window。

事件循环调用 `Application::PollEvents`，按队列顺序将 `Window::PollEvent` 取出的事件交给 `TaskManager::HandleEvent`，再调用 `Update` 和 `DrawFrame`。在事件循环中处理 `CloseRequested`。启动时调用 `Resize`，并在原生实时缩放回调中调用 `Resize`、`RequestFullRedraw` 和 `DrawFrame`。见 [`src/main.cpp`](../src/main.cpp)。

## 坐标和值

| 值 | 约定 |
| --- | --- |
| `Color` | `vk_window_lib::Color` 的别名；RGB 使用未预乘的 sRGB 值，alpha 表示不透明度。 |
| `RectF` | `vk_window_lib::Rect` 的别名；UI 矩形使用逻辑点，原点在左上，X 向右、Y 向下。 |
| `WindowEvent::position` | 相对窗口内容区域的逻辑点指针坐标。 |
| `UiLayout::Compute(w, h)` | 参数为逻辑点尺寸。 |
| `History::kHist` | 每条历史曲线最多保存的采样数（60）。 |
| `History::Sample::time` | 来自 `SampleClockSeconds()` 的单调时钟秒数，包含休眠时间。性能曲线共用保留样本覆盖的时间范围。 |
| `ScrollDelta(event)` | 单个事件的垂直滚动距离。精确滚动使用事件提供的逻辑点，滚轮步长会按 UI 比例换算。 |
| `now`、`NextDeadline()` | 时钟秒数，使用与 `vk_window_lib::Application::Now()` 相同的时间基准。 |

不要自行把 UI 坐标乘以显示缩放比例。窗口库会将逻辑点换算为帧缓冲像素。库级细节见 [`vk_window_lib` 坐标说明](../deps/vk_window_lib/docs/API.md#coordinates-and-colors)。

## 帧与输入生命周期

窗口逻辑尺寸变化时，`TaskManager::Resize` 会重新计算布局和可拖动标题栏区域。布局发生变化时返回 `true`；尺寸未变化或尺寸非正数时返回 `false`。

`TaskManager::HandleEvent(event)` 按事件顺序更新悬停、页面、焦点、滚动和搜索状态。鼠标左键按下时使用该事件的坐标。`EditAction::InsertText` 携带 UTF-8 文本。Enter、Escape 或窗口失去焦点都会结束编辑。同一轮轮询中，后续点击搜索框仍可重新开始编辑。

`TaskManager::Update(now)` 执行到期的采样、光标闪烁和进程退出检查。`NextDeadline()` 返回最近的到期时间。将它与 `Application::Now()` 的正差值传给 `Application::WaitEvents`。可见窗口有待重试的呈现时，使用更短的超时。

进程页变为可见后，首次更新会立即刷新进程列表。切到其他页面，或窗口隐藏、最小化时，详细进程采样按所设间隔的五倍运行。枚举失败时保留上一次进程快照。

`TaskManager::DrawFrame()` 在窗口空闲时准备纹理和字形，再提交与累计重绘区域相交的可见内容。`Window::RedrawRegion` 将绘制裁剪在该区域内。局部帧无法开始时回退到 `Window::Redraw`。首帧、画布尺寸或外观变化，以及呈现重试都使用整帧重绘。画布是最新状态时返回 `true`，其中包括画布无变化、无需提交的情况。窗口无法呈现、布局无效或呈现需要重试时返回 `false`。

`TaskManager::RequestFullRedraw` 将整个窗口标记为待重绘。`HandleEvent` 在收到原生刷新、帧缓冲尺寸变化、内容缩放变化、恢复、最大化或取消最大化事件时进行此标记。`Resize` 在布局变化时也会进行此标记。

## 系统采样

`Sampler` 有状态且不可复制。它使用上一次的 CPU 和磁盘计数器计算速率，因此应在连续采样期间保留同一个 sampler。采样方法应与 UI 和原生窗口操作一样，在主线程串行调用。

| 方法 | 输出与返回值 |
| --- | --- |
| `SampleOverview(out)` | 在对应系统查询成功时更新内存、系统磁盘吞吐量、磁盘容量，以及进程枚举实际返回的正数 PID 的数量。返回 `void`。 |
| `SampleCores(out)` | 写入各逻辑核心的利用率百分比。macOS CPU 查询失败时返回 `false`。 |
| `SampleProcs(out)` | 写入进程身份、常驻内存、CPU 百分比、磁盘 I/O 速率和应用/窗口分类。无法读取进程列表时返回 `false`。 |
| `SampleCpuInfo(out)` | 在系统属性可用时写入 CPU 型号、核心数和缓存大小。返回 `void`。不可用属性可能保留默认值或之前的值。 |
| `SampleGpuInfo(out)` | 在信息可用时写入 GPU 名称、架构、核心数和显存。返回 `void`。部分值是估算值或可能不可用。 |
| `SampleGpuUtilization()` | 有数据时从 macOS IOKit 性能统计返回系统级 GPU 利用率百分比；负数表示不可用。 |

若 `SampleCores` 或 `SampleProcs` 返回 `false`，调用方不得把其输出当作最新读数。`SampleOverview`、`SampleCpuInfo` 和 `SampleGpuInfo` 尽力填充可用字段。单项系统查询失败时，相关字段可能保持为零、默认值或上次的值。CPU 和磁盘速率需要至少一次前序采样，首次调用可能为零。由于 macOS 对部分进程和系统计数器的访问有限，进程名称、进程指标、GPU 详情和应用分类都可能不可用。

`ProcInfo::identity` 将 PID 与进程启动时间组合起来。如果 macOS 未提供启动时间，该身份无效，该行不会启用结束进程操作。`ProcInfo::cpu_percent` 表示测得的进程 CPU 时间速率，多核工作负载可能超过 100%。`disk_read_bs` 和 `disk_write_bs` 的单位为字节/秒。`mem_bytes` 表示常驻内存，不是进程的全部虚拟内存。进程退出后 PID 可能被系统重新分配；结束确认等待期间会重新核对进程身份，避免目标悄悄切换到另一个进程。

## 资源与原生回调

`vk_window_lib::Texture` 是拥有资源的值句柄。`TaskManager` 持有进程图标纹理，并在对应条目删除或 manager 销毁时释放它们。不要保留对 `TaskManager` 私有图标表条目的引用。

`ConfirmSheet` 是异步接口。完成回调运行前，调用方必须保证回调的 `user` 对象仍然有效。`TaskManager` 会在确认流程结束前保持有效，以满足该要求。`ErrorSheet` 显示原生错误信息，不带完成回调。`LoadAppIcon` 返回拥有纹理资源的句柄；剪贴板文本和进程显示名称均以拥有资源的 `std::string` 返回。

## 错误

`vk_window_lib` 绘制和缓存操作产生的错误可能从 `TaskManager::DrawFrame` 传出。帧开始后出现绘制错误时，活动绘制会先被取消，然后重新抛出错误。应用入口捕获 `std::exception`，将启动或运行错误写到标准错误输出，并以非零状态码退出。

绘制前必须显式准备字形。OwlMonitor 会收集可见文字，并在 `Redraw` 或 `RedrawRegion` 前调用 `Window::CacheText`。缺失字形属于 API 错误（`vk_window_lib::FontUsageError`）；`DrawText` 不得光栅化、自动缓存或绘制回退字形。应按实际绘制字号准备完整字符串。详见 [`vk_window_lib` 文字与字形缓存](../deps/vk_window_lib/docs/API.md#text-and-glyph-cache)。

只有用户明确确认后才会尝试结束进程。发送信号前，应用会核对 PID 当前对应的进程启动时间是否与采样值一致。应用先发送 `SIGTERM`；如果同一个进程在所选等待时间后仍然运行，会再次请求确认，之后才可能发送 `SIGKILL`。整个流程中结束进程按钮不可用。流程需要清除选择时，只清除以该进程为目标的选择。信号请求失败时会通过原生错误面板提示；请求失败不表示进程已结束。macOS 在此处没有按进程身份原子发送信号的接口，因此身份核对无法消除检查与发送之间极短的竞态。
