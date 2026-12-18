#version 450
// vimkorin::DrawVertex: position in physical pixels, normalized UV, straight-alpha color
// already in the target's space (vimkorin::tessellate).
layout(location = 0) in vec2 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;

layout(push_constant) uniform Push { vec2 viewport; uint opaque; } pc;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;

void main() {
    gl_Position = vec4(in_pos / pc.viewport * 2.0 - 1.0, 0.0, 1.0);
    v_color = in_color;
    v_uv = in_uv;
}
