#version 450

layout(location = 0) in vec4 in_vertex;

layout(location = 0) out vec2 v_uv;

// The pixel canvas size sits at the start of TextUniform.
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
} pc;

void main()
{
    vec2 ndc = (in_vertex.xy / pc.resolution) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = in_vertex.zw;
}
