#include <doctest/doctest.h>

#include "vimkorin/font_atlas.hpp"

using namespace vimkorin;

namespace {
bool contains(Rect outer, Rect inner) {
    return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() &&
           inner.bottom() <= outer.bottom();
}
}  // namespace

TEST_CASE("font atlas: the dirty rect covers only the glyphs added since the last upload") {
    FontAtlas atlas;
    CHECK(atlas.dirty_rect() == Rect{0, 0, FontAtlas::kSize, FontAtlas::kSize});  // never uploaded
    atlas.clear_dirty();
    CHECK_FALSE(atlas.dirty());

    const AtlasGlyph* a = atlas.glyph(16, false, U'A');
    REQUIRE(a);
    const AtlasGlyph* b = atlas.glyph(16, true, U'B');
    REQUIRE(b);
    REQUIRE(atlas.dirty());
    const Rect d = atlas.dirty_rect();
    CHECK(contains(d, {a->u, a->v, a->w, a->h}));
    CHECK(contains(d, {b->u, b->v, b->w, b->h}));
    CHECK(d.w * d.h < 64 * 64);  // a corner, not the 2048x2048 atlas

    atlas.clear_dirty();
    atlas.glyph(16, false, U'A');  // already there: nothing to upload
    CHECK_FALSE(atlas.dirty());
    CHECK_FALSE(atlas.glyph(16, false, U' '));  // blank glyphs take no texels
    CHECK_FALSE(atlas.dirty());

    atlas.reset();
    CHECK(atlas.dirty_rect() == Rect{0, 0, FontAtlas::kSize, FontAtlas::kSize});
}
