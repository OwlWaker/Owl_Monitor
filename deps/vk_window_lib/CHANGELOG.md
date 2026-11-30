# Changelog

English | [中文](#中文)

This project's first public release is `1.0.0`. For versioning and compatibility rules, see [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

## 1.1.0

- Store each draw command's own payload, reuse shape vertices computed during recording, and restore clipping from saved pixel regions.
- Give asynchronous texture tasks sole ownership of their decode state. The device passed to `Wait` or `TryTake` still selects the upload destination. Recompile callers using `TextureLoadTask` because its binary layout changed.
- Remove the project's automated tests and the `VK_WINDOW_LIB_BUILD_TESTS` option. Remove that option from local build commands. The desktop demo supports manual checks with the optional Vulkan validation layer.

## 1.0.4

- Preserve canvas contents during pixel readback, report device loss from readback, and share pixel-region validation with texture updates and uploads.
- Check the runtime thread for window event queue operations, keep pending close requests when a callback error is queued, and preserve the lifetime of a running resize callback.
- Fix window activation and backdrop replacement. Apply the requested blending mode to the Glass fallback and compute the demo title bar from the actual window size.
- Use the same newline cache check for text queries and drawing. Refresh the demo's glyph cache before drawing and keep decoded image dimensions in sync with EXIF orientation.
- Fix shader embedding paths and isolate the installed CMake package's loader setting. Document shared-device upload counters and strengthen the existing GPU and soak validation checks.

## 1.0.3

- Consolidate per-window Vulkan state, draw command recording, and canvas readback in the Vulkan context implementation.
- Group private Vulkan headers and shader sources under `src/vulkan/` and use matching names for implementation and header pairs.
- Standardize source file names and use the `_macos` suffix for files dedicated to macOS system frameworks.

## 1.0.2

- Add a geometry test covering triangle coverage, scissor clipping, transforms, and pixel-region rounding.
- Add `tools/check_docs.py` and a CI check that keep public API names and version numbers aligned with both documentation languages.
- Derive `kVersionString` from the version macros, document `Texture::GetDevice`, and remove the pre-1.0 naming migration table.
- Remove the drawing methods duplicated between `Window` and the internal renderer, so each drawing operation has one declaration, and move triangle coverage into its own internal header.

## 1.0.1

- Reuse deduplicated glyph keys from line layouts during cache preparation, queries, and drawing. Width measurements compute only the layout.
- Update the atlas's last-use stamp immediately when all glyphs are cached. When a rebuild is needed, retain every glyph requested by that call.
- Check the current atlas before drawing any line. Missing glyphs continue to raise `FontUsageError` with the pixel font size and instructions to call `CacheText`.

## 1.0.0

### Initial Capabilities

- A per-window event queue with `Application::PollEvents`, `Window::PollEvent`, event coalescing, and a capacity limit.
- Basic primitives, transforms, clipping, text layout, and an explicit glyph cache.
- Texture loading, RGBA8 creation, mipmaps, tint, region updates, canvas readback, and asynchronous image decoding.
- An explicit `GraphicsDevice`, textures and font caches shared across windows, plus device-loss status and recovery contracts.
- Independent swapchains and submission/presentation queues per window, plus AppKit live-resize callbacks.
- An optional Vulkan validation layer, GPU pixel readback tests, event queue tests, and soak tests.

### Usage Conventions

- Drawing starts with `Redraw` or `RedrawRegion` and ends with `Present` or `CancelDrawing`.
- Text must be prepared with `CacheText` before the frame; when a glyph is missing, `DrawText` throws `FontUsageError`.
- Textures and fonts live as long as their shared device; drawing across devices throws `UsageError`.
- After device loss, old windows and textures are not migrated automatically; create a new window and new resources.

### License

- Project-owned code uses the zlib license; the GLFW bundled with the source keeps its own license.

### Release Checklist

- [ ] Confirm that [README](README.md), [Getting Started](docs/GETTING_STARTED.md), [Building and Installing](docs/BUILDING.md), and [API documentation](docs/API.md) match the public headers.
- [ ] Run `python3 tools/check_docs.py` and confirm the public API and version checks pass.
- [ ] Confirm that [LICENSE](LICENSE), the license statement in the README, and the license file in the installation package are consistent.
- [ ] Build and run the desktop demo in a macOS graphical session to check drawing and input.
- [ ] Verify that an installed CMake consumer can include the public headers and run.

---

## 中文

[English](#changelog) | 中文

本项目首个公开版本为 `1.0.0`。版本与兼容规则见 [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md)。

### 1.1.0

- 每条绘制命令保存自身的载荷，复用录制时计算的形状顶点，并从保存的像素区域恢复裁剪。
- 异步纹理任务独占解码状态。上传目标仍由传给 `Wait` 或 `TryTake` 的设备决定。`TextureLoadTask` 的二进制布局已变，使用它的调用方需要重新编译。
- 移除项目的自动化测试和 `VK_WINDOW_LIB_BUILD_TESTS` 选项。本地构建命令可删去该选项。桌面示例支持使用可选的 Vulkan 验证层进行手动验证。

### 1.0.4

- 在像素回读时保留画布内容并记录设备丢失，统一回读、纹理更新和上传的像素区域校验。
- 为窗口事件队列操作检查运行线程，在回调异常待报告时保留关闭请求，并保证正在执行的缩放回调的寿命。
- 修复窗口激活和背景效果替换。为 Glass 回退应用请求的混合模式，并用实际窗口尺寸计算示例标题栏。
- 统一文字查询和绘制的换行缓存校验，在示例绘制前准备字形，并让解码后的图片尺寸与 EXIF 方向同步。
- 修复着色器嵌入路径并隔离已安装 CMake 包的 loader 设置。说明共享设备上传计数的范围，完善现有 GPU 和 soak 用例的验证层检查。

### 1.0.3

- 将每窗口 Vulkan 状态、绘制命令录制和画布回读合并到 Vulkan 上下文的实现文件中。
- 将 Vulkan 私有头文件和着色器源码归到 `src/vulkan/`，对应的实现与头文件使用相同的基名。
- 统一源码文件命名，专门对接 macOS 系统框架的文件使用 `_macos` 后缀。

### 1.0.2

- 增加几何测试，覆盖三角形覆盖率、裁剪、变换和像素区域取整。
- 增加 `tools/check_docs.py` 和 CI 检查，保持公开 API 名称与版本号和两份文档一致。
- `kVersionString` 改为由版本宏派生，补充 `Texture::GetDevice` 文档，并移除 1.0 之前的命名迁移表。
- 移除 `Window` 与内部渲染器之间重复的绘制方法，使每种绘制操作只有一处声明，并把三角形覆盖率计算拆到独立的内部头文件。

### 1.0.1

- 缓存准备、查询和绘制共用单行排版中去重后的字形键。测量宽度时只计算排版。
- 字形全部命中时立即更新图集的最近使用记录。需要重建时，保留本次调用请求的所有字形。
- 绘制任何一行之前检查当前图集。缺字时仍抛出 `FontUsageError`，给出像素字号并提示调用 `CacheText`。

### 1.0.0

#### 初始能力

- 每窗口事件队列，支持 `Application::PollEvents`、`Window::PollEvent`、事件合并和容量上限。
- 基础图元、变换、裁剪、文字排版和显式字形缓存。
- 纹理加载、RGBA8 创建、mipmap、色调、区域更新、画布回读和异步图片解码。
- 显式 `GraphicsDevice`、跨窗口共享纹理与字体缓存，以及设备丢失状态和恢复契约。
- 多窗口独立交换链、提交/呈现队列，以及 AppKit 交互缩放回调。
- 可选 Vulkan validation layer、GPU 像素回读测试、事件队列测试和 soak 测试。

#### 使用约定

- 绘制使用 `Redraw` 或 `RedrawRegion` 开始，以 `Present` 或 `CancelDrawing` 结束。
- 文字必须在帧前调用 `CacheText`，缺字时 `DrawText` 抛 `FontUsageError`。
- 纹理和字体随共享设备存活；跨设备绘制抛 `UsageError`。
- 设备丢失后不自动迁移旧窗口或纹理，应创建新窗口和新资源。

#### 许可证

- 项目自有代码采用 zlib 许可证；随源码提供的 GLFW 仍适用其自身许可证。

#### 发布检查

- [ ] 确认 [README](README.md)、[从零开始](docs/GETTING_STARTED.md)、[构建与安装](docs/BUILDING.md) 和 [API 文档](docs/API.md) 与公开头文件一致。
- [ ] 运行 `python3 tools/check_docs.py`，确认公开 API 与版本检查通过。
- [ ] 确认 [LICENSE](LICENSE)、README 的许可证说明和安装包中的许可证文件一致。
- [ ] 在 macOS 图形会话构建并运行桌面示例，检查绘制和输入。
- [ ] 验证安装后的 CMake consumer 可以包含公开头文件并运行。
