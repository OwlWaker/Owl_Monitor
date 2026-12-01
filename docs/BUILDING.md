# Building OwlMonitor

[English](#building-owlmonitor) · [简体中文](#简体中文)

This guide covers configuring, building, running the existing checks, and packaging OwlMonitor on macOS. The project and its vendored `vk_window_lib` support macOS only. The app currently targets Apple Silicon and macOS 26.2 or later.

## Requirements

- macOS 26.2 or later on Apple Silicon
- CMake 3.25 or later
- Xcode Command Line Tools and an Apple Clang C++20 / Objective-C++20 toolchain
- Homebrew packages: `molten-vk`, `vulkan-headers`, and `shaderc` (`glslc`)

Install the Vulkan toolchain with:

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

The GLFW Cocoa sources and `vk_window_lib` are vendored in `deps/`; configuring the project does not download dependencies. CMake locates Vulkan headers and MoltenVK under the standard Homebrew prefixes `/opt/homebrew` and `/usr/local`.

## Configure and build

Run commands from the repository root:

```sh
cmake --preset macos
cmake --build --preset macos
```

The configure preset writes to `build/macos`. Run the executable from the repository root.

```sh
./build/macos/target/owl_monitor
```

The default configuration enables the existing unit and input tests. Run them with:

```sh
ctest --test-dir build/macos --output-on-failure
```

To configure without building those targets, use a separate build directory:

```sh
cmake -S . -B build/app-only -DOWL_BUILD_TESTS=OFF
cmake --build build/app-only
```

`OWL_BUILD_GPU_TESTS` is an opt-in option for the GPU readback smoke test. It requires a working macOS graphical session and Vulkan runtime:

```sh
cmake -S . -B build/gpu-tests -DOWL_BUILD_GPU_TESTS=ON
cmake --build build/gpu-tests
ctest --test-dir build/gpu-tests --output-on-failure
```

## Build options and outputs

| CMake option | Default | Effect |
| --- | --- | --- |
| `OWL_BUILD_TESTS` | `ON` | Builds and registers the existing unit and input tests. |
| `OWL_BUILD_GPU_TESTS` | `OFF` | Adds the GPU readback smoke test. |

The application is composed of the `owl_monitor` executable, the `owl_monitor_app` static target, and `vk_window_lib::vk_window_lib`. Shader sources are compiled to SPIR-V during the build by `glslc`; the app does not compile shaders at runtime. Each build directory keeps its executables and libraries in its own `target/` subdirectory. The `macos-release` preset sets `CMAKE_BUILD_TYPE=Release` and uses `build/macos-release`.

## Continuous integration

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) configures, builds, and runs the registered tests on every push to `main` and every pull request. The opt-in GPU test needs an interactive graphical session, so CI does not enable it. The tagged release workflow (`.github/workflows/release.yml`) additionally packages the DMG. The repository's `.clang-format` conflicts with the project's intentional control-flow blank-line conventions, so formatting is not a CI gate.

## Package the app and DMG

Build the Release configuration before packaging. The packaging script uses `build/macos-release/target/owl_monitor` by default and accepts `--binary <path>` to select an executable from another build. It always creates `dist/OwlMonitor.app`. Omitting `--app` also creates `dist/OwlMonitor.dmg`. If `dist/OwlMonitor.zip` already exists, either command refreshes it from the new app bundle.

```sh
cmake --preset macos-release
cmake --build --preset macos-release
./scripts/package_dmg.sh --app
./scripts/package_dmg.sh
```

The script uses the Homebrew MoltenVK library. It applies an ad-hoc signature when `CODESIGN_IDENTITY` is unset. To sign with a Developer ID identity, set it for the packaging command:

```sh
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" ./scripts/package_dmg.sh
```

The app version comes from the latest Git tag (`v0.2.3` becomes `0.2.3`). Without a tag, the executable displays `dev` while the `.app` metadata uses `1.0`. Release builds and uploads follow the project release instructions in [`AGENTS.md`](../AGENTS.md). The GitHub Actions workflow builds and packages tagged releases.

## Publish a release

Install and sign in to GitHub CLI once:

```sh
brew install gh
gh auth login
```

From a clean working tree with the intended version tag pointing at `HEAD`, run:

```sh
./scripts/release.sh v2.1.0
```

The script builds the tagged commit with the `macos-release` preset, packages that executable into the app and DMG, checks that the app version matches the tag, verifies the local DMG, pushes the current branch and tag, and waits for the existing GitHub Actions release checks. After they pass, it creates or updates the GitHub Release with the locally verified DMG, downloads the uploaded file, and compares SHA-256 hashes. The existing Actions workflow runs the project's registered tests; the release script does not run them locally.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| CMake cannot find Vulkan headers | Confirm `vulkan-headers` is installed and the Homebrew prefix is `/opt/homebrew` or `/usr/local`. |
| CMake cannot find `glslc` | Install `shaderc` and ensure the Homebrew `bin` directory is on `PATH`. |
| CMake cannot find MoltenVK | Install `molten-vk`; inspect `deps/vk_window_lib/cmake/MoltenVK.cmake` for supported discovery variables and paths. |
| The build uses stale dependency paths | Remove the affected build directory and configure it again. |
| The app cannot start due to MoltenVK | Re-run `brew install molten-vk` and use the packaging script for a self-contained `.app`. |
| GPU test cannot create a window | Run it in a logged-in macOS graphical session and confirm the Vulkan/MoltenVK runtime is available. |

For the dependency snapshot and update notes, see [`docs/VENDORED.md`](VENDORED.md). For drawing lifecycle, coordinates, text-cache rules, and error behavior, see the [application API](API.md) and [`vk_window_lib` API](../deps/vk_window_lib/docs/API.md).

---

## 简体中文

[English](#building-owlmonitor) · [简体中文](#简体中文)

本文介绍如何在 macOS 上配置、构建、运行现有检查并打包 OwlMonitor。项目及其随仓库提供的 `vk_window_lib` 仅支持 macOS。当前应用面向 Apple 芯片和 macOS 26.2 或更新版本。

## 环境要求

- Apple 芯片设备上的 macOS 26.2 或更新版本
- CMake 3.25 或更新版本
- Xcode Command Line Tools，以及支持 C++20 / Objective-C++20 的 Apple Clang
- Homebrew 软件包：`molten-vk`、`vulkan-headers` 和提供 `glslc` 的 `shaderc`

使用以下命令安装 Vulkan 工具链：

```sh
brew install cmake molten-vk vulkan-headers shaderc
```

GLFW Cocoa 源码与 `vk_window_lib` 随仓库放在 `deps/` 中，配置项目时不会下载依赖。CMake 会在标准 Homebrew 前缀 `/opt/homebrew` 和 `/usr/local` 下查找 Vulkan 头文件与 MoltenVK。

## 配置和构建

请在仓库根目录运行：

```sh
cmake --preset macos
cmake --build --preset macos
```

配置预设将构建目录设为 `build/macos`。请从仓库根目录运行可执行文件。

```sh
./build/macos/target/owl_monitor
```

默认配置会启用现有单元测试和输入测试。运行命令如下：

```sh
ctest --test-dir build/macos --output-on-failure
```

若要配置时不生成这些目标，请使用单独的构建目录：

```sh
cmake -S . -B build/app-only -DOWL_BUILD_TESTS=OFF
cmake --build build/app-only
```

`OWL_BUILD_GPU_TESTS` 是可选开关，用于启用 GPU 回读冒烟测试。它需要可用的 macOS 图形会话和 Vulkan 运行环境：

```sh
cmake -S . -B build/gpu-tests -DOWL_BUILD_GPU_TESTS=ON
cmake --build build/gpu-tests
ctest --test-dir build/gpu-tests --output-on-failure
```

## 构建选项与产物

| CMake 选项 | 默认值 | 作用 |
| --- | --- | --- |
| `OWL_BUILD_TESTS` | `ON` | 构建并注册现有单元测试与输入测试。 |
| `OWL_BUILD_GPU_TESTS` | `OFF` | 添加 GPU 回读冒烟测试。 |

应用由 `owl_monitor` 可执行文件、`owl_monitor_app` 静态目标和 `vk_window_lib::vk_window_lib` 组成。构建时由 `glslc` 将着色器编译为 SPIR-V，应用运行时不编译着色器。每个构建目录都把可执行文件与库写入各自的 `target/` 子目录。`macos-release` 预设设置 `CMAKE_BUILD_TYPE=Release`，使用 `build/macos-release`。

## 持续集成

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) 在每次推送到 `main` 和每个拉取请求上配置、构建并运行已注册的测试。可选的 GPU 测试需要交互式图形会话，因此 CI 不启用它。带标签的发布工作流（`.github/workflows/release.yml`）还会额外打包 DMG。仓库的 `.clang-format` 与项目刻意保留的控制流空行约定冲突，因此格式检查不作为 CI 门禁。

## 打包应用和 DMG

打包前先构建 Release 配置。打包脚本默认使用 `build/macos-release/target/owl_monitor`，也可用 `--binary <path>` 指定另一个构建的可执行文件。脚本会创建 `dist/OwlMonitor.app`。省略 `--app` 参数时还会创建 `dist/OwlMonitor.dmg`。如果 `dist/OwlMonitor.zip` 已存在，两种命令都会用新应用包更新归档。

```sh
cmake --preset macos-release
cmake --build --preset macos-release
./scripts/package_dmg.sh --app
./scripts/package_dmg.sh
```

脚本使用 Homebrew 提供的 MoltenVK 库。未设置 `CODESIGN_IDENTITY` 时会使用临时签名。若要使用 Developer ID 身份签名，请在打包命令中设置该值：

```sh
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" ./scripts/package_dmg.sh
```

应用版本取自最近的 Git 标签（`v0.2.3` 会变为 `0.2.3`）。没有标签时，可执行文件显示 `dev`，`.app` 元数据使用 `1.0`。发布构建与上传遵循 [`AGENTS.md`](../AGENTS.md) 中的项目发布规则。GitHub Actions 会为带标签的发布构建并打包。

## 发布版本

首次使用时安装并登录 GitHub CLI：

```sh
brew install gh
gh auth login
```

在工作区干净、目标版本标签指向当前 `HEAD` 时运行：

```sh
./scripts/release.sh v2.1.0
```

脚本用 `macos-release` 预设构建带标签的提交，用该可执行文件打包应用和 DMG，确认应用版本与标签一致，校验本地 DMG，推送当前分支和标签，并等待现有 GitHub Actions 发布检查完成。检查通过后，脚本会用本地已校验的 DMG 创建或更新 GitHub Release，再下载线上附件并比较 SHA-256。现有 Actions 工作流会运行项目已注册的测试；发布脚本不会在本地运行测试。

## 故障排查

| 现象 | 检查方式 |
| --- | --- |
| CMake 找不到 Vulkan 头文件 | 确认已安装 `vulkan-headers`，且 Homebrew 前缀为 `/opt/homebrew` 或 `/usr/local`。 |
| CMake 找不到 `glslc` | 安装 `shaderc`，并确认 Homebrew 的 `bin` 目录位于 `PATH` 中。 |
| CMake 找不到 MoltenVK | 安装 `molten-vk`；支持的发现变量和路径见 `deps/vk_window_lib/cmake/MoltenVK.cmake`。 |
| 构建使用旧的依赖路径 | 删除受影响的构建目录，然后重新配置。 |
| 应用因 MoltenVK 无法启动 | 重新运行 `brew install molten-vk`，并使用打包脚本制作包含所需库的 `.app`。 |
| GPU 测试无法创建窗口 | 在已登录的 macOS 图形会话中运行，并确认 Vulkan / MoltenVK 运行环境可用。 |

依赖快照和更新说明见 [`docs/VENDORED.md`](VENDORED.md)。绘制生命周期、坐标、文字缓存规则和错误行为见[应用 API](API.md)及 [`vk_window_lib` API](../deps/vk_window_lib/docs/API.md)。
