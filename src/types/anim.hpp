#pragma once

#include <cmath>

// 动画与数值工具（统一曲线，避免各处手写同样的插值）。
// Small animation/value helpers so curves are not re-derived at each call site.
// 放在 types/ 下，渲染层与 UI 层都能用而不产生反向依赖。

namespace ui {

// 指数平滑：以与帧率无关的速度趋向目标，speed 是时间常数的倒数
// Exponential smoothing towards a target, frame-rate independent; speed is 1/time-constant
inline float approach(float value, float target, float speed, float dt) {
    return target + (value - target) * std::exp(-speed * dt);
}

// 三次缓出，用于一次性过渡（如启动淡入）
// Cubic ease out for one-shot transitions
inline float ease_out(float t) {
    const float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}
// 夹到 [0,1]
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// 夹到 [lo, hi]
inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 线性插值
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

} // namespace ui
