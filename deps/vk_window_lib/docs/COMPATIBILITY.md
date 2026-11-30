# Versioning and Compatibility Policy

English | [中文](#中文)

## Version Numbers

Public versions are defined in [`include/vk_window_lib/version.hpp`](../include/vk_window_lib/version.hpp):

| Name | Purpose |
| --- | --- |
| `VK_WINDOW_LIB_VERSION_MAJOR` | Major version |
| `VK_WINDOW_LIB_VERSION_MINOR` | Minor version |
| `VK_WINDOW_LIB_VERSION_PATCH` | Patch version |
| `vk_window_lib::kVersion` | Numeric version |
| `vk_window_lib::kVersionString` | Version string |

The numeric macros are the single source for the version; `kVersionString` is derived from them. Version numbers stay consistent with the CMake package version. See the [changelog](../CHANGELOG.md) for release notes.

## Version Change Rules

| Change type | Rule |
| --- | --- |
| Add a compatible interface | Minor version |
| Change behavior without changing signatures | Minor version, with migration notes |
| Break source compatibility | Major version |
| Fix defects only | Patch version |
| Deprecate a public interface | Keep for at least one minor version |

Source compatibility is maintained within a major version. Binary ABI compatibility across minor versions is not promised, because static library ABI also depends on the compiler, the standard library, and build options; callers should recompile with a compatible toolchain.

## Deprecated Interfaces

Deprecation markers in public headers use the macros from `version.hpp`:

```cpp
VK_WINDOW_LIB_DEPRECATED("use NewFunction instead")
void OldFunction();
```

A deprecated interface is kept for at least one minor version, and migration guidance is provided in `CHANGELOG.md` and the API documentation. No public interface is currently deprecated; the first deprecation will add an annotation and a changelog entry.

## Public Scope

The public API includes:

- Headers under `include/vk_window_lib/`.
- The `vk_window_lib::vk_window_lib` target exported through CMake.

Files under `src/`, including `src/vulkan/validation.hpp` and `src/vulkan/test_hooks.hpp`, are internal implementation details.

## Threading and Error Contracts

| Topic | Contract |
| --- | --- |
| Main thread | Window creation, event loops, drawing, fonts, textures, and resource resizing run serially on the main thread by default; `Application::Wake` is the exception |
| Event loop | Calling `PollEvents` or `WaitEvents` from a thread other than the creating thread throws `UsageError` |
| Device loss | Exposed through `GraphicsDeviceStatus::Lost` or `IsUsable()`; old windows and textures are not migrated automatically |
| Cross-device textures | Throws `UsageError` while recording `DrawTexture` |
| Resource limits | When the event queue capacity, texture size, or font atlas budget is exceeded, the call is rejected or a clear error is raised |

Recommended recovery flow for device loss:

1. Stop using the old device, windows, and textures.
2. Destroy the old windows.
3. Create new windows with `WindowOptions` that carries no `device`.
4. Check that `GetGeneration()` changed, and recreate textures and font caches.

## Compatibility Checklist

Before each release, check:

- [ ] Read the capabilities and usage conventions in `CHANGELOG.md`.
- [ ] Search public headers for `VK_WINDOW_LIB_DEPRECATED`.
- [ ] Confirm that device-loss paths use only `GraphicsDeviceStatus` and `IsUsable()`, and do not rely on migrating the old device.
- [ ] Recompile and run your own GPU readback or screenshot tests.
- [ ] For multi-window programs, check that the event queue is cleared on every iteration and that its capacity is sufficient.

---

## 中文

[English](#versioning-and-compatibility-policy) | 中文

### 版本号

公开版本定义在 [`include/vk_window_lib/version.hpp`](../include/vk_window_lib/version.hpp)：

| 名称 | 用途 |
| --- | --- |
| `VK_WINDOW_LIB_VERSION_MAJOR` | 主版本 |
| `VK_WINDOW_LIB_VERSION_MINOR` | 次版本 |
| `VK_WINDOW_LIB_VERSION_PATCH` | 补丁版本 |
| `vk_window_lib::kVersion` | 数值版本 |
| `vk_window_lib::kVersionString` | 版本字符串 |

数值宏是版本号的唯一来源，`kVersionString` 由它们派生。版本号与 CMake 包版本保持一致。各次发布的变更见[更新日志](../CHANGELOG.md)。

### 版本变更规则

| 变更类型 | 规则 |
| --- | --- |
| 增加兼容接口 | 次版本 |
| 修改行为但不改签名 | 次版本，写迁移说明 |
| 破坏源码兼容 | 主版本 |
| 仅修复缺陷 | 补丁版本 |
| 废弃公开接口 | 保留至少一个次版本 |

主版本内保持源码兼容。跨次版本不承诺二进制 ABI 兼容，因为静态库 ABI 还受编译器、标准库和构建选项影响；调用方应使用兼容工具链重新编译。

### 弃用接口

公开头文件中的弃用标记使用 `version.hpp` 中的宏：

```cpp
VK_WINDOW_LIB_DEPRECATED("use NewFunction instead")
void OldFunction();
```

弃用接口至少保留一个次版本，并在 `CHANGELOG.md` 和 API 文档中给出迁移方式。当前没有公开接口被弃用；首次弃用时会添加标注和更新日志条目。

### 公开范围

公开 API 包括：

- `include/vk_window_lib/` 下的头文件。
- 通过 CMake 导出的 `vk_window_lib::vk_window_lib` 目标。

`src/` 下的文件是内部实现细节，包括 `src/vulkan/validation.hpp` 和 `src/vulkan/test_hooks.hpp`。

### 线程与错误契约

| 主题 | 约定 |
| --- | --- |
| 主线程 | 窗口创建、事件循环、绘图、字体、纹理和资源调整默认在主线程串行执行；`Application::Wake` 例外 |
| 事件循环 | 非创建线程调用 `PollEvents` 或 `WaitEvents` 抛 `UsageError` |
| 设备丢失 | `GraphicsDeviceStatus::Lost` 或 `IsUsable()` 暴露；旧窗口和纹理不会自动迁移 |
| 跨设备纹理 | 在 `DrawTexture` 录制时抛 `UsageError` |
| 资源上限 | 事件队列容量、纹理尺寸、字体图集预算等超限时拒绝调用或产生明确错误 |

恢复设备丢失的推荐流程：

1. 停止使用旧设备、窗口和纹理。
2. 销毁旧窗口。
3. 用不带 `device` 的 `WindowOptions` 创建新窗口。
4. 检查 `GetGeneration()` 改变，并重新创建纹理和字体缓存。

### 兼容性检查清单

每次发布前建议检查：

- [ ] 阅读 `CHANGELOG.md` 的能力和约定。
- [ ] 搜索公开头文件中的 `VK_WINDOW_LIB_DEPRECATED`。
- [ ] 确认设备丢失路径只使用 `GraphicsDeviceStatus` 和 `IsUsable()`，不依赖旧设备迁移。
- [ ] 重新编译并运行自己的 GPU 回读或截图测试。
- [ ] 多窗口程序检查事件队列是否每轮清空，容量是否足够。
