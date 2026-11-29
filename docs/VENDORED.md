# Vendored vk_window_lib

English | [简体中文](#简体中文)

OwlMonitor's windowing, input and 2D drawing come from **vk_window_lib**, distributed with
this repository so configuring and building never touch the network.

| Field | Value |
| --- | --- |
| Upstream | [OwlWaker/vk_window_lib](https://github.com/OwlWaker/vk_window_lib) |
| Version | `1.0.1` (zlib license) |
| Snapshot commit | `35b26541b509646414d30472da0b57c7add54279` (`Release v1.0.1`, 2026-11-29) |
| Location | `deps/vk_window_lib/` |

## What is included

The snapshot includes the upstream source tree and omits `.git/`, `.github/`, `.vscode/`, and build output.

| Path | Purpose |
| --- | --- |
| `CMakeLists.txt`, `cmake/` | library build, shader embedding, MoltenVK discovery and install rules |
| `include/vk_window_lib/` | public headers used by the app |
| `src/` | library implementation (AppKit/GLFW platform, Vulkan/MoltenVK backend, CoreText text) |
| `deps/glfw/` | the trimmed GLFW Cocoa sources the library needs; nothing is downloaded |
| `examples/`, `tests/`, `docs/` | upstream reference material; neither target is built here |
| `LICENSE`, `README.md`, `CHANGELOG.md` | upstream license and documentation |

OwlMonitor carries a local patch that makes `Point` and `Rect` operations `constexpr` for compile-time use.
The patch affects `include/vk_window_lib/types.hpp`, `src/core.cpp`, and `docs/API.md` in the vendored tree.
Root `CMakeLists.txt` sets `VK_WINDOW_LIB_BUILD_TESTS`, `VK_WINDOW_LIB_BUILD_DESKTOP_DEMO`, and
`VK_WINDOW_LIB_WERROR` to `OFF` and adds the directory with `add_subdirectory`.

## Updating

1. Update `deps/vk_window_lib/` from the upstream release, including its `deps/glfw/`, and carry forward the `constexpr` patch.
2. Keep this file's version/commit fields in sync.
3. Rebuild and run `ctest --test-dir build/macos --output-on-failure`.
4. For rendering changes, also run the opt-in GPU test with
   `cmake -S . -B build/gpu-tests -DOWL_BUILD_GPU_TESTS=ON && cmake --build build/gpu-tests && ctest --test-dir build/gpu-tests --output-on-failure`.

See the vendored [API reference](../deps/vk_window_lib/docs/API.md) and
[compatibility policy](../deps/vk_window_lib/docs/COMPATIBILITY.md).

---

## 简体中文

[English](#vendored-vk_window_lib) | 简体中文

OwlMonitor 通过 **vk_window_lib** 提供窗口、输入和二维绘制功能。依赖随仓库分发，配置和构建时无需联网。

| 项目 | 信息 |
| --- | --- |
| 上游 | [OwlWaker/vk_window_lib](https://github.com/OwlWaker/vk_window_lib) |
| 版本 | `1.0.1`（zlib 许可证） |
| 快照提交 | `35b26541b509646414d30472da0b57c7add54279`（`Release v1.0.1`，2026-11-29） |
| 位置 | `deps/vk_window_lib/` |

### 快照内容

快照包含上游源码树，省略 `.git/`、`.github/`、`.vscode/` 和构建产物。

| 路径 | 用途 |
| --- | --- |
| `CMakeLists.txt`、`cmake/` | 库构建、着色器嵌入、MoltenVK 查找和安装规则 |
| `include/vk_window_lib/` | 应用使用的公开头文件 |
| `src/` | 库实现（AppKit/GLFW 平台、Vulkan/MoltenVK 后端、CoreText 文字） |
| `deps/glfw/` | 库使用的精简版 GLFW Cocoa 源码，构建时无需下载 |
| `examples/`、`tests/`、`docs/` | 上游参考资料，OwlMonitor 构建时不编译上游示例和测试 |
| `LICENSE`、`README.md`、`CHANGELOG.md` | 上游许可证和文档 |

OwlMonitor 带有一项本地补丁，将 `Point` 和 `Rect` 的操作设为 `constexpr`，以便在编译期使用。
补丁涉及快照内的 `include/vk_window_lib/types.hpp`、`src/core.cpp` 和 `docs/API.md`。
根目录的 `CMakeLists.txt` 将 `VK_WINDOW_LIB_BUILD_TESTS`、`VK_WINDOW_LIB_BUILD_DESKTOP_DEMO` 和
`VK_WINDOW_LIB_WERROR` 设为 `OFF`，并使用 `add_subdirectory` 引入该目录。

### 更新步骤

1. 从上游发布版本更新 `deps/vk_window_lib/`，包括其中的 `deps/glfw/`，并保留 `constexpr` 补丁。
2. 同步更新本文的版本和提交信息。
3. 重新构建并运行 `ctest --test-dir build/macos --output-on-failure`。
4. 涉及绘制改动时，再用
   `cmake -S . -B build/gpu-tests -DOWL_BUILD_GPU_TESTS=ON && cmake --build build/gpu-tests && ctest --test-dir build/gpu-tests --output-on-failure`
   运行可选的 GPU 测试。

参见快照中的 [API 参考](../deps/vk_window_lib/docs/API.md)和[兼容策略](../deps/vk_window_lib/docs/COMPATIBILITY.md)。
