# Third-Party Dependencies

English | [中文](#中文)

This directory holds only the third-party sources that are compiled together with the project; building does not require network access.

| Path | Version | Source | Upgrade method |
| --- | --- | --- | --- |
| `glfw/` | GLFW 3.4.0 | https://github.com/glfw/glfw (tag `3.4`) | Start from the source of the target version, keep the current trimmed scope and Cocoa fixes, and update this table as well |

The repository keeps only the Cocoa backend, public sources, and licenses that the macOS build needs. The GLFW CMake targets are maintained by this project. The installation package bundles the static library built from this GLFW and propagates the link through `vk_window_lib::vk_window_lib`. The local Cocoa fix lives in `glfw/src/cocoa_window.m`, where the maximum width and maximum height can be set separately. When updating GLFW, check whether upstream already supports this behavior.

Text layout and rasterization use the system CoreText and CoreGraphics.

See `glfw/LICENSE.md` for the GLFW license.

## Verified Toolchain

The table below records the toolchain versions verified locally in this repository. After upgrading Homebrew dependencies, rebuild and run the desktop demo following [Building and Installing: Build](../docs/BUILDING.md#build).

| Component | Verified version |
| --- | --- |
| macOS | 27.3 |
| Xcode / Apple clang | 27.2 / 21.0.0 |
| CMake | 4.5.1 (project minimum requirement 3.25) |
| MoltenVK | 1.4.2 |
| Vulkan-Headers | 1.4.363.0 |
| Shaderc (glslc) | 2026.4 |

---

## 中文

[English](#third-party-dependencies) | 中文

本目录只放随工程一起编译的第三方源码，构建不需要联网。

| 路径 | 版本 | 来源 | 升级方式 |
| --- | --- | --- | --- |
| `glfw/` | GLFW 3.4.0 | https://github.com/glfw/glfw（tag `3.4`） | 以目标版本源码为基线，保留当前的裁剪范围和 Cocoa 修正，并同步更新本表 |

仓库只保留 macOS 构建所需的 Cocoa 后端、公共源码和许可证。GLFW 的 CMake 目标由本项目维护。安装包附带这份 GLFW 的静态库并从 `vk_window_lib::vk_window_lib` 传递链接。Cocoa 的本地修正位于 `glfw/src/cocoa_window.m`，最大宽度和最大高度可分别设置。更新 GLFW 时检查上游是否已支持该行为。

字体排版和光栅化使用系统 CoreText 与 CoreGraphics。

GLFW 许可证见 `glfw/LICENSE.md`。

### 验证过的工具链

下表记录本仓库做过本地验证的工具链版本。升级 Homebrew 依赖后，按 [构建与安装](../docs/BUILDING.md#构建) 重新构建并运行桌面示例。

| 组件 | 验证版本 |
| --- | --- |
| macOS | 27.3 |
| Xcode / Apple clang | 27.2 / 21.0.0 |
| CMake | 4.5.1（项目最低要求 3.25） |
| MoltenVK | 1.4.2 |
| Vulkan-Headers | 1.4.363.0 |
| Shaderc（glslc） | 2026.4 |
