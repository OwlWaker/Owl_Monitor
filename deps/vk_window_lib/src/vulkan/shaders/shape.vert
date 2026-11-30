#version 450

layout(location = 0) in vec2 in_local;
layout(location = 1) in vec2 in_screen;

layout(location = 0) out vec2 v_position;

layout(push_constant, std430) uniform Push
{
    vec2 resolution;
} pc;

void main()
{
    gl_Position = vec4(in_screen / pc.resolution * 2.0 - 1.0, 0.0, 1.0);
    v_position = in_local;
}
