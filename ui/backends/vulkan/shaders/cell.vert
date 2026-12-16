#version 450
// One instance = one flat rect or one glyph quad, in physical pixels.
layout(location = 0) in vec4 in_rect;   // x, y, w, h (whole px)
layout(location = 1) in vec4 in_uv;     // atlas u, v, w, h (texels)
layout(location = 2) in vec4 in_color;  // rgb (already in the target's space), a = mode

layout(push_constant) uniform Push { vec2 viewport; } pc;

layout(location = 0) flat out vec4 v_color;
layout(location = 1) flat out vec2 v_rect_origin;
layout(location = 2) flat out vec2 v_uv_origin;

const vec2 kCorners[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1),
                                vec2(0, 0), vec2(1, 1), vec2(0, 1));

void main() {
    vec2 c = kCorners[gl_VertexIndex];
    vec2 p = in_rect.xy + c * in_rect.zw;
    gl_Position = vec4(p / pc.viewport * 2.0 - 1.0, 0.0, 1.0);
    v_color = in_color;
    v_rect_origin = in_rect.xy;
    v_uv_origin = in_uv.xy;
}
