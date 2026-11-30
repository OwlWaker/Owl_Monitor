#version 450

layout(location = 0) in vec2 v_uv;

layout(location = 0) out vec4 out_color;

// Aligns the text color for std430 layout, matching the explicit padding in TextUniform.
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec4 text_color;
} pc;

layout(set = 0, binding = 0) uniform sampler2D atlas;

void main()
{
    // Samples coverage from R8 only; the same glyph outlines are reused when the color changes.
    float alpha = texture(atlas, v_uv).r * pc.text_color.a;
    out_color = vec4(pc.text_color.rgb * alpha, alpha);
}
