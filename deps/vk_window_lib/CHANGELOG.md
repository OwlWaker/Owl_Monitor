# Changelog

English | [中文](#中文)

This project's first public release is `1.0.0`. For versioning and compatibility rules, see [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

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
- [ ] Confirm that [LICENSE](LICENSE), the license statement in the README, and the license file in the installation package are consistent.
- [ ] Run CTest in a macOS graphical session, covering the event queue, textures, GPU readback, and soak tests.
- [ ] Build and run the tests with the loader and validation layer, and confirm there are no validation errors.
- [ ] Verify that an installed CMake consumer can include the public headers and run.

---

## 中文

[English](#changelog) | 中文

本项目首个公开版本为 `1.0.0`。版本与兼容规则见 [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md)。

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
- [ ] 确认 [LICENSE](LICENSE)、README 的许可证说明和安装包中的许可证文件一致。
- [ ] 在 macOS 图形会话运行 CTest，覆盖事件队列、纹理、GPU 回读和 soak。
- [ ] 使用 loader 和 validation layer 构建并运行测试，确认无 validation error。
- [ ] 验证安装后的 CMake consumer 可以包含公开头文件并运行。
