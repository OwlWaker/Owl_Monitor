// color.hpp - 公开头：RGBA 颜色与构造助手
#pragma once

namespace vu
{

// 带浮点分量的 RGBA 颜色
struct Color
{
    float r, g, b, a;
};

// 按 RGBA 分量构造颜色
inline constexpr Color MakeColor(float r, float g, float b, float a)
{
    return {r, g, b, a};
}

} // namespace vu
