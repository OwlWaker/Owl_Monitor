// 测试共用的小工具：断言宏、一块裸 CAMetalLayer 与像素比较。
// 只给 tests/ 用，不随库安装。
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>

inline int g_failures = 0;

#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                      \
    do                                                                                             \
    {                                                                                              \
        const double va = (a);                                                                     \
        const double vb = (b);                                                                     \
        if (std::fabs(va - vb) > (eps))                                                            \
        {                                                                                          \
            fprintf(stderr, "FAIL %s:%d: %s = %.4f != %s = %.4f\n", __FILE__, __LINE__, #a, va,    \
                    #b, vb);                                                                       \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (0)

// 经 Objective-C 运行时的 C 接口建一块裸 CAMetalLayer：测试因此保持纯 C++，也不开窗口
inline id MakeMetalLayer()
{
    id cls = (id)objc_getClass("CAMetalLayer");
    if (cls == nil)
        return nil;
    id layer = ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName("alloc"));
    if (layer == nil)
        return nil;
    return ((id (*)(id, SEL))objc_msgSend)(layer, sel_registerName("init"));
}

// 本工程不是 ARC，手工释放
inline void ReleaseObject(id object)
{
    ((void (*)(id, SEL))objc_msgSend)(object, sel_registerName("release"));
}

inline bool Near(unsigned char actual, unsigned char expected)
{
    return std::abs((int)actual - (int)expected) <= 2;
}

// BGRA 顺序比较一个像素；不匹配时打印实际值与期望值
inline bool CheckPixel(const std::vector<unsigned char>& pixels, int width, int x, int y,
                       unsigned char b, unsigned char g, unsigned char r, unsigned char a)
{
    const std::size_t offset = ((std::size_t)y * (std::size_t)width + (std::size_t)x) * 4;
    if (Near(pixels[offset + 0], b) && Near(pixels[offset + 1], g) &&
        Near(pixels[offset + 2], r) && Near(pixels[offset + 3], a))
    {
        return true;
    }

    fprintf(stderr, "pixel (%d,%d) = BGRA %u,%u,%u,%u, expected %u,%u,%u,%u\n", x, y,
            pixels[offset + 0], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3], b, g,
            r, a);
    return false;
}
