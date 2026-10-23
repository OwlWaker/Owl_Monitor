# Visual UI

> 这部分文档来自并入 OwlMonitor 的 visual_ui 快照；路径相对仓库根目录，构建由 OwlMonitor 顶层 CMake 负责。
> This documentation comes from the visual_ui snapshot merged into OwlMonitor; paths are relative to the repository root and the build is driven by OwlMonitor's top-level CMake.

Apple 芯片 macOS 上的 Vulkan 图形库（macOS 上由 MoltenVK 落在 Metal 之上）。**声明与实现分离**：公开 C++ API 在 [`src/visual_ui.hpp`](../../src/visual_ui.hpp) 与它包含的颜色头里，内部类型在 [`src/visual_ui_internal.hpp`](../../src/visual_ui_internal.hpp) 里，实现按职责拆成 `context*.cpp` / `vu_renderer.cpp` / `font.cpp` / `platform_glue.cpp`，使用方包含公开头并链接静态库；**全工程纯 C++，没有 Obj-C / Obj-C++ 文件**。附一个最小示例。这一层只管把图元、文字与 RGBA 图像画到交换链图像上——没有布局引擎，没有控件，没有面板。

逐项接口说明见 [`docs/API.md`](API.md)。

## 快速开始

```sh
# 依赖：Vulkan 工具链（MoltenVK 是 macOS 上唯一的 Vulkan 实现，glslc 把着色器编成 SPIR-V）
brew install molten-vk vulkan-headers shaderc

# 构建（预设见 CMakePresets.json，产物落在 target/）
cmake --preset macos && cmake --build --preset macos

# 跑示例（⌘⌥P 切换鼠标穿透，按 Esc 退出）与测试
target/visual_ui
ctest --test-dir build-macos --output-on-failure
```

## 用法

- 调用方包含 `visual_ui.hpp` 并链接静态库（`target/libvisual_ui.a`）：实现按职责拆成多个单元（context 再按设备 / 交换链 / 帧 / 纹理拆开），只在库里各编译一次，不再每个 TU 各编一份，所以使用方的编译量远小于从前的单头文件形态。
- **里里外外都是纯 C++**：Cocoa 的对象（`NSWindow`、`NSView`、`CAMetalLayer`）由实现单元（`platform_glue.cpp` 与 `context.cpp` 的图层挂接）经 Objective-C 运行时的 C 接口访问（`objc_msgSend` + `objc_getClass` + `sel_registerName`），所以构建时不打开 `OBJCXX` 语言，也不需要 Obj-C++ 前端。链接时需要 Cocoa、QuartzCore 与 Foundation 系统框架，外加 MoltenVK。
- 公开头**不再包含** `stb_truetype.h`：`FontRenderer` 的字形缓存与图集结构都藏在 `Impl` 里，`stb_truetype` 只在 `font.cpp` 展开一次，安装包只装四个公开头；构建期生成的 `visual_ui_spirv.h` 只归 `context_device.cpp`。
- 公开名字位于 `namespace vu`；Vulkan 头、Objective-C 运行时头、`CoreGraphics/CGGeometry.h` 与 `stb_truetype.h` 只归内部头（`visual_ui_internal.hpp`）与实现单元，使用方的 TU 完全不需要看见它们。

```cpp
// 调用方 —— 纯 C++ 即可
#include "visual_ui.hpp"
```

[`src/main.cpp`](../../src/main.cpp) 是完整示例，骨架如下（纯 C++，直接调 glfw）：

```cpp
#include "visual_ui.hpp"
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <memory>

struct GlfwGuard
{
    GlfwGuard() : initialized(glfwInit() == GLFW_TRUE) {}
    ~GlfwGuard() { if (initialized) glfwTerminate(); }
    bool initialized;
};

int main()
{
    GlfwGuard glfw;
    if (!glfw.initialized)
        return -1;

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    using WindowOwner = std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)>;
    WindowOwner window_owner(glfwCreateWindow(800, 500, "visual_ui example", nullptr, nullptr),
                             &glfwDestroyWindow);
    GLFWwindow* window = window_owner.get();
    if (!window)
        return -1;

    // 构造即获取：建出设备、命令队列与五条管线，并把 CAMetalLayer 挂到窗口的 contentView 上。
    // 任何一步失败都抛 vu::Error
    vu::VulkanContext context((void*)glfwGetCocoaWindow(window));
    vu::Renderer renderer(context);

    while (!glfwWindowShouldClose(window))
    {
        int fb_w = 0, fb_h = 0;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        context.SetDrawableSize(fb_w, fb_h);

        if (!renderer.BeginFrame())
            continue;

        renderer.DrawRoundedRect(vu::Rect{80, 80, 400, 160}, 24.0f, vu::color_sky_400);
        renderer.EndFrame();
    }

    // 逆序析构：renderer -> context -> window -> GLFW
    return 0;
}
```

## 能力

逐项的用法、约束与陷阱见 [`docs/API.md`](API.md)，这里只列有什么。

- **图元**：矩形、四角半径各异的圆角矩形与描边、向外淡出的阴影、方向任意的线段；圆角、描边与线宽都在 SDF 片元着色器里算，带一像素抗锯齿。坐标就是帧缓冲的物理像素，没有缩放层。→ [矩形与圆角](API.md#矩形与圆角)、[阴影](API.md#阴影)、[线段](API.md#线段)
- **裁剪**：`SetScissor(Rect)` / `ClearScissor()` 设一个像素坐标的裁剪矩形，之后所有图元、文字与图像都由 GPU 的 `vkCmdSetScissor` 精确裁掉越界部分；`BeginFrame` 每帧重置为整张 drawable。→ [裁剪](API.md#裁剪)
- **图像**：`CreateImage` 建一块 RGBA8 纹理，`UpdateImage` 上传像素，`DrawImage` 把纹理画进矩形并可与 tint 相乘；像素按 sRGB 编码，着色器转线性后按预乘 alpha 输出。→ [图像](API.md#图像)
- **文本排版**：`Renderer::DrawText(Rect, ...)` 在矩形里逐行绘制，`\n` 换行，可按左 / 中 / 右对齐；不自动折行。→ [文本排版](API.md#文本排版)
- **文字**：stb_truetype 动态字形图集，UTF-8 中英混排；`CacheText` 按句把每个字预缓存进图集，画之前必须预缓存；字形按 1/4 像素相位光栅化，字距取 legacy `kern`，覆盖率按明暗方向校正一次。→ [`FontRenderer`](API.md#6-fontrenderer)
- **文字缓存（增删查）**：`CacheText(text)` 缓存一句话里的每个字，`RemoveText(text)` 删，`IsCached(text)` 查，不同字号独立缓存；`DrawText` 只画预缓存过的字，未缓存就抛 `vu::Error`。字号缓存最多同时保留 8 个，最久没用的会被淘汰，也可以用 `ReleaseSize` 主动释放。→ [预缓存](API.md#预缓存画文字之前必须做)
- **着色器**：七份 GLSL 与公共函数段都写在 `src/visual_ui_shaders.h` 里，构建期编成 SPIR-V 内嵌，运行期没有编译。→ [文件布局与构建](API.md#附文件布局与构建)
- **窗口与图层**：库不做窗口，也不认识 glfw；挂上 `CAMetalLayer` 后每帧只有 `SetDrawableSize` 一次交接，可开透明窗口让桌面透出来。→ [窗口与图层](API.md#7-窗口与图层)
- **依赖**：GLFW 3.4 与 stb_truetype 在 `deps/`，Cocoa 系是系统框架；Vulkan 头、MoltenVK 与 `glslc` 需 Homebrew 提供。→ [构建](#构建)

## 目录

| 路径 | 内容 |
|---|---|
| `src/visual_ui.hpp` | **公开头**：公开 C++ API（包含颜色头），会被安装 |
| `src/color.hpp` | **公开头**：`Color` 与 `MakeColor`，会被安装 |
| `src/color_palette.hpp` | **公开头**：调色板常量，会被安装；单独包含也可用 |
| `src/visual_ui_internal.hpp` | **内部头**：Vulkan 后端、`IBackend` 接口、Objective-C 胶水与共享几何 / UTF-8 助手，不安装 |
| `src/context_internal.hpp` | **内部头**：context 拆分后共用的颜色格式、push constant 结构与 Vulkan 助手 |
| `src/renderer_internal.hpp` | **内部头**：从一个已有后端直接建 `Renderer`（测试用），不安装 |
| `src/context.cpp` | **Vulkan 后端**：`VulkanContext` 转发壳、构造/析构、窗口图层与 drawable 尺寸 |
| `src/context_device.cpp` | **Vulkan 后端**：实例/设备/渲染通道/管线与每帧资源 |
| `src/context_swapchain.cpp` | **Vulkan 后端**：交换链的建立、校验与拆解 |
| `src/context_frame.cpp` | **Vulkan 后端**：每帧录制、提交、顶点缓冲、裁剪与五条绘制入口 |
| `src/context_texture.cpp` | **Vulkan 后端**：字形图集纹理、在飞判定与批量上传 |
| `src/renderer.cpp` | **绘图前端**：矩形、圆角框、阴影、线段、文字排版、裁剪与图像入口 |
| `src/font.cpp` | **文字渲染**：字形光栅化、图集打包与 stb_truetype 实现（全在 `FontRenderer::Impl`） |
| `src/platform_glue.cpp` | **Objective-C 运行时桥** |
| `docs/API.md` | **API 手册**：每个公开类与方法的用法、约束与陷阱 |
| `src/visual_ui_shaders.h` | **七份 GLSL 着色器的源码**（唯一的源）与公共函数段；构建期提取成临时文件交给 `glslc` |
| `cmake/ExtractShaders.cmake` | 把 GLSL 从上面的头文件里提取成临时文件并把 `ui_common` 注入到片元着色器；`cmake/EmbedSpirv.cmake` 再把 SPIR-V 包成 `visual_ui_spirv.h` |
| `src/main.cpp` | 最小示例，纯 C++，直接调 glfw |
| `tests/` | 六个自动化测试：纯函数单元测试、管线自检（真编译着色器、建五条管线）、离屏跑帧（一块裸 `CAMetalLayer` 走多缓冲路径、缓冲扩容、帧放弃与交换链重建）、像素读回（断言着色器实际输出的颜色）、字体自检（真设备上光栅化字形图集，覆盖缓存增删查、上限淘汰、度量、字距、缺字与图集淘汰）、文字与图元像素（真字形 + 真读回，断言对齐落点、行距分段、圆角描边颜色、裁剪区内外、RGBA 图像与 tint，以及缺字形后帧可重开、`Renderer` 可比 context 活得久）；都不开窗口 |
| `deps/` | GLFW 3.4 源码（只做窗口与输入）与 `stb_truetype.h` |

## 构建

- 需要 Apple 芯片的 Mac 与 CMake 3.25 以上。
- 需要 Vulkan 工具链：`brew install molten-vk vulkan-headers shaderc`（MoltenVK 是 macOS 上唯一的 Vulkan 实现，`glslc` 用来把着色器编成 SPIR-V）。
- Xcode Command Line Tools（clang）即可，不需要 Xcode 的 Metal Toolchain 组件。
- 全是纯 C++，不需要 Obj-C++ 前端。实现拆在 `context*.cpp`（设备 / 交换链 / 帧 / 纹理）、`renderer.cpp`、`font.cpp`、`platform_glue.cpp` 里编译成静态库，使用方 TU 只编译公开头里的声明与那些细小的内联访问器。
- 非 APPLE 平台直接 `FATAL_ERROR`：只保证 Apple 芯片的 macOS。
- VS Code 里跑任务 `build with CMake`，或手动：
  ```
  cmake --preset macos && cmake --build --preset macos
  ```
- 跑测试：
  ```
  ctest --test-dir build-macos --output-on-failure
  ```
- 装到本地再给别人用：
  ```
  cmake --install build-macos --prefix <前缀>
  ```
  之后在别的工程里 `find_package(visual_ui REQUIRED)` 并链接 `visual_ui::visual_ui`。装出去的包带 `lib/` 下的 `libvisual_ui.a` 与 `include/visual_ui/` 下的四个头：`visual_ui.hpp`、它末尾 include 的 `font.hpp`、`color.hpp`、`color_palette.hpp`；静态库自己带着 Cocoa 系框架的链接需求，MoltenVK 由包配置里的 `find_library` 找回，使用方不必手动补，也不需要把 Vulkan 头目录带进自己的编译（公开头不含 Vulkan 类型）。`context.hpp`、`platform_glue.hpp`、`visual_ui_internal.hpp` 不安装；生成的 `visual_ui_spirv.h` 只归实现单元，也不随安装外传。
- 示例与测试都编译开了 `-Wall -Wextra -Wpedantic -Wshadow`；`tests/` 里的六个目标默认一起建，可用 `-DVISUAL_UI_BUILD_TESTS=OFF` 关掉，`-DVISUAL_UI_BUILD_EXAMPLE=OFF` 可只留头文件与安装规则。
- 没有 CMake 的话，可以用 Homebrew（`brew install cmake`）、官网安装包，或者 `python3 -m pip install --user cmake`。

## 运行

```
target/visual_ui
```

示例窗口是一个透明、无边框、置顶覆盖层，顶部止于菜单栏下方、底部盖到显示器底边（Dock 区域也在画面内），整屏画下雨特效：每条雨丝用 `Renderer::DrawLine` 画成一段斜线，密度、方向、速度、粗细与颜色由 `RainConfig` 给定，横向飘出一侧会从另一侧回来，落出底边后从顶部重新下落。条数由 `density` 乘画面面积得出并夹在 80..360，每调一次 `DrawLine` 是一笔绘制。示例不锁帧，帧率由垂直同步决定（实测 60 fps），drawable 用 `kRenderScale = 1`（按点渲染，合成器负责放大），实测进程足迹 88 MB、其中 IOSurface 14 MB。鼠标穿透关闭时窗口四周画 2 点（2×ks 像素）绿边，开启时只剩雨丝。⌘⌥P 切换穿透，Esc 退出。启动时 stderr 上的 ⌘⌥P 提示是有意打印的演示输出，不是遗留调试代码。

## 自测清单

纯函数、管线自检、离屏跑帧、像素读回、字体自检与文字像素都有自动化测试（`ctest --test-dir build-macos`）；窗口画面没有自动对比，改动后照着过一遍：

- 雨丝铺满整个窗口（从菜单栏下方到显示器底边，含 Dock 区域），斜向下落、出画后从顶部重新出现；Retina 下按 `ks` 缩放后粗细与长度成比例
- 斜线边缘干净：线宽 1 像素附近不发虚，斜线没有台阶状硬边（覆盖率在 SDF 里算）
- 鼠标穿透关闭时窗口四周有 2 点（2×ks 像素）绿边；开启时只剩雨丝，点击落到下层窗口
- ⌘⌥P 在其它应用聚焦时也能切换穿透；Esc 退出
- 跑 `ctest --test-dir build-macos`，纯函数、管线自检、离屏跑帧、像素读回、字体自检与文字像素六样都应通过

## 平台与硬件要求

- **单线程使用**：库内部没有加锁，context、renderer 与字体缓存的调用必须串行。

- **硬门槛是一块能用的 Vulkan 设备，没有降级路径。** macOS 上 Vulkan 只有 MoltenVK，拿不到设备时构造 `VulkanContext` 就抛 `vu::Error`。
- 五条管线（矩形、阴影、线段、文字、图像）在 `VulkanContext` 的构造函数里建好，着色器来自内嵌的 SPIR-V，没有运行期编译这一步。
- 逐像素透明走的是预乘 alpha 混合（`src = ONE`、`dst = ONE_MINUS_SRC_ALPHA`），着色器输出的就是线性预乘颜色，两者配套。清屏是全透明，底色由调用方自己铺。
- 交换链与渲染通道的颜色格式固定为 `B8G8R8A8_SRGB`（与 Metal 侧的 `BGRA8Unorm_sRGB`、与 `CAMetalLayer.pixelFormat` 同一布局），交换链请求 2 张图像（双缓冲；surface 的上下限不允许时按上下限夹住），呈现模式是 `FIFO`（垂直同步）。sRGB 附件让混合发生在线性空间：`vu::Color` 分量按 sRGB 编码给出，五个片元着色器先转线性再合成、输出线性预乘色，硬件写回时自动编码成 sRGB。
- 字形图集是 `VK_FORMAT_R8_UNORM` 的设备本地图像，CPU 侧改写经一块宿主机可见的中转缓冲拷进去；改写前只等那些可能仍在采样它的已提交帧（每块纹理记着每个帧槽的最后一次采样提交号），拷完等上传自己的一块 fence：不再排空整个队列，于是新增字形不会连带等掉队列里其它无关的工作。
- 用到的能力只有图形管线、单通道字形图集 / RGBA8 图像纹理与缓冲到图像的拷贝：没有计算着色器、没有 MSAA（抗锯齿在 SDF 里算），图元就是 6 个顶点一次 `vkCmdDraw`；裁剪用动态 `vkCmdSetScissor`，只在矩形变化时重发。
- `BeginFrame` 只在**这一帧画不了**时返回假（context 没挂图层，或取不到交换链图像），调用方跳过这一帧；交换链重建失败、命令缓冲的 reset/begin/end 失败，以及 `EndFrame` 的提交或呈现失败，都会抛 `vu::Error`。

## 设计约束

- **公开名字必须留在 `namespace vu` 里。** Apple 框架头会拉进 `MacTypes.h`，那里定义了 `Point` 与 `Rect`；内部头在全局作用域包含 Apple 的头，公开名字放入 `vu` 以避免冲突。**不要**把 Apple 的头包含进 namespace。
- **全工程纯 C++。** 建 `CAMetalLayer` 与 VkSurface 要用 Cocoa，但实现单元经 Objective-C 运行时的 C 接口（`objc_msgSend`、`objc_getClass`、`sel_registerName`）访问，所以没有 `.mm`，也不需要 Obj-C++ 前端；代价是选择器都是字符串，写错了只在运行期表现为消息没人应答。
- **非 ARC。** Cocoa 对象一律交给 RAII 的 `ObjcRef` 持有：`Set` 时 `retain`、析构或 `Reset` 时 `release`，全经运行时发消息；实现里不再出现手写的 `retain` / `release`。
- **资源由持有它的类型负责释放。** Vulkan 句柄由 move-only 所有者持有；缓冲、分配内存与映射组成一个 `BufferAllocation`，图集资源由 `AtlasTexture` 持有。`VulkanContextState` 声明顺序表达依赖关系，并在成员析构前等待设备空闲；不再依赖集中式 `Shutdown()` 清理 Vulkan 句柄。`FontSizeCache` 拥有图集页，`FontRenderer` 拥有字体只读映射；Objective-C 引用、文件描述符、GLFW 生命周期和窗口也由 RAII 所有者管理。
- **push constant 结构体与 GLSL 各写一遍**：C++ 侧的 `PushRect` / `PushShadow` / `PushText` / `PushImage` 在 `src/context_internal.hpp` 里（`context.hpp` 里的 `UiRect` / `UiShadow` / `UiText` / `UiImage` 与其对应），GLSL 侧在 `src/visual_ui_shaders.h` 里对应着色器的 `push_constant` 块中。**改一边必须同步改另一边**，字段顺序、类型与对齐都要一致；`context_internal.hpp` 里的 `static_assert` 钉死了 C++ 侧的偏移，GLSL 侧按 std430 规则排布。
- 着色器在构建期由 `glslc` 编成 SPIR-V：写错了会在构建时失败，而不是启动时。
- 平台只保证 Apple 芯片的 macOS：`CMakeLists.txt` 在非 APPLE 上直接 `FATAL_ERROR`。

## 代码约定

- 注释写在被注释对象上方；正文里可以用 `=` 与 `-`，不用 `/* */`，不写行尾注释。注释语言按目录分：`src/` 用中文，`cmake/` 与两个 `CMakeLists.txt` 先写中文若干行、再跟一段对应的英文，`tests/` 两种都有。
- 4 空格缩进、列宽 105（与 `.clang-format` 的 `ColumnLimit` 一致）、指针左对齐（`Type* name`）；所有大括号一律另起一行；`public:` / `private:` 缩进 2 格。
- 命名：类型、成员函数与自由函数一律帕斯卡（`Renderer`、`DrawRoundedRectEx`、`MakeColor`）；成员变量尾下划线（`pixel_width_`），公开结构体字段不带下划线（`Rect::x`）。
- 常量分两类：作用域内的标量与字符串常量用 `k` 加帕斯卡（`kColorFormat`），调色板用 `color_` 加蛇形（`color_sky_400`）。
- GLSL 里自定义的函数用帕斯卡命名（`RoundedBoxDistance`），与 C++ 侧对应的结构与段用同一套名字（`PushRect`、`ui_rect.frag`）。
- 局部变量不写 `const`；不用 `auto` 推导，类型写全；不新开 namespace（除了库自己那一个）。
- 指针：持所有权一律交给 `std::unique_ptr`（多所有者用 `std::shared_ptr`），资源只在构造智能指针那一处被 `new` 出来，不写 `delete`；`malloc` / `mmap` 这类非 `new` 的资源用带自定义删除器的 `unique_ptr`（`FreeDeleter`、`MappedFileDeleter`）接管；非 owning 用 `T*` / `T&`。
- `void*` 只留给真正的 C 边界：`GetDevice` 的设备句柄与 `VulkanContext` 构造函数的原生窗口句柄；库内部一律用具体类型（例如字形纹理用 `AtlasTexture`，不再用 `void*` 句柄）。
- include 交给 clang-format 自动分组排序，不手工维护顺序。
- 格式的唯一真源是仓库根的 `.clang-format`，改完代码跑一遍 clang-format。**当前对齐的是 clang-format 23.1.2**：include 的分组顺序与函数指针强转的写法（`(id(*)(id,SEL))` 还是 `(id (*)(id,SEL))`）会随版本变，换版本后先 `diff` 复核再提交。
- **注释文字由人写，格式化不碰**（`ReflowComments: false`）：自动重排会把 `cmake/` 那边成对的中英两行混到同一行，也会折坏 `src/` 里的中文行。所以**加注释要自己换行**，不能指望 clang-format 帮你折。
