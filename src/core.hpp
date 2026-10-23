// core.hpp - 基础值类型与纯工具：颜色、几何、动画与历史缓冲。
// Core value types and pure helpers: color, geometry, easing, history.

#pragma once

#include <cmath>
#include <vector>


// ============================================================================
// 颜色 / Color
// ============================================================================

// 颜色结构体：RGBA 各分量以浮点 [0,1] 表示，1.0 为全值/不透明。
// 全项目统一使用该类型传递颜色；渲染层会把分量直接写入 GPU 常量。
// RGBA color with float components in [0,1]
struct Color
{
    // 红 / 绿 / 蓝通道与透明度分量（0 透明，1 不透明）
    // red, green, blue channels and alpha (0 transparent, 1 opaque)
    float r, g, b, a;
};

// 颜色分量逐位相加（常用于叠加调色）
// Component wise color addition
inline constexpr Color operator+(Color a, Color b)
{
    return {a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a};
}
// 颜色分量逐位相减
// Component wise color subtraction
inline constexpr Color operator-(Color a, Color b)
{
    return {a.r - b.r, a.g - b.g, a.b - b.b, a.a - b.a};
}
// 颜色整体乘以标量（缩放各通道与透明度）
// Scale every color component by a scalar
inline constexpr Color operator*(Color c, float s)
{
    return {c.r * s, c.g * s, c.b * s, c.a * s};
}

// 用 RGBA 分量构造颜色，参数取值范围均为 [0,1]
// Build a color from RGBA components
inline constexpr Color MakeColor(float r, float g, float b, float a)
{
    return {r, g, b, a};
}
// 由 24 位十六进制值构造不透明颜色（如 0xRRGGBB），alpha 固定为 1
// Build an opaque color from a 24 bit hex value
inline constexpr Color MakeColorHex(unsigned int hex)
{
    return {(float)((hex >> 16) & 0xFF) / 255.0f, (float)((hex >> 8) & 0xFF) / 255.0f,
            (float)(hex & 0xFF) / 255.0f, 1.0f};
}

// 向白色方向提亮：a 为提亮强度（0 不变，1 变为纯白），alpha 保持不变
// Lighten toward white by amount a (0 keeps, 1 becomes white); alpha unchanged
inline constexpr Color ColorLighten(Color c, float a)
{
    return {c.r + (1.0f - c.r) * a, c.g + (1.0f - c.g) * a, c.b + (1.0f - c.b) * a, c.a};
}
// 重设透明度分量，RGB 不变
// Replace the alpha component, RGB unchanged
inline constexpr Color ColorSetAlpha(Color c, float a)
{
    return {c.r, c.g, c.b, a};
}
// 两颜色按 t 线性插值混合（t=0 取 a，t=1 取 b），用于颜色渐变/过渡动画
// Linearly interpolate between two colors by t (0=a, 1=b), used for gradients and transitions
inline constexpr Color ColorMix(Color a, Color b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// HSV 转 RGB：h 为色相 [0,1]、s 为饱和度 [0,1]、v 为明度 [0,1]。
// 算法把色环按 60° 分为六个扇形，根据所在扇形取 RGB 三分量。用于彩虹等动态取色。
// Convert HSV to RGB. h in [0,1], s in [0,1], v in [0,1].
// Splits the hue wheel into six 60 degree sectors and picks RGB per sector. Used for dynamic colors like rainbow.
inline Color HsvToRgb(float h, float s, float v)
{
    const int i = (int)(h * 6.0f);
    const float f = h * 6.0f - i;
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - s * f);
    const float t = v * (1.0f - s * (1.0f - f));
    switch (i % 6)
    {
    case 0:
        return {v, t, p, 1};
    case 1:
        return {q, v, p, 1};
    case 2:
        return {p, v, t, 1};
    case 3:
        return {p, q, v, 1};
    case 4:
        return {t, p, v, 1};
    default:
        return {v, p, q, 1};
    }
}

// 常用颜色常量
// Common color constants
// 黑色
// Black
inline constexpr Color color_black = MakeColor(0, 0, 0, 1);
// 白色
// White
inline constexpr Color color_white = MakeColor(1, 1, 1, 1);
// 全透明
// Fully transparent
inline constexpr Color color_transparent = MakeColor(0, 0, 0, 0);
// 红色
// Red
inline constexpr Color color_red = MakeColor(1, 0, 0, 1);
// 绿色
// Green
inline constexpr Color color_green = MakeColor(0, 1, 0, 1);
// 蓝色
// Blue
inline constexpr Color color_blue = MakeColor(0, 0, 1, 1);
// 黄色
// Yellow
inline constexpr Color color_yellow = MakeColor(1, 1, 0, 1);
// 青色
// Cyan
inline constexpr Color color_cyan = MakeColor(0, 1, 1, 1);
// 品红
// Magenta
inline constexpr Color color_magenta = MakeColor(1, 0, 1, 1);
// 深红
// Dark red
inline constexpr Color color_red_dark = ColorMix(color_red, color_black, 0.50f);
// 浅红
// Light red
inline constexpr Color color_red_light = ColorMix(color_red, color_white, 0.50f);
// 深绿
// Dark green
inline constexpr Color color_green_dark = ColorMix(color_green, color_black, 0.50f);
// 天蓝
// Sky blue
inline constexpr Color color_sky_blue =
    ColorMix(ColorMix(color_cyan, color_blue, 0.30f), color_white, 0.45f);
// 橙色
// Orange
inline constexpr Color color_orange = ColorMix(color_red, color_yellow, 0.65f);
// 紫色
// Purple
inline constexpr Color color_purple = ColorMix(color_red, color_blue, 0.50f);
// 粉色
// Pink
inline constexpr Color color_pink = ColorMix(color_red, color_white, 0.78f);
// 棕色
// Brown
inline constexpr Color color_brown = ColorMix(color_orange, color_black, 0.60f);
// 灰色
// Gray
inline constexpr Color color_gray = ColorMix(color_white, color_black, 0.70f);
// 金色
// Gold
inline constexpr Color color_gold = ColorMix(color_yellow, color_orange, 0.40f);

// ============================================================================
// 几何 / Geometry
// ============================================================================

// 二维坐标点
// 2D point
struct Point
{
    // 横纵坐标
    // x and y coordinates
    float x, y;
    // 默认构造，原点
    // Default constructor, origin
    constexpr Point() : x(0), y(0) {}
    // 按坐标构造
    // Construct from coordinates
    constexpr Point(float x, float y) : x(x), y(y) {}
    // 点相加
    // Point addition
    constexpr Point operator+(Point o) const
    {
        return {x + o.x, y + o.y};
    }
    // 点相减
    // Point subtraction
    constexpr Point operator-(Point o) const
    {
        return {x - o.x, y - o.y};
    }
    // 点乘以标量
    // Point scaled by a scalar
    constexpr Point operator*(float s) const
    {
        return {x * s, y * s};
    }
};

// 矩形，x y 为左上角，w h 为宽高
// Rectangle, x y is the top left corner, w h is the size
struct Rect
{
    // 左上角坐标与宽高
    // Top left corner and size
    float x, y, w, h;
    // 默认构造，空矩形
    // Default constructor, empty rectangle
    constexpr Rect() : x(0), y(0), w(0), h(0) {}
    // 从原点构造宽高矩形
    // Construct a rectangle at origin with given size
    constexpr Rect(float w, float h) : x(0), y(0), w(w), h(h) {}
    // 按位置与宽高构造
    // Construct from position and size
    constexpr Rect(float x, float y, float w, float h) : x(x), y(y), w(w), h(h) {}

    // 矩形相加（位置与尺寸逐项加）
    // Rectangle addition
    constexpr Rect operator+(Rect o) const
    {
        return {x + o.x, y + o.y, w + o.w, h + o.h};
    }
    // 矩形相减
    // Rectangle subtraction
    constexpr Rect operator-(Rect o) const
    {
        return {x - o.x, y - o.y, w - o.w, h - o.h};
    }
    // 矩形乘以标量
    // Rectangle scaled by a scalar
    constexpr Rect operator*(float s) const
    {
        return {x * s, y * s, w * s, h * s};
    }

    // 以左上角点构造
    // Construct from top left point
    static constexpr Rect FromTopLeft(Point p, float w, float h)
    {
        return {p.x, p.y, w, h};
    }
    // 以右上角点构造
    // Construct from top right point
    static constexpr Rect FromTopRight(Point p, float w, float h)
    {
        return {p.x - w, p.y, w, h};
    }
    // 以左下角点构造
    // Construct from bottom left point
    static constexpr Rect FromBottomLeft(Point p, float w, float h)
    {
        return {p.x, p.y - h, w, h};
    }
    // 以右下角点构造
    // Construct from bottom right point
    static constexpr Rect FromBottomRight(Point p, float w, float h)
    {
        return {p.x - w, p.y - h, w, h};
    }
    // 由对角两点构造（a、b 可为任意对角，自动求外接矩形），常用于拖拽选区
    // Construct from two diagonal points (any order), computes the bounding rect; used for drag selections
    static constexpr Rect FromDiagonal(Point a, Point b)
    {
        const float l = a.x < b.x ? a.x : b.x;
        const float t = a.y < b.y ? a.y : b.y;
        const float r = a.x > b.x ? a.x : b.x;
        const float bo = a.y > b.y ? a.y : b.y;
        return {l, t, r - l, bo - t};
    }
    // 由四条边坐标构造（左、上、右、下）
    // Construct from the four edge coordinates
    static constexpr Rect FromEdges(float l, float t, float right, float b)
    {
        return {l, t, right - l, b - t};
    }

    // 左上角点
    // Top left point
    constexpr Point GetTopLeft() const
    {
        return {x, y};
    }
    // 右上角点
    // Top right point
    constexpr Point GetTopRight() const
    {
        return {x + w, y};
    }
    // 左下角点
    // Bottom left point
    constexpr Point GetBottomLeft() const
    {
        return {x, y + h};
    }
    // 右下角点
    // Bottom right point
    constexpr Point GetBottomRight() const
    {
        return {x + w, y + h};
    }

    // 左边界坐标
    // Left edge coordinate
    constexpr float GetLeft() const
    {
        return x;
    }
    // 右边界坐标
    // Right edge coordinate
    constexpr float GetRight() const
    {
        return x + w;
    }
    // 上边界坐标
    // Top edge coordinate
    constexpr float GetTop() const
    {
        return y;
    }
    // 下边界坐标
    // Bottom edge coordinate
    constexpr float GetBottom() const
    {
        return y + h;
    }
    // 水平中心坐标
    // Horizontal center coordinate
    constexpr float GetCenterX() const
    {
        return x + w * 0.5f;
    }
    // 垂直中心坐标
    // Vertical center coordinate
    constexpr float GetCenterY() const
    {
        return y + h * 0.5f;
    }
    // 平移指定偏移（位置移动、尺寸不变）
    // Translate by a given offset (moves position, size unchanged)
    constexpr Rect Translated(float dx, float dy) const
    {
        return {x + dx, y + dy, w, h};
    }
    // 判断点是否落在矩形内：左/上为闭区间、右/下为开区间（[x, x+w) × [y, y+h)）
    // Test whether a point lies inside: left/top inclusive, right/bottom exclusive
    constexpr bool Contains(float px, float py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

// ============================================================================
// 动画 / Easing
// ============================================================================

// 动画与数值工具（统一曲线，避免各处手写同样的插值）。
// Small animation/value helpers so curves are not re-derived at each call site.
// 放在 core/ 下，渲染层与 UI 层都能用而不产生反向依赖。

namespace ui
{

// 指数平滑：以与帧率无关的速度趋向目标，speed 是时间常数的倒数
// Exponential smoothing towards a target, frame-rate independent; speed is 1/time-constant
inline float Approach(float value, float target, float speed, float dt)
{
    return target + (value - target) * std::exp(-speed * dt);
}

// 夹到 [lo, hi]
// Clamp to [lo, hi]
inline float Clamp(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace ui

// ============================================================================
// 历史缓冲 / History
// ============================================================================

// 历史曲线数据层：记录 CPU 各核 / CPU 总体 / 内存各分类 / GPU 的使用率采样，
// 以及累计采样次数。纯数据结构 + 通用追加/平滑工具，便于单独测试与后续拆分。
// Usage-history data layer: keeps per-core / overall CPU, memory categories and GPU
// usage samples plus the total sample counter. Pure data + generic append helpers.
struct History
{
    // 历史曲线保留的采样点数量
    // Number of samples kept in each history buffer
    static constexpr int kHist = 60;

    std::vector<std::vector<float>> core_hist; // [逻辑核索引][历史采样] per-core [index][sample]
    std::vector<float> cpu_hist;               // CPU 总体使用率历史（平均所有核）
    std::vector<float> mem_hist;               // 内存占用率历史（用于压力图）
    std::vector<float> gpu_hist;               // GPU 总体使用率历史
    std::vector<float> disk_read_hist;         // 磁盘读速率历史（字节/秒）
    std::vector<float> disk_write_hist;        // 磁盘写速率历史（字节/秒）
    float gpu_util = 0;                        // 当前 GPU 使用率（%）
    int sample_total = 0;                      // 累计采样次数（驱动竖线网格随采样滚动）

    // 向历史缓冲追加采样点，超过上限时丢弃最旧的一个
    // Append a sample to a history buffer, dropping the oldest when full
    static void Push(std::vector<float>& h, float v)
    {
        if (h.size() >= (size_t)kHist)
            h.erase(h.begin());
        h.push_back(v);
    }

    // 追加采样点并做指数平滑（EMA）：新值 = α×新 + (1-α)×上次显示值。
    // 削弱相邻采样的剧烈跳变，避免折线过于离散/锯齿，让曲线更平滑可读。
    // Append a sample with exponential smoothing (EMA) to reduce jumps between samples.
    static void PushSmooth(std::vector<float>& h, float v)
    {
        constexpr float kAlpha = 0.5f;
        if (!h.empty())
            v = kAlpha * v + (1.0f - kAlpha) * h.back();
        Push(h, v);
    }
};
