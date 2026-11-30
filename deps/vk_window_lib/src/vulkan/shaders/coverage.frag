#version 450

layout(location = 0) in float v_coverage;
layout(location = 0) out vec4 out_color;
// The fixed byte offset of the color field matches the C++ CoverageUniform.
layout(push_constant, std430) uniform Push
{
    layout(offset = 48) vec4 color;
} pc;

void main()
{
    // The vertex supplies geometric coverage; the output is premultiplied by color alpha and coverage.
    float alpha = pc.color.a * clamp(v_coverage, 0.0, 1.0);
    out_color = vec4(pc.color.rgb * alpha, alpha);
}
