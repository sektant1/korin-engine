#include "korin/ui/canvas.h"
#include "korin/ui/draw_data.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {

struct Fixture {
    Theme theme;
    FontAtlas atlas;
    CellMetrics metrics = measureCellMetrics(atlas, theme, 1);
    DrawList list;
    DrawData data;

    void run(TessellateOptions options = {}) {
        data.clear();
        tessellate(list, theme, metrics, atlas, options, data);
    }

    const DrawVertex& vertex(std::size_t batch, std::size_t i) const {
        return data.vertices[data.indices[data.batches[batch].indexOffset + i]];
    }
};

constexpr float kTexel = 1.0f / float(FontAtlas::kSize);

float asFloat(int v) {
    return static_cast<float>(v);
}

} // namespace

TEST_CASE("draw data: the atlas keeps an opaque white texel at (0, 0)") {
    FontAtlas atlas;
    CHECK(atlas.pixels()[0] == 255);
    atlas.glyph(16, false, U'A');
    atlas.reset();
    CHECK(atlas.pixels()[0] == 255);
}

TEST_CASE("draw data: a fill is one quad on the white texel in its token color") {
    Fixture f;
    f.list.cmds.push_back(FillCmd{{10, 20, 30, 40}, Token::Accent});
    f.run();
    REQUIRE(f.data.batches.size() == 1);
    CHECK(f.data.batches[0].texture == kFontAtlasTexture);
    CHECK_FALSE(f.data.batches[0].opaque);
    CHECK(f.data.batches[0].indexCount == 6);
    CHECK(f.data.vertices.size() == 4);
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (const auto& v : f.data.vertices) {
        minx = std::min(minx, v.pos[0]);
        maxx = std::max(maxx, v.pos[0]);
        miny = std::min(miny, v.pos[1]);
        maxy = std::max(maxy, v.pos[1]);
        CHECK(v.uv[0] == doctest::Approx(0.5f * kTexel));
        CHECK(v.uv[1] == doctest::Approx(0.5f * kTexel));
        const Rgb8 a = f.theme[Token::Accent];
        CHECK(v.color[0] == doctest::Approx(a.r / 255.0f));
        CHECK(v.color[1] == doctest::Approx(a.g / 255.0f));
        CHECK(v.color[2] == doctest::Approx(a.b / 255.0f));
        CHECK(v.color[3] == 1.0f);
    }
    CHECK(minx == 10.0f);
    CHECK(miny == 20.0f);
    CHECK(maxx == 40.0f);
    CHECK(maxy == 60.0f);
}

TEST_CASE("draw data: linear color space converts tokens, sRGB passes them through") {
    Fixture f;
    f.list.cmds.push_back(FillCmd{{0, 0, 1, 1}, Token::Text});
    f.run({.colorSpace = ColorSpace::Linear});
    const LinearRgb l = toLinear(f.theme[Token::Text]);
    CHECK(f.data.vertices[0].color[0] == doctest::Approx(l.r));
    CHECK(f.data.vertices[0].color[2] == doctest::Approx(l.b));
}

TEST_CASE("draw data: glyphs map texel for texel and skip blanks") {
    Fixture f;
    Canvas canvas(f.theme, f.metrics, f.list);
    canvas.text(0, 0, f.metrics.cellH(), FontRole::Grid, Token::Text, "A B");
    f.run();
    REQUIRE(f.data.batches.size() == 1);
    CHECK(f.data.batches[0].indexCount == 12); // the space has no glyph
    const AtlasGlyph* g = f.atlas.glyph(f.metrics.grid.pxSize, false, U'A');
    REQUIRE(g);
    const DrawVertex& tl = f.data.vertices[0];
    const DrawVertex& br = f.data.vertices[2];
    CHECK(br.pos[0] - tl.pos[0] == asFloat(g->w));
    CHECK(br.pos[1] - tl.pos[1] == asFloat(g->h));
    CHECK(tl.uv[0] == doctest::Approx(asFloat(g->u) * kTexel));
    CHECK(br.uv[0] == doctest::Approx(asFloat(g->u + g->w) * kTexel));
    CHECK(tl.pos[0] == asFloat(static_cast<int>(tl.pos[0]))); // whole pixels
    // Second glyph one advance to the right of the first, plus its own bearing.
    const AtlasGlyph* b = f.atlas.glyph(f.metrics.grid.pxSize, false, U'B');
    CHECK(f.data.vertices[4].pos[0] - tl.pos[0] ==
          asFloat(2 * f.metrics.grid.advance + b->bearingX - g->bearingX));
}

TEST_CASE("draw data: text clips on the CPU and shifts its UVs") {
    Fixture f;
    const AtlasGlyph* g = f.atlas.glyph(f.metrics.grid.pxSize, false, U'M');
    REQUIRE(g);
    const int baseline = f.metrics.grid.baselineIn(f.metrics.cellH());
    const int gx = g->bearingX, gy = baseline - g->bearingY;
    TextCmd t;
    t.boxH = f.metrics.cellH();
    t.utf8 = "M";
    t.clip = Rect{gx + 2, gy + 1, 3, 4};
    f.list.cmds.push_back(t);
    f.run();
    REQUIRE(f.data.vertices.size() == 4);
    const DrawVertex& tl = f.data.vertices[0];
    const DrawVertex& br = f.data.vertices[2];
    CHECK(tl.pos[0] == asFloat(gx + 2));
    CHECK(tl.pos[1] == asFloat(gy + 1));
    CHECK(br.pos[0] == asFloat(gx + 5));
    CHECK(br.pos[1] == asFloat(gy + 5));
    CHECK(tl.uv[0] == doctest::Approx(asFloat(g->u + 2) * kTexel));
    CHECK(tl.uv[1] == doctest::Approx(asFloat(g->v + 1) * kTexel));
    CHECK(br.uv[0] == doctest::Approx(asFloat(g->u + 5) * kTexel));

    f.list.cmds.clear();
    t.clip = Rect{-100, -100, 5, 5}; // fully outside
    f.list.cmds.push_back(t);
    f.run();
    CHECK(f.data.vertices.empty());
    CHECK(f.data.batches.empty());
}

TEST_CASE("draw data: images batch on their own texture, opaque, filtered by accept_image") {
    Fixture f;
    f.list.cmds.push_back(FillCmd{{0, 0, 4, 4}, Token::Editor});
    f.list.cmds.push_back(ImageCmd{{10, 10, 20, 20}, 7, {0, 1, 1, 0}});
    f.list.cmds.push_back(ImageCmd{{10, 10, 20, 20}, 9});
    f.list.cmds.push_back(ImageCmd{{10, 10, 20, 20}, kNoTexture});
    f.list.cmds.push_back(FillCmd{{0, 0, 4, 4}, Token::Editor});
    f.list.cmds.push_back(FillCmd{{4, 4, 4, 4}, Token::Line});
    f.run({.acceptImage = [](TextureId id) { return id == 7; }});
    REQUIRE(f.data.batches.size() == 3);
    CHECK(f.data.batches[0].texture == kFontAtlasTexture);
    CHECK(f.data.batches[1].texture == 7);
    CHECK(f.data.batches[1].opaque);
    CHECK(f.data.batches[2].texture == kFontAtlasTexture);
    CHECK(f.data.batches[2].indexCount == 12); // consecutive fills merge
    const DrawVertex& tl = f.vertex(1, 0);
    CHECK(tl.uv[0] == 0.0f);
    CHECK(tl.uv[1] == 1.0f); // v flipped as the UvRect asked
    CHECK(tl.color[3] == 1.0f);
    std::uint32_t total = 0;
    for (const auto& b : f.data.batches) {
        CHECK(b.indexOffset == total);
        total += b.indexCount;
    }
    CHECK(total == f.data.indices.size());
}

TEST_CASE("draw data: tessellate appends; atlas_rgba expands coverage to white RGBA") {
    Fixture f;
    f.list.cmds.push_back(FillCmd{{0, 0, 1, 1}, Token::Editor});
    f.run();
    tessellate(f.list, f.theme, f.metrics, f.atlas, {}, f.data);
    CHECK(f.data.vertices.size() == 8);
    CHECK(f.data.indices[6] == 4);
    CHECK(f.data.batches.size() == 1);

    std::vector<std::uint8_t> rgba;
    atlasRgba(f.atlas, {0, 0, 2, 1}, rgba);
    REQUIRE(rgba.size() == 8);
    CHECK(rgba[0] == 255);
    CHECK(rgba[3] == 255); // white texel
    CHECK(rgba[4] == 255);
    CHECK(rgba[7] == 0); // empty border
}
