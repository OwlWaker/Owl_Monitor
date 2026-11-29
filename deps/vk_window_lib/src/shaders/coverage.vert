#version 450

// Positions are target pixel coordinates produced by CPU integration, with the drawing transform already applied.
layout(location = 0) in vec2 in_position;
layout(location = 1) in float in_coverage;
layout(location = 0) out float v_coverage;
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
} pc;

void main()
{
    // A positive-height Vulkan viewport maps clip space (-1, -1) to the canvas top-left corner.
    gl_Position = vec4(in_position / pc.resolution * 2.0 - 1.0, 0.0, 1.0);
    v_coverage = in_coverage;
}
