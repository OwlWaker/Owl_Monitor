#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

// Metal 后端 C++ 接口（实现在 metal_backend.mm）。
//
// 这一层只负责 GPU 侧：CAMetalLayer、运行时编译的 MSL 管线、每帧的缓冲区上传与呈现，
// 不含任何 UI / 布局逻辑。刻意使用纯 C++ 的 POD 参数（void* + 字节步长 + 计数），
// 且本头文件不包含 types/rect.hpp —— 因为 macOS SDK 的 MacTypes.h 里也有
// Point / Rect，两者在同一编译单元里会重定义冲突；把 ObjC 部分隔在最薄的一层里，
// 上层 renderer.cpp 就能保持纯 C++。
// Thin C++ interface to the Metal backend. It only owns GPU-side concerns (CAMetalLayer,
// runtime-compiled MSL pipeline, per-frame uploads and presentation) and deliberately
// avoids the project's Point/Rect types, which clash with MacTypes.h in the same TU.
class MetalBackend {
public:
    MetalBackend();
    ~MetalBackend();

    MetalBackend(const MetalBackend&) = delete;
    MetalBackend& operator=(const MetalBackend&) = delete;

    // 初始化：设备、命令队列、挂到当前 GLFW 窗口视图上的 CAMetalLayer、共享缓冲区与管线
    // Initialize: device, command queue, CAMetalLayer on the current window view, buffers, pipeline
    bool init();
    // 释放全部资源（等待在飞帧完成后释放管线、缓冲区、图层、队列与设备）
    // Release everything after waiting for the in-flight frame
    void shutdown();
    // 后端是否可用（初始化成功且未释放）
    // Whether the backend is usable (init succeeded and not shut down)
    bool valid() const;

    // 呈现一帧：等待上一帧 → 取 drawable → 上传数据 → 清屏 + 实例化绘制 → 提交并呈现。
    // primitives 为图元数组首地址，stride 为单个图元的字节数；bitmaps 为位图数据
    // （uint32 个数）；screen_w/screen_h 为窗口点尺寸，供顶点着色器映射到 NDC。
    // Present one frame: wait, acquire a drawable, upload, clear + instanced draw, present.
    void present(const void* primitives, size_t primitive_count, size_t primitive_stride,
                 const uint32_t* bitmaps, size_t bitmap_words, float screen_w, float screen_h);

    // 窗口尺寸变化：按窗口 framebuffer 尺寸（物理像素）同步 drawable 与 contentsScale
    // On resize: sync the drawable size (physical pixels) and contents scale
    bool handle_resize();

private:
    // Metal 对象（设备、队列、图层、管线、缓冲区）藏在实现里
    // Metal objects live behind the implementation
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
