# Building and Installing

English | [中文](#中文)

This page covers building from source, testing, validation, formatting, and installation integration. These steps assume the repository has already been cloned; see [Getting Started: Getting the Source](GETTING_STARTED.md#getting-the-source). For a first run, read [Getting Started](GETTING_STARTED.md) first; for interface semantics see the [API documentation](API.md), and for version rules see the [Versioning and Compatibility Policy](COMPATIBILITY.md).

## Environment Preparation

You need macOS, CMake 3.25+, a C++20 compiler, the Vulkan headers, glslc, and MoltenVK. The project bundles the GLFW Cocoa sources required for the build, so GLFW does not need to be installed separately.

### Xcode Command-Line Tools

```sh
xcode-select -p
```

If the command reports an error, install the Xcode Command Line Tools:

```sh
xcode-select --install
```

### Homebrew Dependencies

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

| Dependency | Purpose |
| --- | --- |
| CMake 3.25+ | Configures and builds the project. |
| MoltenVK | Provides the Vulkan implementation on macOS; required at runtime. |
| Vulkan-Headers | Vulkan headers required at compile time. |
| Shaderc (`glslc`) | Compiles shaders to SPIR-V at build time. |

### Verify Dependencies

```sh
cmake --version
glslc --version
brew --prefix
ls "$(brew --prefix)/lib/libMoltenVK.dylib"
ls "$(brew --prefix)/include/vulkan/vulkan_core.h"
```

`cmake --version` should report 3.25 or newer. On Apple Silicon `brew --prefix` is usually `/opt/homebrew`, and on Intel Macs it is usually `/usr/local`. The CMake configuration of this project looks for the Vulkan headers and MoltenVK in these two default prefixes.

If the dependencies are installed in a non-standard location, specify them explicitly when configuring:

```sh
cmake -S . -B out/build \
  -DVULKAN_INCLUDE_DIR=/path/to/vulkan/include \
  -DGLSLC_EXECUTABLE=/path/to/glslc \
  -DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib
```

## Build

All commands use the repository root as the current directory. Available configure presets:

| Preset | Build type | Build directory |
| --- | --- | --- |
| `macos` | Release | `out/macos` |
| `macos-asan` | Debug + AddressSanitizer | `out/macos-asan` |
| `macos-ubsan` | Debug + UndefinedBehaviorSanitizer | `out/macos-ubsan` |

### Desktop Demo

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

The desktop demo **Sum Studio** is a WinUI 3 style macOS calculator that shows collapsible navigation, recent results, a history page, and light and dark themes. The keys can be clicked, or digits and `+`, `-`, `*`, `/` can be typed directly; `Enter` evaluates, `Backspace` deletes the last digit, `Esc` or **Clear** resets to zero, and `Tab` / `Shift+Tab` moves the focus.

The example uses `RedrawRegion` to merge the partial changes caused by one round of input; the first display, page or theme switches, and window resizes redraw the whole frame. While a window edge is dragged, `SetLiveResizeCallback` keeps layout and redraw in sync inside the AppKit interactive resize loop.

### Library

Use the default options to build only the library:

```sh
cmake -S . -B out/build
cmake --build out/build
```

With the default Unix Makefiles generator, the resulting static library is at `out/build/libvk_window_lib.a`. This command does not use a CMake preset and is suitable for verifying that the library itself compiles.

## Build Options

| Option | Default | Effect |
| --- | --- | --- |
| `VK_WINDOW_LIB_BUILD_DESKTOP_DEMO` | `OFF` | Builds the `examples/main.cpp` desktop demo; requires the Vulkan toolchain. |
| `VK_WINDOW_LIB_BUILD_TESTS` | `OFF` | Builds the CTest executables for the event queue, texture handles, geometry, GPU readback, and soak tests. |
| `VK_WINDOW_LIB_USE_VULKAN_LOADER` | `OFF` | Links against the Vulkan loader instead of MoltenVK directly; validation builds require this. |
| `VK_WINDOW_LIB_WERROR` | `ON` | Treats project warnings as errors. When using an unverified new compiler, it can be temporarily set to `OFF` to investigate warnings. |

## Build Troubleshooting

| Symptom | Check and action |
| --- | --- |
| `cmake --preset macos` reports an unknown preset | Confirm that CMake is at least 3.25 and run the command from the repository root; `CMakePresets.json` only takes effect in the repository root. |
| CMake reports `vk_window_lib supports macOS only` | The library currently supports macOS only and cannot be built on Linux, Windows, or in a non-Darwin cross-compilation environment. |
| `vulkan/vulkan_core.h` is not found | Run `brew install vulkan-headers`; confirm that the Homebrew prefix is `/opt/homebrew` or `/usr/local`. |
| `glslc` is not found | Run `brew install shaderc` and confirm that `$(brew --prefix)/bin` is on `PATH`. |
| MoltenVK is not found | Run `brew install molten-vk`; for a non-standard path, specify `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib`. |
| The old path is still used after the dependencies are updated | Delete the corresponding build directory (for example `out/macos`) and configure again. |
| The consumer's `find_package(vk_window_lib CONFIG REQUIRED)` fails | Complete the installation steps on this page first, then pass the install directory to `CMAKE_PREFIX_PATH`. |
| The consumer cannot find library symbols when linking | Link the imported target `vk_window_lib::vk_window_lib` instead of linking the `.a` file manually. |
| Bundled code fails under `-Werror` because of new compiler warnings | Reproduce with `-DVK_WINDOW_LIB_WERROR=OFF`, confirm the warnings, and then decide whether to upgrade the toolchain. |

## Local Debugging

Use the `macos-asan` or `macos-ubsan` preset, for example to run the UBSan build of the desktop demo:

```sh
cmake --preset macos-ubsan -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos-ubsan
./out/macos-ubsan/vk_window_lib
```

## Running Tests

The GPU and soak tests require a macOS graphical session:

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_TESTS=ON
cmake --build --preset macos
ctest --test-dir out/macos --output-on-failure
```

| Test | Coverage |
| --- | --- |
| `event_queue` | Ordering, event coalescing, the capacity limit, and dropping the oldest events |
| `texture` | Empty handles, default device state, and one-shot load tasks |
| `geometry` | Triangle coverage area, scissor clipping, transforms, and pixel-region rounding |
| `gpu` | Pixel readback, texture sampling, mipmaps, tint, region updates, shared device reuse, and device-loss recovery |
| `soak` | Long-running event queue operations and window/texture/mip/update loops |

The GPU and soak tests in validation builds also check the validation layer error count. The test fails if the layer is unavailable or reports an error.

## Enabling the Validation Layer

The validation layer is loaded through the Vulkan loader, so a build that uses the loader is required:

```sh
brew install vulkan-loader vulkan-validationlayers
cmake -S . -B out/validation \
  -DVK_WINDOW_LIB_USE_VULKAN_LOADER=ON \
  -DVK_WINDOW_LIB_BUILD_TESTS=ON
cmake --build out/validation
```

The dylib path in the Homebrew layer manifest is relative, so generating a manifest with an absolute path is recommended:

```sh
mkdir -p out/validation-layers
sed 's#"library_path": "[^"]*"#"library_path": "/opt/homebrew/lib/libVkLayer_khronos_validation.dylib"#' \
  /opt/homebrew/opt/vulkan-validationlayers/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json \
  > out/validation-layers/VkLayer_khronos_validation.json
```

Then run:

```sh
VK_LAYER_PATH="$PWD/out/validation-layers" \
VK_ICD_FILENAMES=/opt/homebrew/etc/vulkan/icd.d/MoltenVK_icd.json \
VK_WINDOW_LIB_VALIDATION=1 \
ctest --test-dir out/validation --output-on-failure
```

For Intel Homebrew, replace `/opt/homebrew` with `/usr/local`. The CI validation job follows the same steps. For the runtime checks and error behavior, see [API documentation: Validation Layer and Tests](API.md#validation-layer-and-tests).

## Formatting

The clang-format version is pinned to 21.1.8, and CI runs the same check:

```sh
python3 -m venv out/tools-venv
out/tools-venv/bin/pip install clang-format==21.1.8
files=$(git ls-files '*.cpp' '*.hpp' '*.mm' | grep -v '^deps/')
out/tools-venv/bin/clang-format --dry-run --Werror $files
```

The public API names and version numbers are checked against the bilingual documentation:

```sh
python3 tools/check_docs.py
```

## Installation and Integration

### Build and Install

The following commands use the repository root as the current directory:

```sh
cmake --preset macos
cmake --build --preset macos
cmake --install out/macos --prefix /path/to/vk_window_lib-install
```

Replace `/path/to/vk_window_lib-install` with the actual install directory. Installing into a user directory and referencing it through `CMAKE_PREFIX_PATH` is enough; there is no need to write to `/usr/local` or use `sudo`.

The install directory contains:

| Path | Contents |
| --- | --- |
| `include/vk_window_lib/` | Public headers. |
| `lib/libvk_window_lib.a` | The main static library. |
| `lib/libvk_window_lib_glfw.a` | The GLFW static library installed with the package. |
| `lib/cmake/vk_window_lib/` | CMake package configuration and MoltenVK lookup rules. |
| `share/licenses/vk_window_lib/` | Licenses for this library and GLFW. |

The static library ABI depends on the compiler, standard library, and build options, so consumers should rebuild with a compatible toolchain instead of mixing `.a` files produced by different toolchains.

### Create a Consumer Project

Use `find_package` in the consumer project's `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

Save the minimal program from [Getting Started: Creating Your Own Project](GETTING_STARTED.md#creating-your-own-project) as the consumer project's `main.cpp`. Run the following in the consumer project directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/path/to/vk_window_lib-install"
cmake --build build
./build/my_app
```

`CMAKE_PREFIX_PATH` must point to the install directory, not to the repository source directory. After building and running, an 800x450 window should appear with a blue rectangle and a red circle on a white background; press `Esc` or click the red close button to exit.

If the Xcode generator is used, the build command needs `--config Release`, and the executable is at `build/Release/my_app`.

To avoid installing the library separately, the consumer project can also reference this repository's source directly with `add_subdirectory`. For the complete steps for both approaches, see [Getting Started: Creating Your Own Project](GETTING_STARTED.md#creating-your-own-project).

`vk_window_lib::vk_window_lib` propagates the MoltenVK, bundled GLFW static library, and system frameworks required for linking. Consumers can specify a MoltenVK path with `VK_WINDOW_LIB_MOLTENVK_LIBRARY`, for example:

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH=/path/to/vk_window_lib-install \
  -DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib
```

Relative paths for runtime resources such as images are resolved against the process working directory. When `./build/my_app` is run from the consumer project root, `assets/example.png` resolves to `assets` under the project root; set the working directory to the same location when launching from an IDE.

## Repository Layout

File names under `src/` use lowercase words separated by underscores. The main implementation and its private header share a base name, such as `text.cpp` and `text.hpp`. Add a suffix for a separate responsibility, as in `window_events.cpp`. Files dedicated to integrating with a macOS system framework end in `_macos` before the extension.

| Path | Contents |
| --- | --- |
| `include/vk_window_lib/` | Public C++ headers installed for consumers. |
| `src/draw_list.cpp` | Drawing command storage and recording. |
| `src/geometry.cpp` | Geometry, coordinate conversion, and transforms. |
| `src/input.cpp` | Pending input and published snapshots. |
| `src/graphics_device.cpp` | Shared device handles and synchronous and asynchronous image loading. |
| `src/event_queue.cpp` | Per-window event queues and consecutive notification coalescing. |
| `src/renderer.cpp` | Window drawing entry points, frame recording, primitives and text, transforms, and clipping. |
| `src/text.cpp`, `src/text.hpp` | Text layout, glyph atlas, UTF-8 decoding, and cache budget. |
| `src/text_macos.cpp` | CoreText/CoreGraphics font loading, layout, and glyph bitmaps. |
| `src/texture.cpp` | Public Texture handles and asynchronous decode tasks. |
| `src/image.hpp`, `src/image_macos.mm` | ImageIO image decoding, EXIF orientation, and RGBA8 straight alpha conversion. |
| `src/triangle.cpp` | The pixel coverage grid for triangles. |
| `src/vulkan/` | Vulkan backend sources and private headers. Include headers with paths such as `"vulkan/context.hpp"`. |
| `src/vulkan/context.cpp` | Per-window Vulkan context setup, frame lifecycle coordination, draw command recording, and canvas pixel readback. |
| `src/vulkan/device.cpp` | Vulkan instance, device selection, queues, sampler descriptors, and diagnostics. |
| `src/vulkan/swapchain.cpp` | Window surface, swapchain, canvas, image acquisition, and presentation. |
| `src/vulkan/frame.cpp` | Frame recording phases, frame slots, synchronization, and geometry batching. |
| `src/vulkan/resources.cpp` | GPU buffers, images, textures, shared fonts, and glyph atlases. |
| `src/vulkan/upload.cpp` | Upload command recording, submission, and staging buffers. |
| `src/vulkan/pipelines.cpp` | Vulkan pipeline and render pass setup with embedded shaders. |
| `src/vulkan/shaders/` | GLSL source files compiled to SPIR-V during the build. |
| `src/platform.hpp`, `src/platform_macos.mm` | AppKit exit requests, initial window style, and the Metal layer. |
| `src/window.cpp` | Window interface, native window lifetime, size limits, and drawing scale synchronization. |
| `src/window_events.cpp` | Native event collection, per-window event queues, input snapshots, and deferred errors. |
| `src/application.cpp` | Runtime, Application, and the native event loop. |
| `examples/main.cpp` | The Sum Studio desktop demo built with the direct drawing API. |
| `docs/GETTING_STARTED.md` | Environment preparation, first run, two integration approaches, and introductory examples. |
| `docs/API.md` | API call phases, resource lifetime, coordinates, errors, and interface details. |
| `docs/BUILDING.md` | Dependencies, build options, tests, validation, formatting, and installation integration. |
| `docs/COMPATIBILITY.md` | Versions, compatibility, deprecation, and threading contracts. |
| `CHANGELOG.md` | Changes and migration notes for each version. |
| `tools/check_docs.py` | Checks public API names and version numbers against the bilingual documentation. |
| `deps/` | Third-party dependencies bundled with the source; see [deps/README.md](../deps/README.md) for details. |

---

## 中文

[English](#building-and-installing) | 中文

本文记录源码构建、测试、validation、格式化和安装接入。以下步骤假设已经克隆仓库；见[从零开始：获取源码](GETTING_STARTED.md#获取源码)。第一次使用建议先读 [从零开始](GETTING_STARTED.md)；接口语义见 [API 文档](API.md)，版本规则见 [版本与兼容策略](COMPATIBILITY.md)。

### 环境准备

需要 macOS、CMake 3.25+、C++20 编译器、Vulkan 头文件、glslc 和 MoltenVK。项目自带构建所需的 GLFW Cocoa 源码，不需要单独安装 GLFW。

#### Xcode 命令行工具

```sh
xcode-select -p
```

如果命令报错，安装 Xcode Command Line Tools：

```sh
xcode-select --install
```

#### Homebrew 依赖

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

| 依赖 | 用途 |
| --- | --- |
| CMake 3.25+ | 配置和构建工程。 |
| MoltenVK | 在 macOS 上提供 Vulkan 实现，运行时需要。 |
| Vulkan-Headers | 编译时需要的 Vulkan 头文件。 |
| Shaderc（`glslc`） | 构建时把着色器编译成 SPIR-V。 |

#### 验证依赖

```sh
cmake --version
glslc --version
brew --prefix
ls "$(brew --prefix)/lib/libMoltenVK.dylib"
ls "$(brew --prefix)/include/vulkan/vulkan_core.h"
```

`cmake --version` 应显示 3.25 或更高版本。Apple Silicon 上 `brew --prefix` 通常是 `/opt/homebrew`，Intel Mac 上通常是 `/usr/local`。本项目 CMake 配置会在这两个默认前缀中查找 Vulkan 头文件和 MoltenVK。

如果依赖安装在非标准位置，可以在配置时显式指定：

```sh
cmake -S . -B out/build \
  -DVULKAN_INCLUDE_DIR=/path/to/vulkan/include \
  -DGLSLC_EXECUTABLE=/path/to/glslc \
  -DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib
```

### 构建

所有命令以仓库根目录为当前目录。可用的配置预设：

| 预设 | 构建类型 | 构建目录 |
| --- | --- | --- |
| `macos` | Release | `out/macos` |
| `macos-asan` | Debug + AddressSanitizer | `out/macos-asan` |
| `macos-ubsan` | Debug + UndefinedBehaviorSanitizer | `out/macos-ubsan` |

#### 桌面示例

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos
./out/macos/vk_window_lib
```

桌面示例 **Sum Studio** 是一个 WinUI 3 风格的 macOS 计算器，展示可折叠导航、最近结果、历史页和浅色/深色主题。可点击按键，也可直接键入数字和 `+`、`-`、`*`、`/`；`Enter` 求值，`Backspace` 删除末位，`Esc` 或 **Clear** 清零，`Tab` / `Shift+Tab` 切换焦点。

示例用 `RedrawRegion` 合并同一轮输入造成的局部变化；首次显示、切换页面/主题和调整窗口大小时重画整帧。拖动窗口边缘时通过 `SetLiveResizeCallback` 在 AppKit 交互缩放循环内同步布局和重绘。

#### 库

只构建库时使用默认选项：

```sh
cmake -S . -B out/build
cmake --build out/build
```

使用默认 Unix Makefiles 生成器时，生成的静态库位于 `out/build/libvk_window_lib.a`。这个命令不使用 CMake preset，适合只验证库本身能否编译。

### 构建选项

| 选项 | 默认值 | 作用 |
| --- | --- | --- |
| `VK_WINDOW_LIB_BUILD_DESKTOP_DEMO` | `OFF` | 构建 `examples/main.cpp` 桌面示例；需要 Vulkan 工具链。 |
| `VK_WINDOW_LIB_BUILD_TESTS` | `OFF` | 构建事件队列、纹理句柄、几何、GPU 回读和 soak 的 CTest 可执行文件。 |
| `VK_WINDOW_LIB_USE_VULKAN_LOADER` | `OFF` | 链接 Vulkan loader 而不是直接链接 MoltenVK；validation 构建需要此项。 |
| `VK_WINDOW_LIB_WERROR` | `ON` | 将项目警告视为错误。使用尚未验证的新编译器时，可临时设为 `OFF` 排查警告。 |

### 构建常见问题

| 现象 | 检查与处理 |
| --- | --- |
| `cmake --preset macos` 报未知 preset | 确认 CMake 版本不低于 3.25，并在仓库根目录执行；`CMakePresets.json` 只在仓库根目录生效。 |
| CMake 提示 `vk_window_lib supports macOS only` | 本库目前只支持 macOS，不能在 Linux、Windows 或非 Darwin 交叉编译环境中构建。 |
| 找不到 `vulkan/vulkan_core.h` | 执行 `brew install vulkan-headers`；确认 Homebrew 前缀是 `/opt/homebrew` 或 `/usr/local`。 |
| 找不到 `glslc` | 执行 `brew install shaderc`，并确认 `$(brew --prefix)/bin` 在 `PATH` 中。 |
| 找不到 MoltenVK | 执行 `brew install molten-vk`；非标准路径用 `-DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib` 指定。 |
| 依赖更新后仍然使用旧路径 | 删除对应构建目录（例如 `out/macos`）后重新配置。 |
| 调用方 `find_package(vk_window_lib CONFIG REQUIRED)` 失败 | 先完成本文的安装步骤，再把安装目录传给 `CMAKE_PREFIX_PATH`。 |
| 调用方链接时找不到库符号 | 链接导入目标 `vk_window_lib::vk_window_lib`，不要手动链接 `.a` 文件。 |
| 仓库自带代码在 `-Werror` 下因新编译器警告失败 | 用 `-DVK_WINDOW_LIB_WERROR=OFF` 复现并确认警告内容，再决定是否升级工具链。 |

### 本地调试

使用 `macos-asan` 或 `macos-ubsan` 预设，例如运行 UBSan 版桌面示例：

```sh
cmake --preset macos-ubsan -DVK_WINDOW_LIB_BUILD_DESKTOP_DEMO=ON
cmake --build --preset macos-ubsan
./out/macos-ubsan/vk_window_lib
```

### 运行测试

GPU 和 soak 测试需要 macOS 图形会话：

```sh
cmake --preset macos -DVK_WINDOW_LIB_BUILD_TESTS=ON
cmake --build --preset macos
ctest --test-dir out/macos --output-on-failure
```

| 测试 | 覆盖内容 |
| --- | --- |
| `event_queue` | 顺序、事件合并、容量上限和最旧事件丢弃 |
| `texture` | 空句柄、默认设备状态和一次性加载任务 |
| `geometry` | 三角形覆盖面积、裁剪、变换和像素区域取整 |
| `gpu` | 像素回读、纹理采样、mipmap、色调、区域更新、共享设备复用、设备丢失恢复 |
| `soak` | 事件队列长期操作、窗口/纹理/mip/更新循环 |

validation 构建中的 GPU 和 soak 测试还会检查验证层 error 计数。若 layer 不可用或报告 error，测试会失败。

### 启用 validation layer

validation layer 通过 Vulkan loader 加载，因此需要使用 loader 构建：

```sh
brew install vulkan-loader vulkan-validationlayers
cmake -S . -B out/validation \
  -DVK_WINDOW_LIB_USE_VULKAN_LOADER=ON \
  -DVK_WINDOW_LIB_BUILD_TESTS=ON
cmake --build out/validation
```

Homebrew layer manifest 中的 dylib 是相对路径，建议生成一个绝对路径 manifest：

```sh
mkdir -p out/validation-layers
sed 's#"library_path": "[^"]*"#"library_path": "/opt/homebrew/lib/libVkLayer_khronos_validation.dylib"#' \
  /opt/homebrew/opt/vulkan-validationlayers/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json \
  > out/validation-layers/VkLayer_khronos_validation.json
```

然后运行：

```sh
VK_LAYER_PATH="$PWD/out/validation-layers" \
VK_ICD_FILENAMES=/opt/homebrew/etc/vulkan/icd.d/MoltenVK_icd.json \
VK_WINDOW_LIB_VALIDATION=1 \
ctest --test-dir out/validation --output-on-failure
```

Intel Homebrew 把 `/opt/homebrew` 换成 `/usr/local`。CI 的 validation job 使用同样的步骤。运行时检查项和错误行为见 [API 文档：验证层与测试](API.md#验证层与测试)。

### 格式化

clang-format 版本固定为 21.1.8，CI 会执行同样的检查：

```sh
python3 -m venv out/tools-venv
out/tools-venv/bin/pip install clang-format==21.1.8
files=$(git ls-files '*.cpp' '*.hpp' '*.mm' | grep -v '^deps/')
out/tools-venv/bin/clang-format --dry-run --Werror $files
```

公开 API 名称和版本号会与双语文档做一致性检查：

```sh
python3 tools/check_docs.py
```

### 安装与接入

#### 构建并安装

以下命令以仓库根目录为当前目录：

```sh
cmake --preset macos
cmake --build --preset macos
cmake --install out/macos --prefix /path/to/vk_window_lib-install
```

把 `/path/to/vk_window_lib-install` 换成实际安装目录。安装到用户目录并通过 `CMAKE_PREFIX_PATH` 引用即可，不需要写入 `/usr/local`，也不需要使用 `sudo`。

安装目录包含：

| 路径 | 内容 |
| --- | --- |
| `include/vk_window_lib/` | 公开头文件。 |
| `lib/libvk_window_lib.a` | 主静态库。 |
| `lib/libvk_window_lib_glfw.a` | 随包安装的 GLFW 静态库。 |
| `lib/cmake/vk_window_lib/` | CMake 包配置和 MoltenVK 查找规则。 |
| `share/licenses/vk_window_lib/` | 本库和 GLFW 的许可证。 |

静态库 ABI 受编译器、标准库和构建选项影响，调用方应使用兼容工具链重新编译，不要直接混用不同工具链生成的 `.a` 文件。

#### 创建调用方工程

在调用方工程的 `CMakeLists.txt` 中使用 `find_package`：

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)

find_package(vk_window_lib CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE vk_window_lib::vk_window_lib)
```

把 [从零开始：创建自己的工程](GETTING_STARTED.md#创建自己的工程) 中的最小程序保存为调用方工程的 `main.cpp`。在调用方工程目录执行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=/path/to/vk_window_lib-install"
cmake --build build
./build/my_app
```

`CMAKE_PREFIX_PATH` 要指向安装目录，而不是仓库源码目录。构建并运行后应得到一个 800×450 窗口，白色背景上有蓝色矩形和红色圆形；按 `Esc` 或点击红色关闭按钮退出。

如果使用 Xcode 生成器，构建命令需要加 `--config Release`，可执行文件位于 `build/Release/my_app`。

如果不想单独安装库，也可以在调用方工程中直接 `add_subdirectory` 引用本仓库源码。两种方式的完整步骤见 [从零开始：创建自己的工程](GETTING_STARTED.md#创建自己的工程)。

`vk_window_lib::vk_window_lib` 会传递链接所需的 MoltenVK、随包安装的 GLFW 静态库和系统框架。调用方可使用 `VK_WINDOW_LIB_MOLTENVK_LIBRARY` 指定 MoltenVK 路径，例如：

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH=/path/to/vk_window_lib-install \
  -DVK_WINDOW_LIB_MOLTENVK_LIBRARY=/path/to/libMoltenVK.dylib
```

图片等运行时资源的相对路径以进程工作目录为准。从调用方工程根目录运行 `./build/my_app` 时，`assets/example.png` 会解析到工程根目录下的 `assets`；在 IDE 中启动时请把工作目录设为同一位置。

### 仓库结构

`src/` 下的文件名使用小写单词，单词之间用下划线分隔。主要实现及其私有头文件使用同一个基名，例如 `text.cpp` 和 `text.hpp`。按职责拆出的文件加上职责后缀，例如 `window_events.cpp`。专门对接 macOS 系统框架的实现文件在扩展名前加 `_macos`。

| 路径 | 内容 |
| --- | --- |
| `include/vk_window_lib/` | 安装给使用方的公开 C++ 头文件。 |
| `src/draw_list.cpp` | 绘制命令的存储和记录。 |
| `src/geometry.cpp` | 几何运算、坐标转换和变换。 |
| `src/input.cpp` | 待处理输入和已发布的快照。 |
| `src/graphics_device.cpp` | 共享设备句柄以及同步和异步图片加载。 |
| `src/event_queue.cpp` | 每窗口事件队列与连续通知合并。 |
| `src/renderer.cpp` | Window 绘图入口、帧录制、图元和文字、变换与裁剪。 |
| `src/text.cpp`、`src/text.hpp` | 文字排版、字形图集、UTF-8 解码与缓存预算。 |
| `src/text_macos.cpp` | CoreText/CoreGraphics 字体加载、排版与字形位图。 |
| `src/texture.cpp` | 公开 Texture 句柄和异步解码任务。 |
| `src/image.hpp`、`src/image_macos.mm` | ImageIO 图片解码、EXIF 方向与 RGBA8 直通 alpha 转换。 |
| `src/triangle.cpp` | 三角形的像素覆盖率网格。 |
| `src/vulkan/` | Vulkan 后端源码和私有头文件。使用 `"vulkan/context.hpp"` 这类路径引用头文件。 |
| `src/vulkan/context.cpp` | 每窗口 Vulkan 上下文的初始化、帧生命周期协调、绘制命令录制和画布像素回读。 |
| `src/vulkan/device.cpp` | Vulkan 实例、设备选择、队列、采样器描述符和诊断。 |
| `src/vulkan/swapchain.cpp` | 窗口表面、交换链、画布、图像获取和呈现。 |
| `src/vulkan/frame.cpp` | 帧录制阶段、帧槽、同步和几何批处理。 |
| `src/vulkan/resources.cpp` | GPU 缓冲区、图像、纹理、共享字体和字形图集。 |
| `src/vulkan/upload.cpp` | 上传命令的录制、提交和暂存缓冲区。 |
| `src/vulkan/pipelines.cpp` | 使用嵌入着色器创建 Vulkan 管线和渲染通道。 |
| `src/vulkan/shaders/` | 构建时编译成 SPIR-V 的 GLSL 源文件。 |
| `src/platform.hpp`、`src/platform_macos.mm` | AppKit 退出请求、初始窗口样式与 Metal 图层。 |
| `src/window.cpp` | Window 接口、原生窗口生命周期、尺寸限制和绘制倍率同步。 |
| `src/window_events.cpp` | 原生事件收集、每窗口事件队列、输入快照和延迟错误。 |
| `src/application.cpp` | Runtime、Application 与原生事件循环。 |
| `examples/main.cpp` | 使用直接绘图 API 构建的 Sum Studio 桌面示例。 |
| `docs/GETTING_STARTED.md` | 环境准备、第一次运行、两种接入方式和入门示例。 |
| `docs/API.md` | API 调用阶段、资源寿命、坐标、错误和接口细节。 |
| `docs/BUILDING.md` | 依赖、构建选项、测试、validation、格式化和安装接入。 |
| `docs/COMPATIBILITY.md` | 版本、兼容、弃用和线程契约。 |
| `CHANGELOG.md` | 各版本变更和迁移说明。 |
| `tools/check_docs.py` | 检查公开 API 名称和版本号与双语文档是否一致。 |
| `deps/` | 随源码提供的第三方依赖；详情见 [deps/README.md](../deps/README.md)。 |
