// visual_ui_internal.hpp - 内部头：把各实现单元的内部头（context.hpp、platform_glue.hpp、font.hpp）
// 收拢成一个入口，并放各单元共享的 SnapRect 与 UTF-8 解码助手；只供实现单元与 tests/ 使用，不随安装外传
#pragma once

// 公开声明与基础类型（Point/Rect/Color/Renderer 等）都来自公开头；它在末尾包含 font.hpp
#include "visual_ui.hpp"

// 各实现单元的声明
#include "context.hpp"
#include "platform_glue.hpp"

namespace vu
{

namespace detail
{

// 把矩形四条边各自取整到整像素，左右边与上下边分别处理，以保住宽高；Renderer 与测试共用
inline Rect SnapRect(Rect rect)
{
    float left = floorf(rect.x + 0.5f);
    float top = floorf(rect.y + 0.5f);
    float right = floorf(rect.x + rect.w + 0.5f);
    float bottom = floorf(rect.y + rect.h + 0.5f);
    if (right < left)
        right = left;
    if (bottom < top)
        bottom = top;

    return Rect{left, top, right - left, bottom - top};
}

// UTF-8 续字节必须以 10 开头
inline bool IsContinuation(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

// 从 UTF-8 串里解出一个码点并推进指针；截断或非法的序列变成一个替换字符，指针绝不会越过终止符
inline const char* Utf8Decode(const char* s, unsigned int* cp)
{
    unsigned char c = (unsigned char)*s++;
    if (c < 0x80)
    {
        *cp = c;
        return s;
    }

    int extra = 0;
    unsigned int value = 0;
    unsigned int minimum = 0;
    if ((c & 0xE0) == 0xC0)
    {
        extra = 1;
        value = c & 0x1Fu;
        minimum = 0x80u;
    }
    else if ((c & 0xF0) == 0xE0)
    {
        extra = 2;
        value = c & 0x0Fu;
        minimum = 0x800u;
    }
    else if ((c & 0xF8) == 0xF0)
    {
        extra = 3;
        value = c & 0x07u;
        minimum = 0x10000u;
    }
    else
    {
        *cp = 0xFFFD;
        return s;
    }

    for (int i = 0; i < extra; ++i)
    {
        // 缺失或非法的续字节：整个序列变成一个替换字符，指针停在此处不再前进
        unsigned char next = (unsigned char)*s;
        if (next == 0 || !IsContinuation(next))
        {
            *cp = 0xFFFD;
            return s;
        }
        value = (value << 6) | (next & 0x3Fu);
        ++s;
    }

    // 过长的编码与超出 Unicode 范围的值都非法
    if (value < minimum || value > 0x10FFFFu || (value >= 0xD800u && value <= 0xDFFFu))
    {
        *cp = 0xFFFD;
        return s;
    }

    *cp = value;
    return s;
}

} // namespace detail

} // namespace vu
