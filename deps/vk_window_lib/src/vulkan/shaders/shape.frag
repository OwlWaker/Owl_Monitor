#version 450

layout(location = 0) in vec2 v_position;

layout(location = 0) out vec4 out_color;

// Binding matches the C++ ShapeUniform. Colors arrive in linear space and the output is premultiplied by coverage and alpha.
layout(push_constant, std430) uniform Push
{
    vec2 resolution;
    vec2 rect_pos;
    vec2 rect_size;
    vec4 radius;
    vec4 color;
    vec4 border_color;
    float border_width;
    float shadow_spread;
    vec2 line_p0;
    vec2 line_p1;
    float thickness;
    int mode;
} pc;

const int kRect = 0;
const int kShadow = 1;

// Selects the radius for the quadrant from the packed bottom-right, top-right, bottom-left, top-left order.
float RoundedBoxDistance(vec2 point, vec2 half_size, vec4 radius)
{
    vec2 horizontal = radius.zw;

    if (point.x > 0.0) horizontal = radius.xy;

    float corner = horizontal.y;

    if (point.y > 0.0) corner = horizontal.x;

    vec2 q = abs(point) - half_size + corner;
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - corner;
}

float SegmentDistance(vec2 p, vec2 a, vec2 b)
{
    vec2 ab = b - a;
    // Clamps the projection between the endpoints; beyond them the distance to the nearest endpoint forms the round cap.
    float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
    return length(p - a - ab * t);
}

float GetCoverageBand(float dx, float dy)
{
    // Combines both axis derivatives into a distance band of about half a target pixel and keeps the smoothstep bounds from coinciding.
    return max(0.5 * length(vec2(dx, dy)), 1e-6);
}

void main()
{
    // Samples the distance field on both sides of the fragment center using the screen-space derivatives along each axis.
    vec2 step_x = 0.5 * dFdx(v_position);
    vec2 step_y = 0.5 * dFdy(v_position);
    if (pc.mode == kRect || pc.mode == kShadow)
    {
        vec2 half_size = pc.rect_size * 0.5;
        vec2 center = pc.rect_pos + half_size;
        vec2 local = v_position - center;
        float sd = RoundedBoxDistance(local, half_size, pc.radius);
        float band = GetCoverageBand(RoundedBoxDistance(local + step_x, half_size, pc.radius) -
                                     RoundedBoxDistance(local - step_x, half_size, pc.radius),
                                     RoundedBoxDistance(local + step_y, half_size, pc.radius) -
                                     RoundedBoxDistance(local - step_y, half_size, pc.radius));
        if (pc.mode == kShadow)
        {
            float fade_out = 1.0 - smoothstep(0.0, 1.0, sd / max(pc.shadow_spread, 1e-6));
            float fade_in = smoothstep(-band, band, sd);
            float alpha = clamp(fade_out * fade_in, 0.0, 1.0) * pc.color.a;
            out_color = vec4(pc.color.rgb * alpha, alpha);
            return;
        }

        float coverage_body = 1.0 - smoothstep(-band, band, sd);
        if (pc.border_width <= 0.0)
        {
            float alpha = pc.color.a * coverage_body;
            out_color = vec4(pc.color.rgb * alpha, alpha);
            return;
        }
        // Subtracts the inner coverage from the outer coverage so fill and border are not blended twice in one pixel.
        float coverage_inner = 1.0 - smoothstep(-band, band, sd + pc.border_width);
        float coverage_border = max(coverage_body - coverage_inner, 0.0);
        float fill_weight = pc.color.a * coverage_inner;
        float border_weight = pc.border_color.a * coverage_border;
        vec3 rgb = pc.color.rgb * fill_weight + pc.border_color.rgb * border_weight;
        out_color = vec4(rgb, fill_weight + border_weight);
        return;
    }

    float sd = SegmentDistance(v_position, pc.line_p0, pc.line_p1) - pc.thickness * 0.5;
    float band = GetCoverageBand(SegmentDistance(v_position + step_x, pc.line_p0, pc.line_p1) -
                                 SegmentDistance(v_position - step_x, pc.line_p0, pc.line_p1),
                                 SegmentDistance(v_position + step_y, pc.line_p0, pc.line_p1) -
                                 SegmentDistance(v_position - step_y, pc.line_p0, pc.line_p1));
    float coverage = 1.0 - smoothstep(-band, band, sd);
    float alpha = pc.color.a * coverage;
    out_color = vec4(pc.color.rgb * alpha, alpha);
}
