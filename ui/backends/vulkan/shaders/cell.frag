#version 450
// Mode 0: flat fill. Mode 1: glyph coverage from the atlas, fetched texel-exact
// (no filtering), so glyphs are never resampled.
layout(set = 0, binding = 0) uniform sampler2D atlas;

layout(location = 0) flat in vec4 v_color;
layout(location = 1) flat in vec2 v_rect_origin;
layout(location = 2) flat in vec2 v_uv_origin;

layout(location = 0) out vec4 out_color;

void main() {
    if (v_color.a < 0.5) {
        out_color = vec4(v_color.rgb, 1.0);
        return;
    }
    ivec2 texel = ivec2(v_uv_origin + floor(gl_FragCoord.xy - v_rect_origin));
    float coverage = texelFetch(atlas, texel, 0).r;
    out_color = vec4(v_color.rgb, coverage);
}
