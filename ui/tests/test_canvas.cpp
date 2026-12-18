#include "korin/ui/canvas.h"

#include <doctest/doctest.h>
#include <vector>

using namespace kr::ui;

namespace {
// JetBrains Mono: advance 600/1000 em, ascent 1020, descent 300 (approximate).
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

std::vector<FillCmd> fills(const DrawList& dl) {
    std::vector<FillCmd> v;
    for (const auto& c : dl.cmds) {
        if (auto f = std::get_if<FillCmd>(&c)) {
            v.push_back(*f);
        }
    }
    return v;
}
} // namespace

TEST_CASE("cell size derives from the grid font: advance x 1.2 x size, whole px") {
    const Theme th;
    auto m1 = metrics(1), m2 = metrics(2), m3 = metrics(3);
    CHECK(m1.grid.px_size == 16);
    CHECK(m1.cell_w() == 10); // 9.6 rounded
    CHECK(m1.cell_h() == 19); // 19.2 rounded
    CHECK(m2.cell_h() == 38); // 38.4
    CHECK(m3.cell_h() == 58); // 57.6
    CHECK(m1.small.px_size == th.fonts.small);
    CHECK(m3.small.px_size == 3 * th.fonts.small);
}

TEST_CASE("solid lines are whole physical pixels at 1x, 2x and 3x") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        auto m = metrics(s);
        DrawList dl;
        Canvas c(th, m, dl);
        c.hline(5, 7, 100, th.lines.border, Token::line);
        c.vline(9, 11, 50, th.lines.accent_edge, Token::accent);
        auto f = fills(dl);
        REQUIRE(f.size() == 2);
        CHECK(f[0].rect == Rect{5, 7, 100, 1 * s});
        CHECK(f[1].rect == Rect{9, 11, 2 * s, 50});
        CHECK(f[0].color == Token::line);
    }
}

TEST_CASE("dashed separators follow 3 on / 3 off, scaled by the integer factor") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        auto m = metrics(s);
        DrawList dl;
        Canvas c(th, m, dl);
        c.hline(0, 0, 20 * s, th.lines.separator, Token::line, LineStyle::dashed);
        auto f = fills(dl);
        // 20 logical px: dashes at 0, 6, 12, 18 (the last one clipped to 2).
        REQUIRE(f.size() == 4);
        CHECK(f[0].rect == Rect{0, 0, 3 * s, s});
        CHECK(f[1].rect == Rect{6 * s, 0, 3 * s, s});
        CHECK(f[2].rect == Rect{12 * s, 0, 3 * s, s});
        CHECK(f[3].rect == Rect{18 * s, 0, 2 * s, s});
    }
}

TEST_CASE("outline draws four non-overlapping edges inside the rect") {
    const Theme th;
    auto m = metrics(2);
    DrawList dl;
    Canvas c(th, m, dl);
    c.outline({10, 10, 40, 30}, 1, Token::accent);
    auto f = fills(dl);
    REQUIRE(f.size() == 4);
    CHECK(f[0].rect == Rect{10, 10, 40, 2});
    CHECK(f[1].rect == Rect{10, 38, 40, 2});
    CHECK(f[2].rect == Rect{10, 12, 2, 26});
    CHECK(f[3].rect == Rect{48, 12, 2, 26});
}

TEST_CASE("text runs sit on the character grid") {
    const Theme th;
    auto m = metrics(1);
    DrawList dl;
    Canvas c(th, m, dl);
    const int end = c.text(4, 0, m.cell_h(), FontRole::grid, Token::text, "a▾b");
    CHECK(end == 4 + 3 * m.cell_w());
    REQUIRE(dl.cmds.size() == 1);
    auto t = std::get<TextCmd>(dl.cmds[0]);
    CHECK(t.color == Token::text);
    CHECK(codepoint_count("héllo") == 5);
}

TEST_CASE("images keep the host's texture id and skip empty rects and no texture") {
    const Theme th;
    const auto m = metrics(1);
    DrawList dl;
    Canvas c(th, m, dl);
    c.image({10, 20, 300, 200}, 7, {0.0f, 1.0f, 1.0f, 0.0f}); // flipped v
    c.image({0, 0, 0, 10}, 7);
    c.image({0, 0, 10, 10}, kNoTexture);
    REQUIRE(dl.cmds.size() == 1);
    const auto* img = std::get_if<ImageCmd>(&dl.cmds[0]);
    REQUIRE(img);
    CHECK(img->rect == Rect{10, 20, 300, 200});
    CHECK(img->texture == 7);
    CHECK(img->uv == UvRect{0.0f, 1.0f, 1.0f, 0.0f});
}
