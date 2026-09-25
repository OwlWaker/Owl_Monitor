// Metal 后端实现（Objective-C++）：CAMetalLayer + 运行时编译的 MSL 管线 +
// 每帧整块上传的共享 MTLBuffer。构建期不需要 Vulkan SDK / glslangValidator / SPIR-V。
// Metal backend: CAMetalLayer, a runtime-compiled MSL pipeline and shared MTLBuffers
// uploaded once per frame. No SPIR-V toolchain and no Vulkan SDK at build time.
//
// 本文件刻意不包含项目的 types/rect.hpp，因此可以自由引入 Cocoa/Metal 头，
// 不会触发 macOS SDK MacTypes.h 里 Point / Rect 的同名重定义。
// This file deliberately avoids the project's rect.hpp so the Cocoa/Metal headers can be
// imported without clashing with MacTypes.h's Point/Rect.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

// GLFW：窗口句柄与原生 Cocoa 视图（用于挂载 CAMetalLayer），不引入任何 GL 头
// GLFW: window handle and native Cocoa view; no GL headers are pulled in
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>

#include "render/metal_backend.hpp"
#include "render/shader_sources.hpp"

#if !__has_feature(objc_arc)
#error "metal_backend.mm must be compiled with ARC (add -fobjc-arc; CMake does this already)"
#endif

#include <algorithm>
#include <cstdio>

// 平台层：当前窗口（platform_current_window 的声明来自 platform.hpp，但那个头会带上
// Point/Rect，故这里只做前置声明，避免头文件冲突）
// Forward declaration of the platform accessor, avoiding the Point/Rect-carrying header
GLFWwindow* platform_current_window();

namespace {
// 清屏色：深色窗口背景（与深色主题一致）/ Clear color: the dark window background
constexpr float kClearR = 0.13f, kClearG = 0.15f, kClearB = 0.19f;
// 缓冲区上限：与 Renderer 的每帧上限一致（图元数 / 位图 uint32 个数）
// Buffer caps, matching the Renderer's per-frame limits
constexpr size_t kMaxPrimitives = 32768;
constexpr size_t kMaxBitmapWords = 8 * 1024 * 1024;
}

// —— Metal 对象集合 ——
// Metal objects
struct MetalBackend::Impl {
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    CAMetalLayer* layer = nil;
    id<MTLRenderPipelineState> pipeline = nil;
    // 图元数组与位图数据（共享内存：CPU 直写，GPU 只读）
    id<MTLBuffer> primitive_buffer = nil;
    id<MTLBuffer> bitmap_buffer = nil;
    // 上一帧命令缓冲：present 前等待其完成，等价于 Vulkan 的 in-flight fence
    id<MTLCommandBuffer> in_flight = nil;
    bool ready = false;
};

MetalBackend::MetalBackend() : impl_(std::make_unique<Impl>()) {}
MetalBackend::~MetalBackend() { shutdown(); }

bool MetalBackend::valid() const { return impl_ && impl_->ready; }

// 释放全部资源：等待在飞帧完成后释放管线、缓冲区、图层、队列与设备
// Release everything after waiting for the in-flight frame
void MetalBackend::shutdown() {
    if (!impl_) return;
    if (impl_->in_flight) [impl_->in_flight waitUntilCompleted];
    impl_->in_flight = nil;
    impl_->pipeline = nil;
    impl_->primitive_buffer = nil;
    impl_->bitmap_buffer = nil;
    impl_->layer = nil;
    impl_->queue = nil;
    impl_->device = nil;
    impl_->ready = false;
}

// 依据窗口 framebuffer 尺寸（物理像素）同步 drawable 尺寸与 contentsScale
// Sync the drawable size (physical pixels) and contents scale from the window
bool MetalBackend::handle_resize() {
    if (!valid()) return false;
    GLFWwindow* window = platform_current_window();
    if (!window) return false;
    int fb_w = 0, fb_h = 0;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    if (fb_w <= 0 || fb_h <= 0) return true;  // 最小化等情况：保持上一次尺寸
    NSWindow* ns_window = glfwGetCocoaWindow(window);
    if (ns_window) impl_->layer.contentsScale = ns_window.backingScaleFactor;
    // Retina 下 drawable 按物理像素（2x），等价于 Vulkan 交换链的 extent
    impl_->layer.drawableSize = CGSizeMake((CGFloat)fb_w, (CGFloat)fb_h);
    return true;
}

// 初始化 Metal：设备 → 命令队列 → 窗口上的 CAMetalLayer → 共享缓冲区 → 管线
// Initialize Metal: device, queue, CAMetalLayer on the window, buffers, pipeline
bool MetalBackend::init() {
    if (!impl_) return false;
    impl_->device = MTLCreateSystemDefaultDevice();
    if (!impl_->device) { std::fprintf(stderr, "Metal: no device available\n"); return false; }
    impl_->queue = [impl_->device newCommandQueue];
    if (!impl_->queue) { std::fprintf(stderr, "Metal: command queue failed\n"); return false; }

    // 把 CAMetalLayer 装到 GLFW 窗口的 Cocoa 视图上（窗口以 GLFW_NO_API 创建）
    // Attach a CAMetalLayer to the Cocoa view of the GLFW window (created with NO_API)
    GLFWwindow* window = platform_current_window();
    if (!window) { std::fprintf(stderr, "Metal: no window\n"); return false; }
    NSWindow* ns_window = glfwGetCocoaWindow(window);
    NSView* view = glfwGetCocoaView(window);
    if (!view) { std::fprintf(stderr, "Metal: no Cocoa view\n"); return false; }
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.device = impl_->device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    layer.opaque = YES;
    // 垂直同步：等价 glfwSwapInterval(1)，nextDrawable 会阻塞到下一个刷新周期
    // Vertical sync: equivalent to glfwSwapInterval(1); nextDrawable blocks to the next refresh
    layer.displaySyncEnabled = YES;
    if (ns_window) layer.contentsScale = ns_window.backingScaleFactor;
    view.wantsLayer = YES;
    view.layer = layer;
    impl_->layer = layer;

    // 共享缓冲区：图元 32768 × 96B ≈ 3MB；位图数据 8M × 4B = 32MB
    // Shared buffers: primitives 32768 × 96B ≈ 3MB; bitmap data 8M × 4B = 32MB
    impl_->primitive_buffer = [impl_->device newBufferWithLength:sizeof(float) * 24 * kMaxPrimitives
                                                        options:MTLResourceStorageModeShared];
    impl_->bitmap_buffer = [impl_->device newBufferWithLength:sizeof(uint32_t) * kMaxBitmapWords
                                                     options:MTLResourceStorageModeShared];
    if (!impl_->primitive_buffer || !impl_->bitmap_buffer) {
        std::fprintf(stderr, "Metal: buffer allocation failed\n");
        return false;
    }

    // 运行时编译 MSL（无需 glslangValidator），再按名取顶点/片元函数
    // Compile the MSL at runtime, then look up the vertex/fragment entry points
    NSError* error = nil;
    NSString* source = [NSString stringWithUTF8String:owl_shaders::kPrimitiveMetalSrc];
    id<MTLLibrary> library = [impl_->device newLibraryWithSource:source options:nil error:&error];
    if (!library) {
        std::fprintf(stderr, "Metal: shader compilation failed: %s\n",
                     error ? error.localizedDescription.UTF8String : "unknown error");
        return false;
    }
    id<MTLFunction> vertex_function = [library newFunctionWithName:
        [NSString stringWithUTF8String:owl_shaders::kVertexFunctionName]];
    id<MTLFunction> fragment_function = [library newFunctionWithName:
        [NSString stringWithUTF8String:owl_shaders::kFragmentFunctionName]];
    if (!vertex_function || !fragment_function) {
        std::fprintf(stderr, "Metal: shader entry point missing\n");
        return false;
    }

    // 管线：BGRA8 呈现目标 + src_alpha / one-minus-src_alpha 混合（抗锯齿边缘与半透明）
    // Pipeline: BGRA8 target with src_alpha / one-minus-src_alpha blending
    MTLRenderPipelineDescriptor* descriptor = [[MTLRenderPipelineDescriptor alloc] init];
    descriptor.vertexFunction = vertex_function;
    descriptor.fragmentFunction = fragment_function;
    MTLRenderPipelineColorAttachmentDescriptor* attachment = descriptor.colorAttachments[0];
    attachment.pixelFormat = MTLPixelFormatBGRA8Unorm;
    attachment.blendingEnabled = YES;
    attachment.rgbBlendOperation = MTLBlendOperationAdd;
    attachment.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    attachment.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    attachment.alphaBlendOperation = MTLBlendOperationAdd;
    attachment.sourceAlphaBlendFactor = MTLBlendFactorOne;
    attachment.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    impl_->pipeline = [impl_->device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if (!impl_->pipeline) {
        std::fprintf(stderr, "Metal: pipeline creation failed: %s\n",
                     error ? error.localizedDescription.UTF8String : "unknown error");
        return false;
    }

    impl_->ready = true;
    handle_resize();
    return true;
}

// 呈现一帧：等待上一帧 → 取 drawable → 上传图元/位图 → 清屏 + 实例化绘制 → 提交并呈现
// Present one frame: wait, acquire a drawable, upload, clear, instanced draw, present
void MetalBackend::present(const void* primitives, size_t primitive_count, size_t primitive_stride,
                           const uint32_t* bitmaps, size_t bitmap_words,
                           float screen_w, float screen_h) {
    if (!valid()) return;
    // 等待上一帧完成，避免覆盖 GPU 仍在读取的缓冲区（等价 Vulkan 的 fence 等待）
    // Wait for the previous frame so the shared buffers are not overwritten while in use
    if (impl_->in_flight) { [impl_->in_flight waitUntilCompleted]; impl_->in_flight = nil; }
    id<CAMetalDrawable> drawable = [impl_->layer nextDrawable];
    if (!drawable) return;

    // 上传本帧数据（超限截断）；图元步长由调用方给出，避免依赖上层的结构体定义
    // Upload this frame's data, truncated if over the cap
    const size_t count = std::min(primitive_count, kMaxPrimitives);
    const size_t words = std::min(bitmap_words, kMaxBitmapWords);
    if (count && primitives && primitive_stride) {
        std::memcpy(impl_->primitive_buffer.contents, primitives,
                    std::min(count * primitive_stride, (size_t)impl_->primitive_buffer.length));
    }
    if (words && bitmaps) {
        std::memcpy(impl_->bitmap_buffer.contents, bitmaps,
                    std::min(words * sizeof(uint32_t), (size_t)impl_->bitmap_buffer.length));
    }

    // 录制：清屏后用 6 顶点 / 每图元一个实例绘制全部图元
    // Record: clear, then draw 6 vertices per primitive with one instance per primitive
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = drawable.texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(kClearR, kClearG, kClearB, 1.0);
    id<MTLCommandBuffer> command_buffer = [impl_->queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = [command_buffer renderCommandEncoderWithDescriptor:pass];
    if (count) {
        [encoder setRenderPipelineState:impl_->pipeline];
        // 屏幕尺寸（点）供顶点着色器把点坐标映射到 NDC
        const float screen_size[2] = {screen_w, screen_h};
        [encoder setVertexBytes:screen_size length:sizeof(screen_size) atIndex:3];
        [encoder setVertexBuffer:impl_->primitive_buffer offset:0 atIndex:1];
        [encoder setFragmentBuffer:impl_->primitive_buffer offset:0 atIndex:1];
        [encoder setFragmentBuffer:impl_->bitmap_buffer offset:0 atIndex:2];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                    vertexStart:0
                    vertexCount:6
                  instanceCount:count];
    }
    [encoder endEncoding];
    [command_buffer presentDrawable:drawable];
    [command_buffer commit];
    impl_->in_flight = command_buffer;
}
