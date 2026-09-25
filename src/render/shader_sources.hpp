#pragma once

#include <cstddef>
#include <cstdint>

// Metal 着色器全部集成在本文件，运行时无需任何外部着色器文件：
// kPrimitiveMetalSrc 是完整的 MSL（Metal Shading Language）源码字符串，
// Renderer 初始化时用 newLibraryWithSource: 在运行时编译；因此构建期不再需要
// glslangValidator / SPIR-V 工具链，也不依赖 Vulkan SDK。
// All shaders live in this file: kPrimitiveMetalSrc is the complete MSL source and is
// compiled at runtime with newLibraryWithSource, so there is no SPIR-V toolchain and no
// Vulkan SDK involved at build time.
namespace owl_shaders {

// 实例化图元着色器：
//   owl_primitive_vertex   —— 每个实例展开为两个全屏三角形（6 顶点），把矩形从
//                             窗口点坐标映射到 NDC。Metal 的 NDC Y 轴向上，与窗口
//                             点坐标的 Y 轴向下相反，故 Y 需要翻转（X 不需要）。
//   owl_primitive_fragment —— 逐图元 SDF 光栅化：圆角矩形填充、四角圆角描边、
//                             向外淡出的柔和投影，以及文本 / 图标位图（双线性过滤）。
// 缓冲区布局与 CPU 侧 Renderer::Primitive 完全一致（6 × float4 = 96 字节）：
//   buffer(1) device const Primitive*  图元数组（顶点与片元都读）
//   buffer(2) device const uint*       位图数据（片元读：alpha8 或 RGBA8 打包）
//   buffer(3) constant float2&         屏幕尺寸（窗口点），仅顶点着色器使用
// The buffer layout matches Renderer::Primitive exactly (6 × float4 = 96 bytes).
inline constexpr const char* kPrimitiveMetalSrc = R"(#include <metal_stdlib>
using namespace metal;

struct Primitive {
    float4 rect;
    float4 radii;
    float4 fill;
    float4 border;
    float4 params;
    float4 clip;
};

struct VertexOut {
    float4 position [[position]];
    float2 local;
    uint index [[flat]];
};

vertex VertexOut owl_primitive_vertex(uint vid [[vertex_id]],
                                      uint iid [[instance_id]],
                                      device const Primitive* primitives [[buffer(1)]],
                                      constant float2& screen_size [[buffer(3)]]) {
    const float2 corners[6] = {float2(0.0, 0.0), float2(1.0, 0.0), float2(1.0, 1.0),
                               float2(0.0, 0.0), float2(1.0, 1.0), float2(0.0, 1.0)};
    const Primitive primitive = primitives[iid];
    VertexOut out;
    out.local = corners[vid];
    out.index = iid;
    const float2 pixel = primitive.rect.xy + out.local * primitive.rect.zw;
    // Metal 的 NDC 的 Y 轴向上，窗口点坐标的 Y 轴向下：把 Y 翻转，X 直接映射
    // Metal NDC has +Y up while the window point space has +Y down, so flip Y only
    out.position = float4(pixel.x / screen_size.x * 2.0 - 1.0,
                          1.0 - pixel.y / screen_size.y * 2.0,
                          0.0, 1.0);
    return out;
}

// 圆角矩形 SDF：四角半径可各自指定，返回点到形状的有符号距离
// Signed distance to a rounded box with per-corner radii
float owl_rounded_box(float2 point, float2 half_size, float4 radii) {
    const float radius = point.x < 0.0 ? (point.y < 0.0 ? radii.x : radii.w)
                                       : (point.y < 0.0 ? radii.y : radii.z);
    const float2 q = abs(point) - half_size + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, float2(0.0))) - radius;
}

fragment float4 owl_primitive_fragment(VertexOut input [[stage_in]],
                                       device const Primitive* primitives [[buffer(1)]],
                                       device const uint* bitmap_data [[buffer(2)]]) {
    const Primitive primitive = primitives[input.index];
    const float2 pixel = primitive.rect.xy + input.local * primitive.rect.zw;
    // 裁剪矩形（CPU 侧 set_scissor 的钳制结果）
    if (pixel.x < primitive.clip.x || pixel.y < primitive.clip.y ||
        pixel.x >= primitive.clip.x + primitive.clip.z || pixel.y >= primitive.clip.y + primitive.clip.w) {
        discard_fragment();
    }
    // params.z / params.w 为位图宽高（>0 表示这是位图图元）
    if (primitive.params.z > 0.0 && primitive.params.w > 0.0) {
        const int2 bmp_size = int2(primitive.params.z, primitive.params.w);
        const uint base = uint(primitive.params.y);
        // 彩色图标位图（RGBA8 打包：R=低8位...A=高8位），params.x==2 表示彩色
        if (primitive.params.x == 2.0) {
            const float2 size = float2(bmp_size);
            const int2 i = int2(clamp(input.local * size, float2(0.0), size - 1.0));
            const uint c = bitmap_data[base + uint(i.y) * uint(bmp_size.x) + uint(i.x)];
            // RGBA8 解包：R/G/B 各自除以 255 归一；alpha 由最高字节给出，不再重复除以 255
            const float a = float(c >> 24u) / 255.0 * primitive.fill.a;
            if (a <= 0.0) discard_fragment();
            return float4(float(c & 255u) / 255.0,
                          float((c >> 8u) & 255u) / 255.0,
                          float((c >> 16u) & 255u) / 255.0, a);
        }
        // 位图按超采样（oversample）渲染，显示尺寸小于位图；此处双线性过滤平滑缩小，
        // 配合超采样使字体边缘清晰不发虚
        const float2 p = input.local * float2(bmp_size) - 0.5;
        const float2 f = fract(p);
        const int2 i = int2(floor(p));
        const int mx = bmp_size.x - 1, my = bmp_size.y - 1;
        const float a00 = float(bitmap_data[base + uint(clamp(i.y, 0, my)) * uint(bmp_size.x) + uint(clamp(i.x, 0, mx))]) / 255.0;
        const float a10 = float(bitmap_data[base + uint(clamp(i.y, 0, my)) * uint(bmp_size.x) + uint(clamp(i.x + 1, 0, mx))]) / 255.0;
        const float a01 = float(bitmap_data[base + uint(clamp(i.y + 1, 0, my)) * uint(bmp_size.x) + uint(clamp(i.x, 0, mx))]) / 255.0;
        const float a11 = float(bitmap_data[base + uint(clamp(i.y + 1, 0, my)) * uint(bmp_size.x) + uint(clamp(i.x + 1, 0, mx))]) / 255.0;
        const float alpha = primitive.fill.a * mix(mix(a00, a10, f.x), mix(a01, a11, f.x), f.y);
        if (alpha <= 0.0) discard_fragment();
        return float4(primitive.fill.rgb, alpha);
    }
    // 柔和投影：alpha 从形状边缘向外随 spread 线性淡出
    // Soft drop shadow: alpha fades outward from the shape edge over `spread` pixels
    if (primitive.params.y == 1.0) {
        const float d = owl_rounded_box(pixel - (primitive.rect.xy + primitive.rect.zw * 0.5),
                                        primitive.rect.zw * 0.5, primitive.radii);
        const float spread = max(primitive.params.x, 0.0001);
        // 阴影矩形比原形状大 spread，故距形状边缘 ≈ d + spread
        const float dist_to_edge = d + spread;
        const float alpha = primitive.fill.a * (1.0 - smoothstep(0.0, spread, dist_to_edge));
        if (alpha <= 0.0) discard_fragment();
        return float4(primitive.fill.rgb, alpha);
    }
    // 填充 + 描边：内圈是填充，外圈与内圈之差是描边，边缘一像素抗锯齿
    const float distance = owl_rounded_box(pixel - (primitive.rect.xy + primitive.rect.zw * 0.5),
                                          primitive.rect.zw * 0.5, primitive.radii);
    const float aa = max(fwidth(distance), 0.75);
    const float outer = 1.0 - smoothstep(0.0, aa, distance);
    const float inner = 1.0 - smoothstep(0.0, aa, distance + primitive.params.x);
    const float fill_alpha = primitive.fill.a * inner;
    const float border_alpha = primitive.border.a * max(outer - inner, 0.0);
    const float3 color = primitive.fill.rgb * fill_alpha + primitive.border.rgb * border_alpha;
    const float alpha = fill_alpha + border_alpha;
    if (alpha <= 0.0) discard_fragment();
    return float4(color / alpha, alpha);
}
)";

// 顶点/片元函数名，Renderer 创建管线时按名查找
// Entry point names, looked up by the Renderer when building the pipeline
inline constexpr const char* kVertexFunctionName = "owl_primitive_vertex";
inline constexpr const char* kFragmentFunctionName = "owl_primitive_fragment";

} // namespace owl_shaders
