#version 450
// color * texture, as for any vimkorin::DrawData renderer. The atlas view swizzles its
// R8 coverage to (1, 1, 1, R) and samples NEAREST, so glyphs map texel for texel and
// flat fills read the white texel. Host images (opaque batches) drop their alpha.
layout(set = 0, binding = 0) uniform sampler2D tex;

layout(push_constant) uniform Push { vec2 viewport; uint opaque; } pc;

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;

layout(location = 0) out vec4 out_color;

void main() {
    vec4 c = v_color * texture(tex, v_uv);
    if (pc.opaque != 0u) c.a = 1.0;
    out_color = c;
}
