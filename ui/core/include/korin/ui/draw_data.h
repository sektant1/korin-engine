// Renderer-ready draw data, like Dear ImGui's ImDrawData: triangles with positions,
// UVs and colors, an index buffer and one batch per run of the same texture.
//
// A DrawList says *what* to draw (rects, text runs in theme tokens, host images).
// tessellate() turns it into *how*: glyphs looked up in the FontAtlas, clipped, and
// tokens resolved to colors in the target's space. A renderer for any API then needs
// one pipeline and one shader:
//
//   out_color = vertex.color * texture(batch.texture, vertex.uv);
//
// with alpha blending (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), no depth test, no culling, and
// a projection from physical pixels (origin top-left, y down) to clip space.
//
// The font atlas is one texture (kFontAtlasTexture): upload it as RGBA with
// atlas_rgba(), or as R8 swizzled to (1, 1, 1, R). Sample it with NEAREST filtering:
// glyph quads sit on whole pixels and map texel for texel, so they stay crisp. Texel
// (0, 0) is opaque white; flat fills sample it.
//
// Host images keep their TextureId. A batch with `opaque` set is a host image: force
// its alpha to 1 (the UI has no transparency, guide 2) if the image may carry alpha.
//
// Clipping is done here, on the CPU: no scissor rect is needed.
#pragma once

#include "korin/ui/cell_metrics.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/geometry.h"
#include "korin/ui/theme.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace kr::ui {

// The atlas' TextureId in DrawBatch::texture. Backends never hand it out for images.
inline constexpr TextureId kFontAtlasTexture = ~TextureId{0};

struct DrawVertex {
    float pos[2];   // physical px, top-left origin
    float uv[2];    // normalized
    float color[4]; // straight alpha, already in the target's color space
};

using DrawIndex = std::uint32_t;

// Indices [index_offset, index_offset + index_count) drawn with `texture`.
struct DrawBatch {
    TextureId texture = kFontAtlasTexture;
    std::uint32_t index_offset = 0;
    std::uint32_t index_count = 0;
    bool opaque = false; // a host image: draw with alpha 1
};

struct DrawData {
    std::vector<DrawVertex> vertices;
    std::vector<DrawIndex> indices;
    std::vector<DrawBatch> batches;

    void clear() {
        vertices.clear();
        indices.clear();
        batches.clear();
    }
};

// How token colors reach the shader. `srgb` for UNORM targets (values pass through),
// `linear` for *_SRGB targets (the hardware encodes on write). Either way text on
// `editor` lands as #E6E1D6 (guide 11.2).
enum class ColorSpace : std::uint8_t { srgb, linear };

struct TessellateOptions {
    ColorSpace color_space = ColorSpace::srgb;
    // Called once per ImageCmd; false skips it (a stale or unknown id). Empty: all
    // images with a nonzero id are drawn.
    std::function<bool(TextureId)> accept_image;
};

// Appends `list` to `out`, in submission order. Rasterizes new glyphs into `atlas`
// (check atlas.dirty() afterwards and upload). Call out.clear() first for a new frame.
void tessellate(const DrawList& list,
                const Theme& theme,
                const CellMetrics& metrics,
                FontAtlas& atlas,
                const TessellateOptions& options,
                DrawData& out);

// A token's color in the given space, RGB in 0..1.
void token_color(const Theme& theme, Token token, ColorSpace space, float out[3]);

// Copies `rect` of the atlas as RGBA8 (255, 255, 255, coverage), tightly packed, row
// by row, into `out` (resized to rect.w * rect.h * 4). For backends without swizzles.
void atlas_rgba(const FontAtlas& atlas, Rect rect, std::vector<std::uint8_t>& out);

} // namespace kr::ui
