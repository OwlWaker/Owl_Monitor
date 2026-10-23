# 示例窗口说明（`src/main.cpp`）

`src/main.cpp` 是唯一可执行程序，也是窗口与主循环的示例。它直接调 glfw，并承担本库不做的
平台相关行为：建窗、几何、鼠标穿透与主循环。代码里的注释压成一行，细节都记在这里，改窗口
行为前先读这一节。

## 窗口 hint 与它们真正在做什么

| hint | 作用 | 为什么 |
| --- | --- | --- |
| `GLFW_CLIENT_API = GLFW_NO_API` | 不建任何图形上下文 | 渲染全走 Vulkan（MoltenVK 落在 Metal 上），glfw 只做窗口与输入 |
| `GLFW_DECORATED = GLFW_FALSE` | 无边框 | 覆盖层不需要标题栏 |
| `GLFW_TRANSPARENT_FRAMEBUFFER = GLFW_TRUE` | 透明帧缓冲 | 让窗口背景透出桌面；必须配合 `VulkanContext` 的 `transparent=true`（图层不设 opaque、交换链走预乘合成）才生效 |
| `GLFW_MOUSE_PASSTHROUGH = GLFW_TRUE` | 鼠标穿透 | 窗口不再接收鼠标事件，点与拖都落到它下面的窗口或桌面上。初始即开启，所以启动后的帧不画绿色边框 |
| `GLFW_FLOATING = GLFW_TRUE` | 置顶 | 窗口浮在普通窗口之上，不会被别的窗口盖住 |
| `GLFW_RESIZABLE = GLFW_FALSE` | 见下 | 不止是禁缩放 |
| `GLFW_VISIBLE = GLFW_FALSE` | 先隐藏 | 挪到菜单栏下方再显示，避免先闪到默认位置 |

### `GLFW_RESIZABLE = GLFW_FALSE` 的真实含义

这条 hint 不只是禁缩放。glfw 建窗时会把 `NSWindowCollectionBehavior` 写成
`FullScreenPrimary | Managed`，而 `Managed` 的含义正是"参与 Mission Control 与 Exposé"——
那会让这个铺满屏幕的覆盖层在 Mission Control 里被当成普通窗口平铺。

设成不可缩放后，glfw 只写 `FullScreenNone`，三个互斥位（`Managed`/`Transient`/`Stationary`）
全为空，于是按窗口层级回落：浮动层级对应 `Transient`，即"被 Exposé 隐藏"。这就是覆盖层
在 Mission Control / Exposé 里不出现在平铺窗口中的原因。

## 窗口几何

- 菜单栏高度 = 工作区上沿 − 显示器上沿，两者同为屏幕坐标的点；工作区下沿排除了 Dock 区域，这里只取上沿。
- 窗口高度取 `mode->height - menu_bar`，于是顶部从菜单栏下方开始、底部到显示器底边，Dock 区域也在画面内。
- 窗口位置取 `(mon_x, mon_y + menu_bar)`，即菜单栏下方、显示器左侧。

## 缩放与渲染倍率

`kRenderScale` 决定 drawable 有多少像素：

- `1.0f`（当前）：按点渲染，drawable 与窗口点尺寸相同（本机 1710×1074），画面由合成器放大到面板分辨率。
  显存与全屏带宽约为 2x 的四分之一，代价是雨丝与绿边边缘略软。
- `2.0f`：Retina 原生，drawable 3420×2148，边缘锐利，显存约四倍。

它同时是绘制单位：`ks = kRenderScale`，雨丝的长度、速度、粗细、绿边宽度都乘它。不要再用
`glfwGetWindowContentScale` 取 `ks`——那是显示器的倍率，1x 渲染时会让图形画成两倍大。同理，drawable 尺寸要用
`glfwGetWindowSize` 的**点**乘 `kRenderScale`，而不是 `glfwGetFramebufferSize`（后者也按显示器倍率算）。

注意 `content_scale` 只改 drawable 像素数，不改窗口的点尺寸；窗口仍铺满菜单栏以下到底边。

## 画面内容

整屏是下雨特效：每条雨丝是一个 `RainDrop`，用 `Renderer::DrawLine` 画成一段斜线，头在下、尾在上。

外观与运动都由 `RainConfig` 给，改它一处就够了：

| 字段 | 含义 |
| --- | --- |
| `density` | 每百万点面积画多少条雨丝（默认 86）；实际条数再夹到 `min_drops`..`max_drops`（默认 80..360） |
| `direction` | 与竖直方向的夹角，单位为度，正数向右倾（默认 6），`direction_jitter` 是每条额外的 ±抖动（默认 2） |
| `min_speed` / `max_speed` | 速度范围，点/秒（默认 900..2200） |
| `min_thickness` / `max_thickness` | 粗细范围，点（默认 0.8..1.7） |
| `color` | 雨丝颜色；`a` 是最不透明那条的不透明度，每条再乘一个 0.3..1 的随机系数 |

长度不在 `RainConfig` 里，固定为 28..124 点。除了颜色与条数，其余字段都在雨丝生成时取值，改完要重建
（重新启动，或改变窗口尺寸触发 `ResetRain`）；`color` 每帧现读，改了对在飞的雨丝也立即生效。

条数上限同时压住每帧的绘制次数：每调一次 `DrawLine` 就是一笔绘制，360 条即每帧 360 次绘制调用。

横向位置在 `UpdateRain` 里按画面宽度取模：雨丝从一侧飘出去就从另一侧回来。少了这一步，向右倾的雨丝
会把左下角留成一块宽约 `tan(direction) × (height + length)` 的空三角——就是"雨进来的一侧下方没有雨"。

鼠标穿透关闭时，窗口四周再画一圈 2 点（2×ks 像素）绿色描边；开启时只剩雨丝，背景保持透明。

`Press Command-Option-P to toggle mouse passthrough.` 是有意打印的提示，不是调试残留。

## 主循环

- 每帧把窗口点尺寸乘 `kRenderScale` 后交给 `context.SetDrawableSize`，图层据此把 drawable 做成那么大。
- 雨丝每帧都在动，所以每帧都重绘，没有“画面没变化就跳过”的分支。帧间隔取 `glfwGetTime` 的差，
  上限掐到 0.1 秒，免得窗口被挂起后雨丝一次跳很远。
- **不锁帧，帧率由交换链的 FIFO 垂直同步决定**：`EndFrame` 的 present 与下一帧的 acquire 都等显示刷新，
  实测稳定 60.0 fps、CPU 6.3% 单核（1x 渲染、12 秒窗口、`ps -o cputime` 差值）。主循环里没有任何
  `glfwWaitEventsTimeout` 或 sleep。
- 参考数据（同样的测量方法）：60 fps 下 1x 为 6.3%、2x 为 8.2–8.9%；30 fps 约 4.8–5.3%。帧率是 CPU 的主要
  系数，渲染倍率只影响显存（IOSurface 57 → 14 MB）。
- 早先按目标帧率节流的写法有坑，已整段删除：`glfwWaitEventsTimeout` 一有事件就提前返回，只调用一次时
  目标 30 fps 实测跑出 37–40 fps。若将来要限帧，必须按截止时间循环等到点。
- `renderer.BeginFrame()` 返回 `false` 时这一帧画不了，跳过，下一轮再试。
- 画布尺寸就是帧缓冲的像素数，没有第二套坐标空间。
- 不铺不透明底色：库的 clear 是 `(0,0,0,0)`，窗口又开了透明合成。鼠标穿透关闭时绘制绿色边框，
  开启时只剩雨丝。
- `glfwPollEvents` 之后检查 `GLFW_KEY_ESCAPE`，按下就退出主循环；无边框窗口没有标题栏关闭按钮。

## 鼠标穿透的全局热键

`MousePassthroughHotkey` 用 Carbon 的 `RegisterEventHotKey` 注册 ⌘⌥P。它是系统级快捷键，在其它
应用获得焦点时也能切换本窗口的鼠标穿透；按键时 `HandleEvent` 回调里翻转状态并
`glfwSetWindowAttrib(GLFW_MOUSE_PASSTHROUGH, ...)`。

## 析构顺序

`Run()` 里的局部对象按声明的逆序析构：`renderer` → `context` → 热键 → 窗口 → `GlfwGuard`（终止
glfw）。渲染器先于 context 释放，因为字体图集等资源依赖 context 的 Vulkan 对象。
