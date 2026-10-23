# visual_ui 图形库 API 手册

> 本文档来自并入 OwlMonitor 的 visual_ui 快照；路径相对仓库根目录，构建由 OwlMonitor 顶层 CMake 负责。

面向 Apple 芯片 macOS 的 Vulkan 图形库（macOS 上由 MoltenVK 落在 Metal 之上）。**声明与实现分离**：公开
C++ API 在 `src/visual_ui.hpp` 里（它在末尾包含公开的 `src/font.hpp`，两者一起安装）；内部声明按实现单元拆在
`src/context.hpp`、`src/platform_glue.hpp`，由 `src/visual_ui_internal.hpp` 收拢（都不随安装外传），实现按职责拆在
`src/context*.cpp`（设备 / 交换链 / 帧 / 纹理）、`src/vu_renderer.cpp`、`src/font.cpp`、`src/platform_glue.cpp`，全是纯 C++。只画图元、文字与图像，不管窗口、不管事件、
不管布局——窗口与输入由调用方直接调 glfw。

调用方包含 `src/visual_ui.hpp` 并链接静态库 `libvisual_ui.a`；Cocoa 只在实现单元里经 Objective-C 运行时的
C 接口访问，对外只以不透明 `void*` 句柄进出。

```cpp
// 任意调用方，只需包含公开 API，纯 C++ 即可
#include "visual_ui.hpp"
```

**工程里没有 Obj-C / Obj-C++ 文件。** 公开接口里没有一个 Obj-C 类型：`VulkanContext` / `Renderer` /
`FontRenderer` 的方法收发的都是 `vu::Rect`、`vu::Color` 这类 POD，再加上两个不透明句柄
（`VulkanContext::GetDevice` 的设备句柄与构造函数收的原生窗口句柄）。

公开名字全在 `namespace vu` 里，下文省略该前缀。工程概览、构建步骤与自测清单见
[`../README.md`](README.md)。

---

## 目录

1. [快速上手](#1-快速上手)
2. [坐标与像素](#2-坐标与像素)
3. [基础类型](#3-基础类型)
4. [`VulkanContext`](#4-vulkancontext)
5. [`Renderer`](#5-renderer)
6. [`FontRenderer`](#6-fontrenderer)
7. [窗口与图层](#7-窗口与图层)
8. [约束与陷阱](#8-约束与陷阱)

---

## 1. 快速上手

最小可运行的顺序如下。调用方是**纯 C++**，直接调 glfw：

```cpp
#include "visual_ui.hpp"

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <memory>

struct GlfwGuard
{
    GlfwGuard() : initialized(glfwInit() == GLFW_TRUE) {}
    ~GlfwGuard()
    {
        if (initialized)
            glfwTerminate();
    }
    bool initialized;
};

int main()
{
    GlfwGuard glfw;
    if (!glfw.initialized)
        return -1;

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    using WindowOwner = std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)>;
    WindowOwner window_owner(glfwCreateWindow(720, 420, "app", nullptr, nullptr),
                             &glfwDestroyWindow);
    GLFWwindow* window = window_owner.get();
    if (!window)
        return -1;

    // 字号就是物理像素，Retina 上要写点数的两倍
    float px_per_point = 1.0f;
    glfwGetWindowContentScale(window, &px_per_point, nullptr);

    // 构造即获取：建设备、命令队列与五条管线，并把 CAMetalLayer 挂到窗口的 contentView 上
    // （图层从此归上下文所有）。任何一步失败都抛 vu::Error
    vu::VulkanContext context((void*)glfwGetCocoaWindow(window));

    // 构造即建好字体，不预缓存任何字号
    vu::Renderer renderer(context);

    glfwShowWindow(window);

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        // 每帧把帧缓冲尺寸交给库
        int fb_w = 0, fb_h = 0;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        context.SetDrawableSize(fb_w, fb_h);

        if (!renderer.BeginFrame())
            continue;                            // 这一帧画不了（没有图层或取不到图像），跳过它

        // 画布尺寸就是帧缓冲的物理像素数
        renderer.DrawRect(vu::Rect{0, 0, renderer.GetPixelWidth(), renderer.GetPixelHeight()},
                          vu::color_gray_900);
        // 画文字前先缓存这句话里的每个字
        renderer.CacheText("Hello", 18.0f * px_per_point);
        renderer.GetFont().DrawText(24.0f, 24.0f, "Hello", vu::color_white,
                                    18.0f * px_per_point);

        renderer.EndFrame();
    }

    // 逆序析构：renderer -> context -> window -> GLFW
    return 0;
}
```

必须遵守的几点：

| 点 | 说明 |
| --- | --- |
| 实现来源 | 只包含 `visual_ui.hpp` 即可编译与使用；Vulkan 实现、Objective-C 运行时胶水与 `stb_truetype.h` 只在库内部（`visual_ui_internal.hpp` 收拢的内部头与各实现单元）出现，公开头不包含它们 |
| 窗口用 `GLFW_NO_API` | 不建任何图形上下文，画面由库的 `CAMetalLayer` 呈现 |
| 窗口句柄 | 交给 `VulkanContext` 的构造函数：第一个参数是 `glfwGetCocoaWindow` 的返回值，第二个 `transparent` 默认 `false`（传 `true` 开透明窗口）。传 `nullptr` 表示不挂图层，只建设备与管线 |
| `SetDrawableSize` | 每帧调一次，把 `glfwGetFramebufferSize` 的值给进来 |
| `BeginFrame` 的返回值 | 返回 `false` 时这一帧什么都不能画，必须跳过 |
| 失败怎么报 | 构造与资源获取失败一律抛 `vu::Error`（`std::runtime_error`）；调用方用错接口（帧没结束就再开一帧、画没预缓存的字、上传矩形越界）抛它的子类 `vu::UsageError`。没有错误码，也不会交出半成品对象 |

**构造顺序**：`glfwInit` → 建窗口 → `VulkanContext` 构造（建设备、管线并挂图层）→ `Renderer` 构造
（字体随之一并建好，无需单独调 `FontRenderer`；构造时**不预缓存任何字号**，字形只在 `CacheText` 时才进图集）。

**析构顺序**：声明的相反序即可——先建的 `context` 后析构，`renderer` 先析构。渲染器与 context 都不可拷贝，
也没有 `Shutdown()`：对象所有者负责释放，顺序为 `renderer` → `context` → 窗口 → GLFW。

构建时只需包含 `visual_ui.hpp`（库里的实现与调用方都是普通 C++，不必打开 `OBJCXX` 语言），并链上
`Cocoa`、`QuartzCore`、`Foundation` 与 MoltenVK。

---

## 2. 坐标与像素

**库里只有一套长度单位：帧缓冲的物理像素。** 没有设计像素，没有 DPI 缩放层，没有 `SetScale`。
`vu::Point` / `vu::Rect` 里的数字就是真实像素坐标，`DrawRoundedRect({10, 10, 100, 40}, ...)` 画出来的
矩形在帧缓冲上就是 100 像素宽。

坐标系原点在**窗口内容区左上角**，y 向下，与设计工具一致。

库替你做的只有两件事：

- **整数像素对齐**：矩形的四条边会各自取整到整数像素（`SnapRect`），左右边与上下边分别取整才能保住宽高。
  文字字形也一样落在整数像素上：字形按 1/4 像素的相位分别光栅化进图集，排版时按累计的笔位置选一个相位，
  所以非整数笔位置不需要靠采样插值来近似。代价是**做不了亚像素运动**——想让某个东西平滑地移动半个像素是
  不可能的，它的位置每次都会被吸到整数像素上（文字是吸到 1/4 像素，比图元细一档）。
- **裁剪空间映射**：着色器按 `GetPixelWidth()` / `GetPixelHeight()` 把像素坐标映射到整块帧缓冲；Vulkan 的 NDC 纵轴
  与像素坐标同向（都向下），所以这里不翻轴——这一点与 Metal 相反。

### 想按「点」排版就自己乘

`glfwGetWindowSize` 与 `glfwGetCursorPos` 给的都是**点**，`glfwGetFramebufferSize` 给的是**像素**。
要在 Retina 上按点排版（比如字号 18 点），自己乘一次即可：

```cpp
float px_per_point = 1.0f;
glfwGetWindowContentScale(window, &px_per_point, nullptr);

const float kS = px_per_point;
renderer.DrawRoundedRect(vu::Rect{40.0f * kS, 40.0f * kS, 200.0f * kS, 80.0f * kS}, 12.0f * kS,
                          vu::color_sky_400);
// 字号同样按像素给：CacheText / DrawText 的 font_size 都写在该屏的像素里
```

这个换算比放在应用里而不是库里，是因为它属于「这块屏的点换算成多少像素」这个布局决策，
而不是绘制决策。库只管把像素画对。

### 谁在读 DPI

| 环节 | 谁负责 | 什么时候 |
| --- | --- | --- |
| 帧缓冲像素尺寸 | **调用方**每帧 `glfwGetFramebufferSize` → `SetDrawableSize` | 每帧 |
| 图层的 `contentsScale` | 库自己在 `SetDrawableSize` 里读窗口的 backingScaleFactor | 每帧 |
| 画多大、字号多大 | **调用方**，上面的 `kS` | 你自己决定 |

所以窗口大小变化、甚至窗口在不同 DPI 的显示器之间移动，**画布的像素尺寸都会自动跟上**，这一点不需要你操心。

但要注意：`kS` 如果是启动时读一次就存下来的，把它从 2x 屏拖到 1x 屏之后它就不对了——画布像素数少了一半，
而你传给绘制的数字没变，于是 UI 看起来放大了一倍。要正确处理多显示器，挂
`glfwSetWindowContentScaleCallback` 在回调里重读 `px_per_point`，并用新的换算比重算布局。
`src/main.cpp` 只在启动时读一次，没有处理这个情况。

> 系统的 DPI 值并不直接可得：能拿到的只有 `backingScaleFactor` 这种整数倍率（1 或 2），
> 所以「点」是 macOS 自己的抽象，库不参与其中。

---

## 3. 基础类型

### `Point` / `Rect`

```cpp
struct Point
{
    float x, y;
    Point();                          // 原点
    Point(float x, float y);
    Point operator+(Point o) const;
};

struct Rect
{
    float x, y, w, h;                 // x y 是左上角，w h 是宽高
    Rect();                           // 空矩形
    Rect(float x, float y, float w, float h);
    static Rect FromSize(float w, float h);   // 原点 + 宽高

    Point GetTopLeft() const;
    float GetRight() const;           // x + w
    float GetBottom() const;          // y + h
    float GetCenterY() const;         // y + h * 0.5
    bool  Contains(float px, float py) const;   // 左闭右开
};
```

`Contains` 用左闭右开区间（`x <= px < x + w`），相邻矩形共享边时不会同时命中。

### `Color`

```cpp
struct Color { float r, g, b, a; };   // 分量范围 0 到 1

inline constexpr Color MakeColor(float r, float g, float b, float a);
```

混合模式是 **alpha 预乘**（`source = .one`，`destination = .oneMinusSourceAlpha`），着色器输出的也是预乘色，
所以半透明颜色叠加不会出现白边。

`Color` 的分量按 **sRGB 编码**给出；交换链是 sRGB 附件，混合发生在线性空间，五个片元着色器都先做
sRGB→线性再合成，所以纯色的观感与编码一致，而抗锯齿边缘与半透明的过渡都发生在线性光里。

**基础色**：`color_black`、`color_white`、`color_transparent`、`color_red`、`color_green`、`color_blue`、
`color_yellow`、`color_cyan`、`color_magenta`。

**色相阶**：命名规则 `color_<色相>_<阶调>`，阶调 50 最浅到 900 最深，全部不透明：

| 色相 | 可选键 |
| --- | --- |
| `blue` | 50 100 200 300 400 500 600 700 800 900 |
| `sky` | 同上 |
| `green` | 同上 |
| `amber` | 同上 |
| `orange` | 同上 |
| `red` | 同上 |
| `pink` | 同上 |
| `purple` | 同上 |
| `brown` | 同上（照 Material Design，Tailwind 没有棕色） |
| `gray` | 同上 |

**语义别名**：

| 名字 | 指向 |
| --- | --- |
| `color_primary` | `color_blue_500` |
| `color_success` | `color_green_500` |
| `color_warning` | `color_amber_500` |
| `color_danger` | `color_red_500` |
| `color_info` | `color_sky_500` |

### 几何辅助函数

纯数值计算，不碰图形接口，也不需要图形上下文。

```cpp
// 把四个圆角半径限制到不超过矩形尺寸的一半（原地修改引用参数）
inline void ClampRadii(float w, float h,
                       float& rad_tl, float& rad_tr, float& rad_br, float& rad_bl);

// 填出矩形对应的两个三角形，共 6 个顶点 12 个 float，写进 verts 数组
inline void FillQuadVerts(float* verts, Rect rect);
```

`ClampRadii` 的参数顺序是 `tl tr br bl`（左上、右上、右下、左下），**与后面 `Draw*Ex` 家族的参数顺序一致**。

> `ClampRadii` 用到 `fminf`，公开头文件自己包含了 `<cmath>`，调用方不需要额外包含什么。

---

## 4. `VulkanContext`

一个实例、一个设备、一条队列、五条管线与一条交换链，每帧一张命令缓冲。Cocoa 对象只在内部经 Objective-C
运行时的 C 接口访问，对外一律以不透明 `void*` 句柄进出。

大多数调用方**不需要直接用这个类**——`Renderer` 已经包好了。只有在需要绕过 `Renderer` 自己提交顶点与
uniform 时才用它。

```cpp
class VulkanContext
{
  public:
    // 构造即获取：建实例、设备、渲染通道与五条管线，并挂上 CAMetalLayer、建出 VkSurface 与交换链。
    // 任何一步失败都抛 vu::Error。native_window 为 nullptr 表示不挂图层（管线自检用）
    explicit VulkanContext(void* native_window = nullptr, bool transparent = false,
                           float content_scale = 0.0f);
    ~VulkanContext();                             // 释放全部 Vulkan 对象
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    void* GetDevice() const;                      // VkDevice
    void SetDrawableSize(int width, int height);  // 每帧把帧缓冲的设备像素尺寸交进来
};
```

**取交换链图像、开命令缓冲、分辨率、裁剪、五条绘制路径与纹理接口都已移进内部实现
（`VulkanContextImpl`）**，公开头文件里不再出现任何 Vulkan 类型，也不再暴露 `DrawShape` 这一类逐笔接口。
要用它们请走 `Renderer` 与 `FontRenderer`——它们是仅有的两个内部使用者。

### 方法说明

**`explicit VulkanContext(void* native_window = nullptr, bool transparent = false, float content_scale = 0.0f)`**
构造先建出实例；给了 `native_window` 就先挂上 `CAMetalLayer` 并建出 `VkSurface`，再挑一个图形队列族支持
present 的设备，建渲染通道与五条管线（矩形、阴影、线段、文字、图像），最后建交换链。交换链格式与 FIFO 呈现模式会在
构造时对照 surface 能力校验，不满足就抛 `vu::Error`，不会静默降级。着色器来自内嵌的 SPIR-V，没有运行期编译。

**任何一步失败都抛 `vu::Error`，抛出前已获取的部分都已释放**——所以不存在"建到一半的 context"。
各 Vulkan 句柄由 move-only 所有者管理；若构造中途失败，已完成成员的析构会按依赖顺序自动释放它们。

`native_window` 就是 `glfwGetCocoaWindow` 的返回值，交给构造函数后图层从此归上下文所有，每帧由内部同步
尺寸，随上下文一起释放。**没有单独的 `AttachToWindow`**：挂图层是构造的一部分。传 `nullptr` 则不挂图层，
只建设备与管线——管线自检（`test_pipeline`）用的就是这条路。

`content_scale` 是图层的内容倍率。**`0` 表示跟随显示器**（Retina 上是 2，交换链于是有两倍像素）；给 `1`
表示按点渲染，drawable 只有窗口点尺寸那么大，画面由合成器放大——显存与全屏带宽随之降到四分之一，代价是边缘
变软。它同时决定什么尺寸算「一像素」：绘制接口仍收物理像素，所以传 `1` 时一个点恰好一个像素，调用方自己的
`ks` 也要取 1，否则图形会画成两倍大。

`transparent` 为 `true` 时开透明窗口：图层不设 `opaque`，交换链改用非 OPAQUE 合成（依次取
`PRE_MULTIPLIED`、`POST_MULTIPLIED`、`INHERIT`，MoltenVK 通常只提供后两者），于是帧缓冲里 alpha 为 0 的地方
透出桌面。不透明窗口仍优先 `OPAQUE`——**MoltenVK 在 `OPAQUE` 下会把图层改回 opaque，所以透明窗口不能选它**。
**窗口本身也要透明**——glfw 侧在 `glfwCreateWindow` 之前加 `glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER,
GLFW_TRUE)`，要无边框再加 `glfwWindowHint(GLFW_DECORATED, GLFW_FALSE)`。默认 `false`，即原样的不透明窗口。

**`void SetDrawableSize(int width, int height)`**
每帧把窗口的帧缓冲尺寸（glfw 里就是 `glfwGetFramebufferSize`）交进来。库不自己去问窗口：窗口与视图的
几何信息会滞后一拍，实测在改变窗口尺寸后偶发拿到上一帧的旧值。

**其余入口都在内部实现里**
取交换链图像与命令缓冲（`BeginFrame`、`EndFrame`）、分辨率
（`SetResolution`、`SetScissor`）、五条绘制路径（`DrawShape`、`DrawShadow`、`DrawLine`、`DrawFont`、
`DrawImage`）以及单通道 / RGBA8 纹理接口（`CreateTextureR8`、`CreateTextureRGBA8` 等）都抽象在内部头的
`detail::IBackend` 接口上，`VulkanContextImpl` 是它的
唯一实现。公开头文件看不到它们，`Renderer` 与 `FontRenderer` 只依赖 `IBackend`、不依赖 `VulkanContextImpl`。
`VulkanContextImpl` 上另有 `AttachLayer(void*)`：从一块已建好的裸 `CAMetalLayer` 建出
`VkSurface` 并接管两者，离屏跑帧用它代替窗口；它同样抛 `vu::Error`。失败时旧的 surface/交换链已经被拆掉，
调用方应停止使用这个 context。`VulkanContextImpl`
不再依赖集中式 `Shutdown()`：各 Vulkan 句柄由 move-only 所有者管理，`VulkanContextState` 在释放其成员前
等待设备空闲，并按声明依赖的逆序析构。

---

## 5. `Renderer`

主要面向使用者的类，负责矩形、圆角、阴影、线段、文字、RGBA 图像与裁剪。所有坐标都是帧缓冲的物理像素。

```cpp
class Renderer
{
  public:
    // 构造即建好字体，不预缓存任何字号；字体建不出来就抛 vu::Error
    Renderer(VulkanContext& ctx, const char* font_path = nullptr,
             const FontConfig& font_config = {});
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool BeginFrame();
    void EndFrame();
    void AbortFrame();

    void DrawRect(Rect rect, Color c);
    void DrawRoundedRect(Rect rect, float radius, Color c);
    void DrawRoundedOutline(Rect rect, float radius, Color c, float thickness);
    void DrawRoundedRectEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                           Color c);
    void DrawRoundedOutlineEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                              Color c, float thickness);
    void DrawShadow(Rect rect, float radius, Color color, float spread);
    void DrawShadowEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl,
                      Color color, float spread);

    void DrawLine(Point from, Point to, Color c, float thickness = 1.0f);

    void SetScissor(Rect rect);
    void ClearScissor();

    Image CreateImage(int width, int height);
    void UpdateImage(Image& image, const void* pixels);
    void UpdateImage(Image& image, int x, int y, int width, int height, const void* pixels);
    void DrawImage(Rect rect, const Image& image, Color tint = Color{1, 1, 1, 1});

    void DrawText(Rect alignment_rect, const char* text, Color c, float font_size,
                  TextAlign align = TextAlign::Left, float line_spacing = 1.0f);
    void CacheText(const char* text, float font_size);
    void RemoveText(const char* text, float font_size);
    bool IsCached(const char* text, float font_size);
    bool ReleaseSize(float font_size);

    float GetPixelWidth() const;
    float GetPixelHeight() const;

    FontRenderer& GetFont();
};

// RGBA8 纹理：由 CreateImage 建出、UpdateImage 上传、DrawImage 绘制；可移动、不可拷贝
class Image
{
  public:
    Image();
    ~Image();
    Image(Image&&) noexcept;
    Image& operator=(Image&&) noexcept;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    bool IsValid() const;
    int GetWidth() const;
    int GetHeight() const;
};
```

### 构造与初始化

```cpp
Renderer(VulkanContext& ctx, const char* font_path = nullptr,
         const FontConfig& font_config = {});
```

`ctx` 由**调用方拥有**；渲染器内部持有后端的共享指针，所以 context 先析构也不会让渲染器悬垂（但图层与交换链随 context 消失，那之后不能再 `BeginFrame`）。图层与帧缓冲尺寸都由上下文管，渲染器不持有任何窗口或图层句柄。`font_config` 配置图集分辨率、每字号页数上限与字号缓存数上限，默认 1024 / 4 / 8。

**构造即建好字体**（`font_path` 为空时用平台候选字体），**不预缓存任何字号**；字体建不出来就抛
`vu::Error`，此时本对象不存在。**没有 `Init`，也没有 `Shutdown`**：析构函数释放字体映射与全部字号缓存。
**不再需要**单独调 `renderer.GetFont()` 去初始化字体。字形只在 `CacheText` 里才进图集。

### 帧

**`bool BeginFrame()`**
取这一帧的交换链图像与命令缓冲，开启渲染通道。返回 `false` 表示这一帧画不了（没有图层，或取不到交换链
图像），调用方 `continue` 跳过。**交换链重建、帧 fence 等待或命令缓冲 reset/begin 失败会抛 `vu::Error`**，
那属于获取失败，不再被静默跳过。

**`void EndFrame()`**
结束渲染通道、提交并呈现。命令缓冲结束、提交或呈现失败会抛 `vu::Error`；`VK_ERROR_OUT_OF_DATE_KHR` 与
`VK_SUBOPTIMAL_KHR` 只把交换链标脏，不抛异常。

**`void AbortFrame()`**
放弃当前帧：关掉渲染通道但不提交，丢弃本帧已记录的绘制。`Renderer` 的绘制入口在顶点缓冲扩容等失败时
会自动调它再重新抛出，所以捕获异常后上下文不会卡在“帧进行中”。`BeginFrame` 在一帧仍活动时会抛
`vu::Error`，防止嵌套开始。

**`float GetPixelWidth()` / `float GetPixelHeight()`**
帧缓冲的像素宽高，与 `VulkanContext` 内部记录的像素尺寸一致，每次 `BeginFrame` 刷新。**画布就是这么大**，
没有第二套坐标：往 `Rect{0, 0, GetPixelWidth(), GetPixelHeight()}` 里铺底色就能铺满整个窗口。
注意它在 `BeginFrame` 之前是 0。

### 矩形与圆角

四个 `Draw*Ex` 的半径参数顺序都是 **`tl tr br bl`**（左上、右上、右下、左下），与 `ClampRadii` 一致。

| 方法 | 说明 |
| --- | --- |
| `DrawRect(rect, c)` | 实心直角矩形（等价于四个半径都传 0） |
| `DrawRoundedRect(rect, radius, c)` | 四角同半径填充 |
| `DrawRoundedOutline(rect, radius, c, thickness)` | 四角同半径描边 |
| `DrawRoundedRectEx(rect, tl, tr, br, bl, c)` | 四角各自半径填充 |
| `DrawRoundedOutlineEx(rect, tl, tr, br, bl, c, thickness)` | 四角各自半径描边 |

半径会被 `ClampRadii` 夹到不超过宽高的一半，所以传超大值得到的是胶囊形而不是异常。

**`thickness` 参数是向内收的描边宽度**（描边矩形的外边界就是传入的 `rect`）。

### 阴影

```cpp
void DrawShadow(Rect rect, float radius, Color color, float spread);
void DrawShadowEx(Rect rect, tl, tr, br, bl, Color color, float spread);
```

阴影**向外**扩散 `spread` 个像素：顶点覆盖铺开后的那一大圈，再由 SDF 距离往里收。

- `spread <= 0` 或 `color.a <= 0` 时直接返回，不画。
- 阴影先 `SnapRect`，与主体共用一个对齐后的矩形，所以主体的描边能正好盖在阴影内圈上。
- **先画阴影再画主体**，顺序反了阴影会盖在卡片上面。

```cpp
renderer.DrawShadow(card, 16.0f, vu::MakeColor(0, 0, 0, 0.45f), 24.0f);
renderer.DrawRoundedRect(card, 16.0f, vu::MakeColor(1, 1, 1, 0.06f));
```

### 线段

```cpp
void DrawLine(Point from, Point to, Color c, float thickness = 1.0f);
```

线条方向任意：顶点流只是盖住整条线的轴对齐矩形（四周各多留一像素给抗锯齿），点到线段的距离在
`ui_line.frag` 里算，所以斜线、横线、竖线走的是同一条管线。

- `thickness` 是线的粗细，单位像素，线宽以两端点的连线为中心向两侧各扩一半。
- 端点不做像素对齐（`SnapRect` 只作用于矩形），斜线落点因此保持原样。
- `thickness <= 0` 或 `color.a <= 0` 时直接返回，不画。
- 每调一次是一笔绘制、6 个顶点；画一千条线就是一千次绘制调用，库内没有把多条线合成一批。

```cpp
renderer.DrawLine(vu::Point{20.0f, 40.0f}, vu::Point{180.0f, 120.0f},
                  vu::MakeColor(0.7f, 0.8f, 0.9f, 0.35f), 1.5f);
```

### 文本排版

```cpp
void DrawText(Rect alignment_rect, const char* text, Color c, float font_size,
              TextAlign align = TextAlign::Left, float line_spacing = 1.0f);
```

在 `alignment_rect` 里逐行绘制：`\n` 换行，行距是 `GetLineHeight(font_size) * line_spacing`（即
`(ascent + descent + lineGap) * line_spacing`，按字体自己的默认行距），每行按 `align`
（`TextAlign::Left` / `Center` / `Right`）在 `alignment_rect` 宽度内对齐，首行顶端贴着 `alignment_rect`
上边。当前实现不使用 `alignment_rect.h`；文字受 `SetScissor` 的裁剪区限制，但**不自动折行**——要折行得自己插 `\n`。
**文字里的每个字都必须先经 `CacheText` 预缓存过**，否则抛 `vu::UsageError`；抛出时本帧已经 `AbortFrame`，捕获后可以直接 `BeginFrame` 重来。
单行左对齐同样用 `GetFont().DrawText(...)`，同样要求预缓存。

### 预缓存（画文字之前必须做）

```cpp
void CacheText(const char* text, float font_size);
void RemoveText(const char* text, float font_size);
bool IsCached(const char* text, float font_size);
```

缓存单位是**一句话里的每个字**（逐码点，不是整行、也不是整句当成一个对象），支持增 / 删 / 查，且
**不同字号各自独立缓存**：

- `CacheText(text, font_size)` **增**：把 `text` 里的每个字按给定字号预光栅化进图集（每字缓存全部亚像素
  相位），之后 `DrawText` 才会画它们。整句话的像素拷贝攒成一批，只提交、等待一次。同一句话反复缓存是幂等的
  （图集里已有的跳过）。空串是空操作。
- `RemoveText(text, font_size)` **删**：把 `text` 里的每个字从缓存移除，之后 `DrawText` 遇到它们抛
  `vu::Error`。**删是按码点删的**：两句话共用的字会一起被删。图集里那几块像素不被立即回收，等整页被淘汰
  才腾出来。
- `IsCached(text, font_size)` **查**：`text` 里的每个字是否都已缓存；空串返回 `true`。
- `ReleaseSize(font_size)` **释放整个字号**：删掉该字号的图集缓存并返回 `true`；字号不存在，或仍有在飞帧
  采样它的图集时返回 `false`。

`font_size` 是物理像素字号，缓存按字号隔离：缓存了 18px 不意味着 24px 也能画。一个字号最多留
`FontConfig::max_pages`（默认 4）页图集：一页装满就再开一页，到上限后淘汰最久没用过、且没有被在飞帧采样过的
那一页（默认 1024 下每页 1 MB，一个字号最多 4 MB）。被淘汰的字下次需要重新 `CacheText`，否则 `DrawText`
又会抛。**同时最多保留 `FontConfig::max_size_caches`（默认 8）个字号缓存**，新字号进来时淘汰最久没用且可安全
释放的一个；也可以用 `ReleaseSize(font_size)` 主动释放。图集越小越省显存，但能装下的字形越少，也越早开始淘汰。

### 裁剪

```cpp
void SetScissor(Rect rect);
void ClearScissor();
```

裁剪是**动态状态**，单位是帧缓冲物理像素：设置之后，矩形、圆角描边、阴影、线段、文字与图像全部限制在
它与 drawable 的交集里，越界部分由 GPU 的 `vkCmdSetScissor` 精确裁掉（文字按像素裁，不会整字消失）。
`BeginFrame` 会把裁剪重置为整张图像，所以每帧要重新设置。矩形四条边先取整到像素，再夹到 drawable 范围；
宽或高为 0 的矩形会裁掉所有绘制。状态每帧只下发一次，只有矩形变化时才重发 `vkCmdSetScissor`。

```cpp
renderer.SetScissor(vu::Rect{16.0f, 48.0f, 320.0f, 200.0f});
renderer.DrawRect(vu::Rect{0.0f, 0.0f, 800.0f, 600.0f}, vu::color_sky_400);
renderer.ClearScissor();
renderer.DrawRect(vu::Rect{0.0f, 0.0f, 80.0f, 40.0f}, vu::color_amber_400);
```

### 图像

```cpp
Image CreateImage(int width, int height);
void UpdateImage(Image& image, const void* pixels);
void UpdateImage(Image& image, int x, int y, int width, int height, const void* pixels);
void DrawImage(Rect rect, const Image& image, Color tint = Color{1, 1, 1, 1});
```

`Image` 是一块 **RGBA8** 纹理，只可移动、不可拷贝，**必须比它所属的 `Renderer` 先析构**（纹理的
Vulkan 对象依赖渲染器背后的设备）。像素按 sRGB 编码给出，行优先、自上而下；纹理坐标 `(0,0)` 在左上、
`(1,1)` 在右下。`DrawImage` 把纹理铺进矩形，四条边和矩形图元一样取整到像素；`tint` 与纹理颜色在线性空间
相乘（默认白色不改变颜色），alpha 也相乘。透明纹素由 `ui_image.frag` 丢弃，输出的是预乘 alpha。

- `CreateImage` 的宽高必须大于 0，否则抛 `vu::UsageError`；失败（拿不到显存）抛 `vu::Error`。
- `UpdateImage` 上传整张或一块区域，矩形越界抛 `vu::UsageError`；这是同步上传，会等到拷贝自身完成，
  但只等可能仍在采样这张纹理的已提交帧，不排空整个队列。
- 从未 `UpdateImage` 过的纹理不会被采样（`DrawImage` 直接跳过），所以先上传再画。
- 同一块纹理想每帧画多次没问题；需要改像素时再调 `UpdateImage`，不要在采样它的帧中间反复改写。
- 没有 mipmap，也没有各向异性过滤：放大时是线性过滤，缩得很小时会有些许走样，需要清晰的缩放请在
  CPU 侧先缩好再上传。

```cpp
vu::Image icon = renderer.CreateImage(2, 2);
const uint32_t magenta[4] = {0xFFFF00FFu, 0xFFFF00FFu, 0xFFFF00FFu, 0xFFFF00FFu};
renderer.UpdateImage(icon, magenta);

if (renderer.BeginFrame())
{
    renderer.DrawImage(vu::Rect{32.0f, 32.0f, 64.0f, 64.0f}, icon);
    renderer.EndFrame();
}
```

### 取子对象

```cpp
FontRenderer& GetFont();
```

字体渲染器由 `Renderer` 拥有，一般不单独持有。

---

## 6. `FontRenderer`

基于 stb_truetype 的文本渲染器，**按字号缓存字形图集**。由 `Renderer` 持有，通过 `renderer.GetFont()` 取。

```cpp
class FontRenderer
{
  public:
    explicit FontRenderer(Renderer& renderer, const char* font_path = nullptr);
    ~FontRenderer();
    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    const char* GetFontPath() const;

    void  DrawText(float x, float y, const char* text, Color c, float font_size);
    void  CacheText(const char* text, float font_size);
    void  RemoveText(const char* text, float font_size);
    bool  IsCached(const char* text, float font_size);
    bool  ReleaseSize(float font_size);
    float GetTextWidth(const char* text, float font_size);
    void  GetLineMetrics(float font_size, float& ascent, float& descent);
    float GetLineHeight(float font_size);
};
```

### 构造与初始化

```cpp
explicit FontRenderer(Renderer& renderer, const char* font_path = nullptr,
                      const FontConfig& config = {});
```

字形缓存、图集打包与 `stb_truetype` 都藏在 `FontRenderer::Impl` 里，公开头只留声明，所以使用方不需要
`stb_truetype.h` 或 `sys/mman.h`。

构造即映射字体文件、建好 `stb_truetype` 信息，**不预缓存任何字号**。字体打不开或建不出来
就抛 `vu::Error`，本对象不存在。底层由 `Renderer` 拥有，一般不直接建它。

- `font_path`：字体文件路径。传 `nullptr`（默认）时按下面的候选表取第一个能打开的；传了路径就只用它，
  **打不开就抛，不会回退到别的字体**。`GetFontPath()` 给出实际打开的路径。

```cpp
vu::Renderer renderer(context);                                             // 用系统候选字体
vu::Renderer named(context, "/System/Library/Fonts/PingFang.ttc");          // 或者指定字体
```

字体由本机系统字体里按序尝试：

| 平台 | 尝试顺序 |
| --- | --- |
| macOS | `/System/Library/Fonts/PingFang.ttc`、`Hiragino Sans GB.ttc`、`STHeiti Light.ttc` |
| 其它 | `C:/Windows/Fonts/msyh.ttc`（微软雅黑） |

取第一个能读出来的。字号以 `int(font_size + 0.5)` 的整数像素值为 key 分别缓存；图集分辨率默认
`1024 x 1024`、一个字号最多 4 页，都由 `FontConfig` 配置。

每个字号的缓存是若干页 `1024 x 1024` 的 R8 图集加一组字形记录；一页就是 **1 MB**，一个字号默认最多 4 页。
字号缓存**默认最多同时保留 8 个**：新字号进来时淘汰最久没用且没有被在飞帧采样过的一个，所以每个字体渲染器的
图集显存上限默认是 8 × 4 MB = 32 MB；也可以用 `ReleaseSize(font_size)` 立即释放某个字号。

字体文件本身是**只读映射**进来的，不是读进内存：系统字体有 20 MB 上下，映射之后那些页是干净的文件页，
内存吃紧时内核能丢掉，与其它用同一字体的进程还共用页缓存。只读映射不可写，别去改 `DrawText` 之外的字体数据。

> 一页装满就再开一页，到 4 页上限后淘汰最久没用过的那一页，被淘汰的码点下次需要重新 `CacheText`。
> 只有在「4 页都到齐、又没有任何一页能淘汰」（都被在飞帧采样过）时，新码点才会暂时落到没有位图的
> 占位上：它仍然占着正确的宽度与行高（`stderr` 打一次警告），等有页腾出来再补上。

**字形图集建不出来会抛 `vu::Error`**，不会退化成空白字形——上面那条降级只针对"页数到上限且淘汰不掉"这个
正常情形。画一个新字号就再 `CacheText` 一次；没有两阶段初始化，也就没有"在同一个渲染器上重复 `Init` 换
字号"这回事。

### 绘制

```cpp
void DrawText(float x, float y, const char* text, Color c, float font_size);
```

- `x` 是这行的左边界。
- **`y` 是行顶，不是基线。** 基线由库算成 `y + ascent`。这与大多数 2D 库不同，请按「文本框左上角」理解。
- `text` 是 UTF-8，中英混排可以。相邻码点之间会加上字体 `kern` 表里的字距（只读 legacy `kern`；
  带 GPOS 的字体，例如中文字体，取不到值，字距为 0）。
- **每个字都必须先经 `CacheText` 预缓存过**：排版遇到没预缓存的字抛 `vu::UsageError`，而不是自动光栅化。
- **预缓存过、但字体表里没有的字画成 `.notdef`**（字体自己那个方框），并占该字形自己的 advance；`stderr` 不报错。
- 整串字形的顶点先按图集页分组攒进数组，每页一次上传一次提交（不是每字形一个 draw call）。
- 颜色按预乘 alpha 处理后才交给 context；不再有全局 alpha 相乘。

### 预缓存

```cpp
void CacheText(const char* text, float font_size);
void RemoveText(const char* text, float font_size);
bool IsCached(const char* text, float font_size);
bool ReleaseSize(float font_size);
```

`FontRenderer::CacheText / RemoveText / IsCached / ReleaseSize` 与 `Renderer` 上的同名入口是同一套：缓存单位是
**一句话里的每个字**（逐码点），增 / 删 / 查三个操作，外加按字号整体释放，不同字号各自独立缓存。`DrawText` 不会自己光栅化——
遇到没预缓存的字抛 `vu::UsageError`，所以**画一句话前先 `CacheText` 把它的字都缓存好**；同一个字可以跨帧、
跨颜色反复画。细节见上文 `Renderer` 的「预缓存」一节。

### 度量

```cpp
float GetTextWidth(const char* text, float font_size);
```

返回文本的渲染宽度，单位物理像素。逐码点累加 advance 与字距，**取整规则与排版完全一致**，所以量出来的就是
排出来的：拿它居中或画下划线都不会偏。
**它只读字体表的度量，不建图集、不碰 GPU**，量一个从没画过的字号也不会留下任何资源。

```cpp
void  GetLineMetrics(float font_size, float& ascent, float& descent);
float GetLineHeight(float font_size);
```

`GetLineMetrics` 取该字号的上下度量，都是**相对绘制位置 `y`** 的像素值，`ascent` 是 `y` 到基线的距离，
`descent` 是基线到行底的距离（已翻成向下为正）。`GetLineHeight` 是**自然行高**
`(ascent + descent + lineGap) * scale`，也就是该字体自己的默认行距（`lineGap` 是字体给的额外行距，
中文 UI 字体上通常不小）。排版多行时用它递推行距：

```cpp
// 先把要画的字都缓存起来，再逐行画
renderer.CacheText("中文字", 18.0f);

const float line_h = renderer.GetFont().GetLineHeight(18.0f);

for (int i = 0; i < n; ++i)
    renderer.GetFont().DrawText(24.0f, 24.0f + (float)i * line_h, lines[i], color, 18.0f);
```

### 覆盖率校正

图集里存的是像素的面积占比，它在线性空间里是**线性**的。直接拿它当线性空间的 alpha 用，混出来的字比主流
工具链更淡更细——因为那些工具链实际上是在 sRGB 编码值上混合的。片元着色器按文字的明暗方向把覆盖率校正
一次：深色字加粗、浅色字相反，校正后线性混合给出的亮度与 sRGB 空间混合一致，也就是主流看着的那个字重。

### 限制与注意

- **平面外码点（U+10000 以上）也参与排版**：字体里有的（带 format 12 的 cmap，例如 emoji 字体）就正常绘制，
  字体里没有的按 `.notdef` 走，宽度照算。**没有字体回退**——不会去另一款字体里找这个字形。
- **字距只读 legacy `kern` 表**：stb_truetype 不读 GPOS，所以拉丁字体（`kern` 与 GPOS 都带）有字距，
  而中文字体（通常只有 GPOS）没有。整形与连写（阿拉伯文、天城文这类）不做。
- **宽度与行高查询不建图集**：`GetTextWidth` / `GetLineMetrics` / `GetLineHeight` 只读字体表
  （`stbtt_ScaleForPixelHeight` 加 `stbtt_GetFontVMetrics` / `stbtt_GetCodepointHMetrics` /
  `stbtt_GetCodepointKernAdvance`），既不创建 R8 图集也不光栅化字形，所以布局阶段量宽度是纯 CPU 的事；
  图集只在 `CacheText` 预缓存的时候才建。
- **字号语义**：`font_size` 是 `(hhea ascent - descent)` 的高度，不是 em 高度。对上游标定过的字体（例如本机
  默认的 Hiragino Sans GB，`ascent - descent == unitsPerEm`）两者相等，其它字体（例如 SF、Arial）会差
  10% 上下。`font_size` 还会取整到整数像素。
- **字号缓存有上限，页内淘汰按 LRU**：最多同时保留 8 个字号缓存，超出时淘汰最久没用且没有被在飞帧采样过
  的整个字号；单个字号内部再按 4 页的 LRU 淘汰，挑最久没用过、且没有被在飞帧采样过的那一页。被淘汰的码点
  需要重新 `CacheText`。

> 文本入口：`FontRenderer::DrawText`（屏幕坐标，单行）、`Renderer::DrawText`（矩形，多行 + 对齐 +
> 行距），以及 `CacheText` / `RemoveText` / `IsCached`（按句增删查，按字缓存）。画之前必须 `CacheText`，
> 否则 `DrawText` 抛 `vu::UsageError`。

---

## 7. 窗口与图层

### 调用方的完整启动流程

```cpp
#include "visual_ui.hpp"

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

glfwInit();

glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);   // 不建图形上下文，渲染全走 Vulkan
glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
GLFWwindow* window = glfwCreateWindow(720, 420, "app", nullptr, nullptr);

// 构造即获取：建设备、命令队列与五条管线，并挂上 CAMetalLayer、建出 VkSurface 与交换链
// （图层从此归上下文所有）
vu::VulkanContext context((void*)glfwGetCocoaWindow(window));

// 构造即建好字体，不预缓存任何字号
vu::Renderer renderer(context);

glfwShowWindow(window);
```

### 每帧只交接一个数

```cpp
while (!glfwWindowShouldClose(window))
{
    glfwPollEvents();

    int fb_w = 0, fb_h = 0;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);   // 权威的帧缓冲像素尺寸
    context.SetDrawableSize(fb_w, fb_h);

    if (!renderer.BeginFrame())
        continue;

    // ... 绘制 ...

    renderer.EndFrame();
}
```

### 为什么尺寸是调用方给的

`CAMetalLayer.drawableSize` 决定了 drawable 的像素尺寸，macOS 上它**不会**自己跟着窗口变（没有
`autoResizeDrawable` 这个属性，那是 iOS 的）。库必须每帧把它设对，而库面临两个选择：

| 来源 | 结果 |
| --- | --- |
| 库自己去读窗口与视图的几何信息（`[view bounds]` × `backingScaleFactor`） | **不可靠**。实测在 `glfwSetWindowSize` 之后偶尔仍读到上一帧的旧尺寸，5 次里有 1 次出现整屏滞后的画布 |
| 调用方把 `glfwGetFramebufferSize` 给进来 | 每次都对，5 次 × 6 轮全部与 glfw 报的一致 |

所以交接这一个数。它只有一行，而且就是最直接的 glfw 调用。

拿到 drawable 之后，交换链尺寸优先取 surface 报回的 `currentExtent`；它为零或未定义时（MoltenVK 会这样）
才用 `SetDrawableSize` 传入的值，并按 surface 的上下限夹住。库报出的 `GetPixelWidth` / `GetPixelHeight` 就是
交换链实际建出来的尺寸，所以即使传入值与 drawable 没对上，报出去的和画进去的仍一致。

### 退出顺序

```cpp
// GlfwGuard 与 WindowOwner 已在此前建立，且都早于此作用域中的对象声明。
{
    vu::VulkanContext context((void*)glfwGetCocoaWindow(window));
    vu::Renderer renderer(context);

    while (...) { /* 绘制 */ }
}
// 作用域结束：renderer -> context；外层随后自动释放 window -> GLFW。
```

不需要任何显式清理调用：`context` 与 `renderer` 随作用域按**声明的相反序**析构，图层与所有 Vulkan 对象
由 RAII 所有者按依赖顺序释放。GLFW 窗口与 GLFW 全局状态也分别由窗口所有者和作用域守卫释放。

### 之前那层胶水提供的其他东西，现在怎么办

被删掉的 `src/platform/` 里除了挂图层，还包了几件 glfw 的琐事，这些在调用方直接调就行：

| 原来 | 现在 |
| --- | --- |
| `PlatformSetup()`（把工作目录钉到可执行文件目录） | 删掉。库用绝对路径找系统字体，不依赖工作目录 |
| `PlatformCreateMainWindow` | `glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API)` + `glfwCreateWindow` |
| `PlatformShowWindow` | `glfwShowWindow` + `glfwFocusWindow` |
| `PlatformWorkArea` | `glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), ...)` |
| `PlatformSystemDarkMode` | 没人用，删掉 |
| `PlatformShowError`（原生弹窗） | `fprintf(stderr, ...)`。要原生弹窗就自己写，它是应用的事 |
| `PlatformGuard` / `WindowGuard` | 作用域守卫管理 `glfwInit` / `glfwTerminate`，`unique_ptr` 管理 `glfwCreateWindow` / `glfwDestroyWindow` |
| `MouseInWindow` | `glfwGetCursorPos` 拿到点，乘上 `glfwGetWindowContentScale` |

---

## 8. 约束与陷阱

### 硬性约束

| 约束 | 原因 |
| --- | --- |
| **全工程纯 C++** | 建 `CAMetalLayer` 与 VkSurface 要用 Cocoa，但经 Objective-C 运行时的 C 接口（`objc_msgSend` 等）访问，所以没有 `.mm`，也不需要 Obj-C++ 前端 |
| `stb_truetype.h` 不随公开头外传 | 字形缓存与 `stbtt_fontinfo` 都在 `FontRenderer::Impl` 里，`stb_truetype` 只在 `font.cpp` 展开（`STBTT_STATIC` + `STB_TRUETYPE_IMPLEMENTATION`），公开头与安装包都不含它；构建期生成的 `visual_ui_spirv.h` 只归 `context_device.cpp` |
| 需要 Vulkan 工具链 | `brew install molten-vk vulkan-headers shaderc`：MoltenVK 提供设备，`glslc` 在构建期把 `src/visual_ui_shaders.h` 里的 GLSL 编成 SPIR-V |
| 非 ARC | Cocoa 对象一律交给 RAII 的 `ObjcRef` 持有：`Set` 时 `retain`、析构或 `Reset` 时 `release`，全经运行时发消息；实现里不再出现手写的 `retain` / `release` |
| 资源由持有它的类型释放 | Vulkan 句柄由 move-only 所有者持有；`BufferAllocation` 负责缓冲、内存与映射，`AtlasTexture` 负责图集 image / memory / view / 描述符集。`VulkanContextState` 在成员析构前等待设备空闲，各所有者按依赖顺序释放；`FontRenderer` 持有字体只读映射，文件描述符、Objective-C 引用、GLFW 生命周期与窗口也由 RAII 所有者管理 |
| `void*` 只留给 C 边界 | `GetDevice` 的设备句柄与构造函数收的原生窗口句柄；库内部一律用具体类型（例如字形纹理用 `AtlasTexture`，不再用 `void*` 句柄） |
| 链接 `Cocoa`、`QuartzCore`、`Foundation` 与 MoltenVK | 挂图层、读窗口缩放与建表面要用到 `NSWindow` / `NSView` / `CAMetalLayer`；安装包由包配置里的 `find_library` 找回 MoltenVK |
| 交换链格式固定 `B8G8R8A8_SRGB` + FIFO | 构造时查询 surface 支持的格式、呈现模式与队列 present 支持，不满足就抛 `vu::Error`；不会静默换成别的格式或模式 |
| 非线程安全 | context、renderer 与 `FontRenderer` 的调用（含 `CacheText` 的纹理上传）必须在同一线程串行进行，库内部没有加锁 |
| 帧不可嵌套 | `BeginFrame` 在一帧仍活动时抛 `vu::UsageError`；绘制失败（含 `DrawText` 缺字形）会自动 `AbortFrame`，调用方捕获异常后可直接开始下一帧 |

### 帧失败与放弃

`DrawRect` / `DrawShadowEx` / `DrawLine` / `DrawText` / `DrawImage` 在顶点缓冲扩容失败、或 `DrawText` 遇到没预缓存的字时会先调
`AbortFrame()` 再重新抛出（缺字形抛 `UsageError`，资源失败抛 `Error`），当前帧的渲染通道被关掉但不提交；
下一帧 `BeginFrame` 会重建该槽位可能已点亮的同步对象。因此捕获后不需要手动清理帧状态。`CacheText` 在帧中间
也可能因建纹理失败而抛，但它不改帧的录制状态；要不要放弃这一帧由调用方决定。

在 `BeginFrame` / `EndFrame` 之外调绘制接口会被静默丢弃；Debug 构建第一次发生时会往 `stderr` 打一行提示。

### push constant 结构与 GLSL 各写一遍，改一边必须同步改另一边

形状的 uniform 在 `src/context_internal.hpp` 里与 `src/visual_ui_shaders.h` 里对应着色器的 `push_constant` 块中各有一份：

- **C++ 侧**：`src/context_internal.hpp` 里的 `PushRect` / `PushShadow` / `PushLine` / `PushText` / `PushImage`（用 `context.hpp` 的 `Vec2` / `Vec4`，
  分别对齐 8 与 16 字节）。它们都以一段 `resolution` 开头，与 GLSL 块的第一项对应。
- **GLSL 侧**：`src/visual_ui_shaders.h` 里 `ui_rect.frag` 等各段源码中的
  `layout(push_constant, std430) uniform Push` 块。

**字段顺序、类型与对齐必须完全一致。** C++ 侧靠 `static_assert` 钉住偏移，GLSL 侧按 std430 规则排布；
改了 C++ 侧不改 GLSL 侧，编译照样通过，渲染会静默错乱。内部头的这些结构体（`UiRect` 等）不含
`resolution`，上下文在推送前补上头部。

半径取用顺序是 `右下、右上、左下、左上`（与 `RoundedBoxDistance` 配套），而 C++ 公开接口一律用
`tl tr br bl`，这个转换在 `DrawRectImpl` 里完成。

### 着色器错误在构建时就会暴露

GLSL 在构建期由 `glslc` 编成 SPIR-V，写错了构建直接失败；运行期没有任何编译步骤，只有 `vkCreateShaderModule`。
五个片元着色器共用的 `RoundedBoxDistance` / `SegmentDistance` / `SrgbToLinear` 定义在 `visual_ui_shaders.h` 的 `ui_common` 段里，
构建期由 `ExtractShaders.cmake` 注入到各自 `#version` 之后，不需要在每个着色器里各抄一份。
想看设备与管线是否真能建起来，跑 `ctest` 里的
`visual_ui_pipeline_test`：它真建 Vulkan 设备、把内嵌的 SPIR-V 交给它并建起五条管线，但不建窗口、不挂图层，
所以不会弹出窗口。

### 顶点数据走每帧一份的常驻缓冲

所有顶点都写进每帧一份的宿主可见缓冲，一笔接一笔地挤在一起。缓冲装不下时就地换一块更大的（容量至少翻倍），
换下来的那块要等这个槽位的 fence 在下一轮被等待过之后才销毁——本帧已记下的命令仍引用着它。
`DrawShape` / `DrawShadow` / `DrawLine` 各只有 6 个顶点，文字则可能一次上千个；容量会稳定在峰值水位上，
不会每帧都换。

### 零尺寸的东西不要画

- 空矩形、零厚度描边、零 spread 阴影请自己先判掉，或者依赖库里的早退（阴影有，描边没有）。

### 长度单位不要混

**绘制接口全收物理像素，这是全程唯一一套坐标。** 容易混的是别人给的数：

- `glfwCreateWindow` 的宽高是**点**，`glfwGetMonitorWorkarea` 返回的也是点；`glfwGetWindowSize` 与
  `glfwGetCursorPos` 同样是点，而 `glfwGetFramebufferSize` 是像素。前两者要拿来做布局，先乘上
  `glfwGetWindowContentScale`；后者直接交给 `SetDrawableSize`。
- **`content_scale` 小于显示器倍率时，`glfwGetFramebufferSize` 不再等于 drawable 尺寸**：它按显示器倍率算，
  1x 渲染时会是 drawable 的两倍。这时把 `glfwGetWindowSize` 的**点**乘上自己的倍率交给 `SetDrawableSize`。

### `Renderer::GetPixelWidth()` / `GetPixelHeight()` 依赖已开始的帧

它由 `BeginFrame` 记下的帧缓冲尺寸得到，`BeginFrame` 之前是 0。

### 画不了亚像素运动

`SnapRect` 会把四条边吸到整数像素上，所以一个矩形不可能停在 x = 10.5。做平滑滚动、淡入位移动画时得知道
这一点：位置只在整数像素之间跳。字号的光栅化同样是整数像素（`int(font_size + 0.5)`），所以相邻的两个字号如果
差不到 1 像素会命中同一个图集。

---

## 附：文件布局与构建

```
src/visual_ui.hpp              公开头：公开 C++ API（连它 include 的 font.hpp 与颜色头一起安装）
src/font.hpp                   FontRenderer 的声明，由 visual_ui.hpp 在末尾包含，随公开头一起安装
src/color.hpp                  公开头：Color 与 MakeColor，随公开头一起安装
src/color_palette.hpp          公开头：调色板常量，随公开头一起安装
src/context.hpp                Vulkan 后端声明：IBackend、VulkanContextImpl、VulkanContextState、AtlasTexture 与 Vulkan 句柄 RAII，不安装
src/context_internal.hpp       context 拆分后共用的颜色格式、push constant 结构与 Vulkan 助手，不安装
src/renderer_internal.hpp      从一个已有后端直接建 Renderer（测试用），不安装
src/platform_glue.hpp          Objective-C 运行时桥与 AutoreleasePool 的声明，不安装
src/visual_ui_internal.hpp     内部头：收拢上述内部头，外加共享的 SnapRect 与 UTF-8 解码助手，不安装
src/context.cpp                Vulkan 后端：VulkanContext 转发壳、构造/析构、窗口图层与 drawable 尺寸
src/context_device.cpp         Vulkan 后端：实例/设备/渲染通道/管线与每帧资源
src/context_swapchain.cpp      Vulkan 后端：交换链的建立、校验与拆解
src/context_frame.cpp          Vulkan 后端：每帧录制、提交、顶点缓冲、裁剪与五条绘制入口
src/context_texture.cpp        Vulkan 后端：字形图集纹理、在飞判定与批量上传
src/renderer.cpp               绘图前端：矩形、圆角框、阴影、线段、文字、裁剪与图像入口
src/font.cpp                   文字渲染：字形光栅化、图集打包与 stb_truetype 实现（FontRenderer::Impl）
src/platform_glue.cpp          Objective-C 运行时桥
src/visual_ui_shaders.h        七份 GLSL 与公共 ui_common 段的源；构建期提取并编成 visual_ui_spirv.h
cmake/ExtractShaders.cmake     把各段 GLSL 从上面的头里提取成临时文件并注入 ui_common，交给 glslc
cmake/EmbedSpirv.cmake         把编好的 SPIR-V 包成 visual_ui_spirv.h
docs/API.md                    这份手册
src/main.cpp                   最小示例，纯 C++，直接调 glfw
tests/                         单元测试、管线自检、离屏跑帧、像素读回、字体自检与文字像素
deps/stb_truetype.h            实现依赖，只在 font.cpp 展开，不随安装外传
deps/glfw/                     窗口与输入（GLFW 3.4 源码）
```

实现拆在 `src/context*.cpp`（设备 / 交换链 / 帧 / 纹理）、`src/vu_renderer.cpp`、`src/font.cpp`、
`src/platform_glue.cpp`，声明拆在对应的 `src/context.hpp`、`src/platform_glue.hpp`、`src/font.hpp`
（`Renderer` 的声明留在公开头 `visual_ui.hpp`），全是纯 C++，不需要 Obj-C++ 前端；使用方 TU 只编译公开头里的
声明与细小的内联访问器。
安装后得到 `lib/` 下的 `libvisual_ui.a` 与 `include/visual_ui/` 下的 `visual_ui.hpp`、`font.hpp`、`color.hpp`、
`color_palette.hpp`（`context.hpp`、`context_internal.hpp`、`platform_glue.hpp`、`visual_ui_internal.hpp` 不安装；
`stb_truetype.h` 与生成的 `visual_ui_spirv.h` 也不随安装外传）。安装包里的目标只写 `MoltenVK::MoltenVK` 这个名字，包配置会用 `find_library` 找回真实库，所以装到别的前缀也能链接。

构建与测试：

```sh
cmake --preset macos
cmake --build --preset macos          # 产物 target/libvisual_ui.a、target/visual_ui（示例）与生成的 visual_ui_spirv.h
ctest --test-dir build-macos          # 单元测试 + 管线自检 + 离屏跑帧 + 像素读回 + 字体自检 + 文字像素
cmake --install build-macos           # 装静态库、四个公开头（visual_ui.hpp/font.hpp/color.hpp/color_palette.hpp）与 find_package 用的包
```
