#include <doctest/doctest.h>

#include "vimkorin/error.hpp"
#include "vimkorin/font_atlas.hpp"

#include <stdexcept>
#include <string>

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

TEST_CASE("font atlas: a full atlas draws new glyphs blank instead of failing") {
    FontAtlas atlas;
    CHECK_FALSE(atlas.full());
    char32_t cp = 0x21;
    for (; cp < 0x2000 && !atlas.full(); ++cp) atlas.glyph(400, cp % 2 == 0, cp);
    REQUIRE(atlas.full());
    CHECK(atlas.glyph(400, false, U'\u00C6') == nullptr);  // new, and no room
    CHECK(atlas.glyph(400, false, U'\u00C6') == nullptr);  // cached blank
    atlas.reset();
    CHECK_FALSE(atlas.full());
    CHECK(atlas.glyph(400, false, U'\u00C6') != nullptr);
}

namespace {
struct FontError {
    std::string message;
};
[[noreturn]] void throw_font_error(const char* message) { throw FontError{message}; }
}  // namespace

TEST_CASE("font atlas: font errors go through the fatal handler") {
    CHECK_THROWS_AS(FontAtlas("/nonexistent/regular.ttf", "/nonexistent/bold.ttf"), std::runtime_error);
    const auto previous = set_fatal_handler(throw_font_error);
    try {
        FontAtlas atlas("/nonexistent/regular.ttf", "/nonexistent/bold.ttf");
        FAIL("constructed");
    } catch (const FontError& e) {
        CHECK(e.message == "cannot load font: /nonexistent/regular.ttf");
    }
    CHECK(set_fatal_handler(previous) == throw_font_error);
}
