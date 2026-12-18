#include "korin/ui/draw_data.h"

#include <algorithm>
#include <variant>

namespace kr::ui {

namespace {

constexpr float kTexel = 1.0f / float(FontAtlas::kSize);

struct Builder {
    DrawData& out;

    void batch(TextureId texture, bool opaque) {
        const auto at = static_cast<std::uint32_t>(out.indices.size());
        if (out.batches.empty() || out.batches.back().texture != texture ||
            out.batches.back().opaque != opaque) {
            out.batches.push_back({texture, at, 0, opaque});
        }
    }

    // Axis-aligned quad: two triangles, corners (x0, y0) .. (x1, y1).
    void quad(TextureId texture,
              bool opaque,
              float x0,
              float y0,
              float x1,
              float y1,
              float u0,
              float v0,
              float u1,
              float v1,
              const float color[4]) {
        batch(texture, opaque);
        const auto base = static_cast<DrawIndex>(out.vertices.size());
        auto vert = [&](float x, float y, float u, float v) {
            out.vertices.push_back({{x, y}, {u, v}, {color[0], color[1], color[2], color[3]}});
        };
        vert(x0, y0, u0, v0);
        vert(x1, y0, u1, v0);
        vert(x1, y1, u1, v1);
        vert(x0, y1, u0, v1);
        for (DrawIndex i : {0u, 1u, 2u, 0u, 2u, 3u}) {
            out.indices.push_back(base + i);
        }
        out.batches.back().index_count += 6;
    }
};

} // namespace

void token_color(const Theme& theme, Token token, ColorSpace space, float out[3]) {
    const Rgb8 c = theme[token];
    if (space == ColorSpace::linear) {
        const LinearRgb l = to_linear(c);
        out[0] = l.r;
        out[1] = l.g;
        out[2] = l.b;
    } else {
        out[0] = c.r / 255.0f;
        out[1] = c.g / 255.0f;
        out[2] = c.b / 255.0f;
    }
}

void tessellate(const DrawList& list,
                const Theme& theme,
                const CellMetrics& metrics,
                FontAtlas& atlas,
                const TessellateOptions& options,
                DrawData& out) {
    Builder b{out};
    // Flat fills sample the atlas' white texel (0, 0) at its center.
    constexpr float kWhite = 0.5f * kTexel;
    for (const auto& c : list.cmds) {
        if (const auto* f = std::get_if<FillCmd>(&c)) {
            if (f->rect.empty()) {
                continue;
            }
            float color[4] = {0, 0, 0, 1};
            token_color(theme, f->color, options.color_space, color);
            b.quad(kFontAtlasTexture,
                   false,
                   float(f->rect.x),
                   float(f->rect.y),
                   float(f->rect.right()),
                   float(f->rect.bottom()),
                   kWhite,
                   kWhite,
                   kWhite,
                   kWhite,
                   color);
        } else if (const auto* img = std::get_if<ImageCmd>(&c)) {
            if (img->texture == kNoTexture || img->texture == kFontAtlasTexture || img->rect.empty()) {
                continue;
            }
            if (options.accept_image && !options.accept_image(img->texture)) {
                continue;
            }
            const float white[4] = {1, 1, 1, 1};
            b.quad(img->texture,
                   true,
                   float(img->rect.x),
                   float(img->rect.y),
                   float(img->rect.right()),
                   float(img->rect.bottom()),
                   img->uv.u0,
                   img->uv.v0,
                   img->uv.u1,
                   img->uv.v1,
                   white);
        } else if (const auto* t = std::get_if<TextCmd>(&c)) {
            const FontMetrics& fm = metrics.font(t->role);
            const int baseline = t->y + fm.baseline_in(t->box_h);
            float color[4] = {0, 0, 0, 1};
            token_color(theme, t->color, options.color_space, color);
            int pen = t->x;
            for (std::size_t i = 0; i < t->utf8.size(); pen += t->cluster ? 0 : fm.advance) {
                const char32_t cp = next_codepoint(t->utf8, i);
                const AtlasGlyph* g = atlas.glyph(fm.px_size, t->bold, cp);
                if (!g) {
                    continue;
                }
                int x0 = pen + g->bearing_x, y0 = baseline - g->bearing_y;
                int x1 = x0 + g->w, y1 = y0 + g->h;
                int u = g->u, v = g->v;
                if (t->clip) {
                    const int cx0 = std::max(x0, t->clip->x), cy0 = std::max(y0, t->clip->y);
                    x1 = std::min(x1, t->clip->right());
                    y1 = std::min(y1, t->clip->bottom());
                    if (x1 <= cx0 || y1 <= cy0) {
                        continue;
                    }
                    u += cx0 - x0;
                    v += cy0 - y0;
                    x0 = cx0;
                    y0 = cy0;
                }
                b.quad(kFontAtlasTexture,
                       false,
                       float(x0),
                       float(y0),
                       float(x1),
                       float(y1),
                       float(u) * kTexel,
                       float(v) * kTexel,
                       float(u + x1 - x0) * kTexel,
                       float(v + y1 - y0) * kTexel,
                       color);
            }
        }
    }
}

void atlas_rgba(const FontAtlas& atlas, Rect rect, std::vector<std::uint8_t>& out) {
    out.resize(std::size_t(std::max(rect.w, 0)) * std::size_t(std::max(rect.h, 0)) * 4);
    const auto& px = atlas.pixels();
    std::size_t o = 0;
    for (int y = rect.y; y < rect.bottom(); ++y) {
        for (int x = rect.x; x < rect.right(); ++x) {
            out[o++] = 255;
            out[o++] = 255;
            out[o++] = 255;
            out[o++] = px[std::size_t(y) * FontAtlas::kSize + std::size_t(x)];
        }
    }
}

} // namespace kr::ui
