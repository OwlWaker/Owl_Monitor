#include "visual_ui.hpp"
#include "mouse_passthrough.hpp"

#include <Carbon/Carbon.h>
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

struct GlfwGuard
{
    GlfwGuard() : initialized(glfwInit() == GLFW_TRUE) {}
    ~GlfwGuard() { if (initialized) glfwTerminate(); }
    GlfwGuard(const GlfwGuard&) = delete;
    GlfwGuard& operator=(const GlfwGuard&) = delete;
    bool initialized;
};

// 雨的外观与运动参数：长度、速度、粗细都以「点」为单位，绘制时才乘 ks 变成物理像素
struct RainConfig
{
    // 密度：每百万点面积画多少条雨丝，实际条数再夹到 min_drops..max_drops 之间
    float density = 86.0f;
    int min_drops = 80;
    int max_drops = 360;

    // 方向：与竖直方向的夹角，单位为度，正数向右倾；每条在 ±direction_jitter 度内再随机
    float direction = 6.0f;
    float direction_jitter = 2.0f;

    // 速度：点/秒
    float min_speed = 900.0f;
    float max_speed = 2200.0f;

    // 粗细：点
    float min_thickness = 0.8f;
    float max_thickness = 1.7f;

    // 颜色：rgb 是雨丝颜色，a 是最不透明那条的不透明度，每条再乘一个 0.3..1 的随机系数
    vu::Color color = vu::MakeColor(0.72f, 0.82f, 0.96f, 0.42f);
};

// 一条雨丝：头在 (x, y)、尾在 (x - slant * length, y - length)，斜向下落；单位都是帧缓冲的物理像素
struct RainDrop
{
    float x = 0.0f;
    float y = 0.0f;
    float length = 0.0f;
    float speed = 0.0f;
    float slant = 0.0f;
    float thickness = 0.0f;
    float alpha_scale = 1.0f;
};

// 整屏雨：条数由 config 决定，每帧把整屏重画一遍
struct RainScene
{
    RainConfig config;
    std::vector<RainDrop> drops;
    std::mt19937 rng{std::random_device{}()};
    float width = 0.0f;
    float height = 0.0f;
    float scale = 1.0f;
};

// 角度（度）换成横向位移与长度的比值，也就是斜率的 tan
static float SlantFromDegrees(float degrees)
{
    return std::tan(degrees * (std::numbers::pi_v<float> / 180.0f));
}

// 换一条新雨丝：横坐标铺满画面，长度、速度、倾角、粗细与不透明度按 config 各自随机
static RainDrop MakeRainDrop(RainScene& scene, float head_y)
{
    const RainConfig& cfg = scene.config;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const float ks = scene.scale;

    RainDrop drop;
    drop.x = unit(scene.rng) * scene.width;
    drop.y = head_y;
    drop.length = (28.0f + unit(scene.rng) * 96.0f) * ks;
    drop.speed = (cfg.min_speed + unit(scene.rng) * (cfg.max_speed - cfg.min_speed)) * ks;
    drop.slant = SlantFromDegrees(cfg.direction +
                                  (unit(scene.rng) - 0.5f) * 2.0f * cfg.direction_jitter);
    drop.thickness =
        (cfg.min_thickness + unit(scene.rng) * (cfg.max_thickness - cfg.min_thickness)) * ks;
    drop.alpha_scale = 0.3f + unit(scene.rng) * 0.7f;
    return drop;
}

// 按帧缓冲像素尺寸重建整屏雨；启动时与窗口尺寸变化后各调一次
static void ResetRain(RainScene& scene, float width, float height, float ks)
{
    scene.width = width;
    scene.height = height;
    scene.scale = ks;

    // 密度按点计算，与缩放无关；上下限压住条数，也压住每帧的绘制次数
    const float megapoints = width * height / (ks * ks) / 1000000.0f;
    const int lower = std::min(scene.config.min_drops, scene.config.max_drops);
    const int upper = std::max(scene.config.min_drops, scene.config.max_drops);
    const int count = std::clamp((int)(megapoints * scene.config.density), lower, upper);

    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    scene.drops.clear();
    scene.drops.reserve((std::size_t)count);
    for (int i = 0; i < count; ++i)
        scene.drops.push_back(MakeRainDrop(scene, unit(scene.rng) * height));
}

// 推进 dt 秒：雨丝沿倾角落下，整条落出底边就换成新的一条从顶部重新下落
static void UpdateRain(RainScene& scene, float dt)
{
    for (RainDrop& drop : scene.drops)
    {
        const float step = drop.speed * dt;
        drop.y += step;
        drop.x += step * drop.slant;

        if (drop.y - drop.length > scene.height)
        {
            drop = MakeRainDrop(scene, -drop.length);
            continue;
        }

        // 横向按画面宽度取模：从一侧飘出去就从另一侧回来，两侧在任何高度都有雨
        if (drop.x >= scene.width)
            drop.x -= scene.width;
        else if (drop.x < 0.0f)
            drop.x += scene.width;
    }
}

// 画整屏雨：每条雨丝就是一段斜线
static void DrawRain(vu::Renderer& renderer, const RainScene& scene)
{
    const vu::Color base = scene.config.color;
    for (const RainDrop& drop : scene.drops)
    {
        const vu::Point tail{drop.x - drop.slant * drop.length, drop.y - drop.length};
        const vu::Point head{drop.x, drop.y};
        const vu::Color color = vu::MakeColor(base.r, base.g, base.b, base.a * drop.alpha_scale);
        renderer.DrawLine(tail, head, color, drop.thickness);
    }
}

// 渲染倍率：1 表示按点渲染，drawable 只有窗口点尺寸那么大，画面由合成器放大（省显存与带宽，边缘略软）；
// 2 表示 Retina 原生。取值同时决定绘制单位（1 单位 = 1 物理像素）与雨丝密度按面积折算的口径
constexpr float kRenderScale = 1.0f;

// 程序入口；构造与绘制都可被main()捕获的异常中断，返回非零退出码
static int Run()
{
    const GlfwGuard glfw_guard;
    if (!glfw_guard.initialized) throw std::runtime_error("Cannot initialize glfw.");

    // 取主显示器视频模式与工作区，避开菜单栏与刘海；Dock 不排除
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);
    if (!mode) throw std::runtime_error("Cannot query the primary monitor video mode.");

    // 菜单栏高度 = 工作区上沿 − 显示器上沿；工作区下沿排除了 Dock，本程序不用
    int mon_x = 0, mon_y = 0;
    glfwGetMonitorPos(monitor, &mon_x, &mon_y);
    int area_y = 0;
    glfwGetMonitorWorkarea(monitor, nullptr, &area_y, nullptr, nullptr);
    const int menu_bar = area_y - mon_y;

    // 建 glfw 窗口，不带任何 GAPI
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

    // 无边框、透明帧缓冲，窗口背景透出桌面
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);

    // 鼠标穿透，点/拖落到下层窗口；⌘⌥P 切换
    glfwWindowHint(GLFW_MOUSE_PASSTHROUGH, GLFW_TRUE);
    // 置顶
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
    // 不可缩放；实为控制窗口不参与 Mission Control/Exposé（见 docs/example.md）
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    // 先隐藏，挪好位置再显示
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    // 窗口从菜单栏下方一直盖到显示器底部，Dock 区域也包含在画面内
    const int window_height = mode->height - menu_bar;
    std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window_owner(
        glfwCreateWindow(mode->width, window_height, "visual_ui example", nullptr, nullptr),
        &glfwDestroyWindow);
    GLFWwindow* const window = window_owner.get();
    if (!window) throw std::runtime_error("Cannot create the window.");

    // 全局热键：其它应用聚焦时也可切换穿透
    MousePassthroughHotkey mouse_passthrough_hotkey(window);

    // 建设备/管线并挂 CAMetalLayer 与交换链；true 开透明；失败抛 vu::Error
    vu::VulkanContext context((void*)glfwGetCocoaWindow(window), true, kRenderScale);

    // 绘制单位就是帧缓冲的物理像素，按点渲染时一个点恰好一个像素
    const float ks = kRenderScale;

    // 构造即建好字体，建不出就抛；不预缓存任何字号
    vu::Renderer renderer(context);

    // 挪到菜单栏下方、显示器左侧（屏幕坐标）
    glfwSetWindowPos(window, mon_x, mon_y + menu_bar);

    glfwShowWindow(window);
    glfwFocusWindow(window);
    fprintf(stderr, "Press Command-Option-P to toggle mouse passthrough.\n");

    // 控制模式仿 raylib：持续循环；雨丝每帧都在动，所以每帧都重绘，不再按需跳过。
    // 帧率不锁，由交换链的 FIFO 垂直同步决定（EndFrame 的 present 与下一帧的 acquire 都等显示刷新）

    // 首帧先按当前窗口点数 × 渲染倍率建好雨幕；之后尺寸一变就重建。
    // 不用 glfwGetFramebufferSize：它按显示器倍率算，1x 渲染时得到的会是两倍于 drawable 的尺寸
    int prev_fb_w = 0, prev_fb_h = 0;
    {
        int win_w = 0, win_h = 0;
        glfwGetWindowSize(window, &win_w, &win_h);
        prev_fb_w = (int)((float)win_w * kRenderScale);
        prev_fb_h = (int)((float)win_h * kRenderScale);
    }
    RainScene rain;
    ResetRain(rain, (float)prev_fb_w, (float)prev_fb_h, ks);
    double prev_frame_time = glfwGetTime();

    while (!glfwWindowShouldClose(window))
    {
        // 记录这一帧开始的时间
        const double frame_start = glfwGetTime();

        // 处理窗口事件，按 ESC 退出
        glfwPollEvents();
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) break;

        // 每帧把 drawable 尺寸交给库，防止窗口尺寸变化导致绘制错位；库内部会同步 CAMetalLayer 尺寸
        int win_w = 0, win_h = 0;
        glfwGetWindowSize(window, &win_w, &win_h);
        const int fb_w = (int)((float)win_w * kRenderScale);
        const int fb_h = (int)((float)win_h * kRenderScale);
        context.SetDrawableSize(fb_w, fb_h);

        // 尺寸变了：雨幕的像素坐标范围跟着变，整屏重建
        if (fb_w != prev_fb_w || fb_h != prev_fb_h)
        {
            prev_fb_w = fb_w;
            prev_fb_h = fb_h;
            ResetRain(rain, (float)fb_w, (float)fb_h, ks);
        }

        // 上一帧到这一帧的间隔；掐住上限，免得窗口被挂起后雨丝一次跳很远
        const float dt = std::min((float)(frame_start - prev_frame_time), 0.1f);
        prev_frame_time = frame_start;
        UpdateRain(rain, dt);

        // 开始一帧；失败就只轮询，下轮再试
        if (renderer.BeginFrame())
        {
            // 穿透关闭时画绿色边框；开启时只剩下雨丝
            if (!mouse_passthrough_hotkey.IsEnabled())
            {
                renderer.DrawRoundedOutline(
                    vu::Rect{0.0f, 0.0f, renderer.GetPixelWidth(), renderer.GetPixelHeight()},
                    0.0f, vu::color_green, 2.0f * ks);
            }

            DrawRain(renderer, rain);

            renderer.EndFrame();
        }
    }
    // 局部对象按逆序析构
    return 0;
}

int main()
{
    try { return Run(); }
    catch (const std::exception& e)
    {
        fprintf(stderr, "[ERROR] %s\n", e.what());
        return -1;
    }
}