// visual_ui_shaders.h - 八份着色器/公共段的 GLSL 源码都只在这里；构建期由 cmake/ExtractShaders.cmake 把每段写回临时文件
// 交给 glslc，SPIR-V 落进 visual_ui_spirv.h。每段是一个 raw 字符串，定界符由文件名派生（点换成下划线）供提取步骤定位；
// 它只能含字母数字与下划线且最多 16 个字符，所以不带前缀（更长会让 IntelliSense 把 GLSL 当 C++ 解析）

#pragma once

// —— ui_common.glsl ——
// 五个片元着色器共用；构建期由 ExtractShaders.cmake 注入到各自 #version 之后
static const char* const kCommonGlsl = R"ui_common(
// sRGB 到线性的标量转换，供覆盖率校正与向量版本共用
float SrgbToLinear1(float c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

// 颜色以 sRGB 编码传入，而混合在线性空间进行（sRGB 附件），所以先转成线性
vec3 SrgbToLinear(vec3 c)
{
    return vec3(SrgbToLinear1(c.r), SrgbToLinear1(c.g), SrgbToLinear1(c.b));
}

// 有符号距离场：圆角盒距离函数，四个半径按 右下、右上、左下、左上 的顺序取
float RoundedBoxDistance(vec2 p, vec2 b, vec4 radius)
{
    vec2 rx = (p.x > 0.0) ? radius.xy : radius.zw;
    float rad = (p.y > 0.0) ? rx.x : rx.y;
    vec2 q = abs(p) - b + rad;
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - rad;
}

// 点到线段 ab 的距离；线段退化成点时按点到点处理，分母夹一下免得除零
float SegmentDistance(vec2 p, vec2 a, vec2 b)
{
    vec2 ab = b - a;
    float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
    return length(p - a - ab * t);
}
)ui_common";

// —— ui_shape.vert ——
static const char* const kShapeVertGlsl = R"ui_shape_vert(
#version 450

// 形状顶点着色器：矩形与阴影的顶点流是六个只有位置的顶点，单位是帧缓冲的物理像素

layout(location = 0) in vec2 in_position;

layout(location = 0) out vec2 v_position;

// 这里只用到 resolution，但它与 CPU 侧的形状 uniform 共用同一个 push constant 范围，所以偏移必须对齐
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
} pc;

void main()
{
    // Vulkan 的 NDC 纵轴向下，与像素坐标同向，所以这里不翻轴（只有 Metal 需要翻）
    vec2 ndc = (in_position / pc.resolution) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_position = in_position;
}
)ui_shape_vert";

// —— ui_rect.frag ——
static const char* const kRectFragGlsl = R"ui_rect_frag(
#version 450

// 圆角矩形与描边的片元着色器，按覆盖度一次性混合颜色与 alpha

layout(location = 0) in vec2 v_position;

layout(location = 0) out vec4 out_color;

// 与 CPU 侧的 PushRect 结构一致，字段顺序、类型与对齐必须匹配
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec2 rect_pos;
    vec2 rect_size;
    vec4 radius;
    vec4 color;
    vec4 border_color;
    float border_width;
} pc;

// RoundedBoxDistance 与 SrgbToLinear 来自构建期注入的 ui_common

void main()
{
    // 半像素宽的过渡带，SDF 就在这个像素空间里，不掺入任何缩放
    float smooth_band = 0.5;

    vec2 half_size = pc.rect_size * 0.5;
    vec2 center = pc.rect_pos + half_size;
    vec2 local = v_position - center;

    vec4 fill = pc.color;
    vec3 fill_rgb = SrgbToLinear(pc.color.rgb);

    float sd_body = RoundedBoxDistance(local, half_size, pc.radius);

    // 外轮廓与内轮廓各自覆盖的像素面积，两者之差就是描边带
    float cov_body = 1.0 - smoothstep(-smooth_band, smooth_band, sd_body);
    float cov_inner = 1.0 - smoothstep(-smooth_band, smooth_band, sd_body + pc.border_width);
    float cov_border = max(cov_body - cov_inner, 0.0);

    // 按覆盖度一次性混合颜色与 alpha，而不是把两条抗锯齿的描边边各自相乘
    vec3 border_rgb = SrgbToLinear(pc.border_color.rgb);
    float a = fill.a * cov_inner + pc.border_color.a * cov_border;
    vec3 rgb = fill_rgb * (fill.a * cov_inner) + border_rgb * (pc.border_color.a * cov_border);

    out_color = vec4(rgb, a);
}
)ui_rect_frag";

// —— ui_shadow.frag ——
static const char* const kShadowFragGlsl = R"ui_shadow_frag(
#version 450

// 阴影片元着色器，按距离向外淡出

layout(location = 0) in vec2 v_position;

layout(location = 0) out vec4 out_color;

// 与 CPU 侧的 PushShadow 结构一致
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec2 rect_pos;
    vec2 rect_size;
    vec4 radius;
    vec4 shadow_color;
    float shadow_spread;
} pc;

// RoundedBoxDistance 与 SrgbToLinear 来自构建期注入的 ui_common

void main()
{
    float smooth_band = 0.5;

    vec2 half_size = pc.rect_size * 0.5;
    vec2 center = pc.rect_pos + half_size;
    vec2 local = v_position - center;

    float sd = RoundedBoxDistance(local, half_size, pc.radius);

    // 沿 spread 向外淡出，内侧用一像素过渡收口，不留硬边
    float fade_out = 1.0 - smoothstep(0.0, 1.0, sd / pc.shadow_spread);
    float fade_in = smoothstep(-smooth_band, smooth_band, sd);
    float alpha = clamp(fade_out * fade_in, 0.0, 1.0);

    vec3 shadow_rgb = SrgbToLinear(pc.shadow_color.rgb);
    out_color = vec4(shadow_rgb * pc.shadow_color.a * alpha, pc.shadow_color.a * alpha);
}
)ui_shadow_frag";

// —— ui_line.frag ——
static const char* const kLineFragGlsl = R"ui_line_frag(
#version 450

// 线段片元着色器：顶点流是盖住整条线（含抗锯齿边）的轴对齐矩形，距离在这里算，所以线条方向不限

layout(location = 0) in vec2 v_position;

layout(location = 0) out vec4 out_color;

// 与 CPU 侧的 PushLine 结构一致
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec2 p0;
    vec2 p1;
    vec4 color;
    float thickness;
} pc;

// SegmentDistance 与 SrgbToLinear 来自构建期注入的 ui_common

void main()
{
    // 半像素宽的过渡带，与矩形着色器同一套覆盖率口径
    float smooth_band = 0.5;

    float sd = SegmentDistance(v_position, pc.p0, pc.p1) - pc.thickness * 0.5;
    float cov = 1.0 - smoothstep(-smooth_band, smooth_band, sd);

    vec3 line_rgb = SrgbToLinear(pc.color.rgb);
    float a = pc.color.a * cov;
    out_color = vec4(line_rgb * a, a);
}
)ui_line_frag";

// —— ui_font.vert ——
static const char* const kFontVertGlsl = R"ui_font_vert(
#version 450

// 文字顶点着色器，顶点交错存放位置 xy 与纹理坐标 uv

layout(location = 0) in vec4 in_vertex;

layout(location = 0) out vec2 v_uv;

// 与 CPU 侧的 PushText 结构一致，text_color 落在 16 字节偏移
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec4 text_color;
} pc;

void main()
{
    vec2 ndc = (in_vertex.xy / pc.resolution) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = in_vertex.zw;
}
)ui_font_vert";

// —— ui_font.frag ——
static const char* const kFontFragGlsl = R"ui_font_frag(
#version 450

// 文字片元着色器，字形图集是单通道，输出线性预乘色

layout(location = 0) in vec2 v_uv;

layout(location = 0) out vec4 out_color;

// 与 CPU 侧的 PushText 结构一致，text_color 落在 16 字节偏移
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec4 text_color;
} pc;

layout(set = 0, binding = 0) uniform sampler2D atlas;

// SrgbToLinear 与 SrgbToLinear1 来自构建期注入的 ui_common

void main()
{
    // 图集里存的是像素面积占比，它在 sRGB 空间里是线性的，直接当线性 alpha 用会让字比主流工具链（sRGB 空间混合）更淡更细
    // 所以按明暗方向校正一次：深色字按反射后的传递函数加粗、浅色字反之；校正后线性混合给出的亮度与 sRGB 空间混合一致
    float cov = texture(atlas, v_uv).r;
    vec3 text_rgb = SrgbToLinear(pc.text_color.rgb);

    float lum = dot(text_rgb, vec3(0.2126, 0.7152, 0.0722));
    float alpha = lum < 0.5 ? 1.0 - SrgbToLinear1(1.0 - cov) : SrgbToLinear1(cov);

    if (alpha < 0.01)
        discard;

    out_color = vec4(text_rgb * pc.text_color.a * alpha, pc.text_color.a * alpha);
}
)ui_font_frag";

// —— ui_image.frag ——
static const char* const kImageFragGlsl = R"ui_image_frag(
#version 450

// RGBA8 图像片元着色器：纹理里是 sRGB 编码的直通 alpha 像素，采样后转线性并按预乘色输出

layout(location = 0) in vec2 v_uv;

layout(location = 0) out vec4 out_color;

// 与 CPU 侧的 PushImage 结构一致，tint 落在 16 字节偏移
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec4 tint;
} pc;

layout(set = 0, binding = 0) uniform sampler2D image_tex;

// SrgbToLinear 来自构建期注入的 ui_common

void main()
{
    vec4 texel = texture(image_tex, v_uv);
    float alpha = texel.a * pc.tint.a;

    // 完全透明的像素直接丢弃，省掉一次混合
    if (alpha < 0.001)
        discard;

    // 纹理与 tint 的 RGB 都按 sRGB 编码给出，先转线性再相乘，最后按预乘 alpha 输出
    vec3 rgb = SrgbToLinear(texel.rgb) * pc.tint.rgb;
    out_color = vec4(rgb * alpha, alpha);
}
)ui_image_frag";
