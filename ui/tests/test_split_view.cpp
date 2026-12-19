#include "korin/ui/split_view.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}
} // namespace

TEST_CASE("cells map to whole pixels; the last row/column absorbs the remainder") {
    const auto m = metrics(1); // 10 x 19
    const Rect area{0, 0, 805, 400};
    const CellRect grid = gridFor(area, m);
    CHECK(grid == CellRect{0, 0, 80, 21});
    CHECK(cellsToPx({0, 0, 40, 10}, grid, area, m) == Rect{0, 0, 400, 190});
    CHECK(cellsToPx({41, 0, 39, 21}, grid, area, m) == Rect{410, 0, 395, 400});
}

TEST_CASE("frame: editor fills, centred 1 px separators, 1 px accent focus outline") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        LayoutTree t;
        const WindowId a = t.vsplit(1);
        const Rect area{0, 0, 90 * m.cellW(), 30 * m.cellH()};
        const CellRect grid = gridFor(area, m);
        DrawList dl;
        Canvas c(th, m, dl);
        auto views = drawSplitView(c, t.layout(grid), grid, area);
        drawFocusOutline(c, views, a);
        REQUIRE(views.size() == 2);
        int lineRules = 0, accent = 0;
        for (const auto& cmd : dl.cmds) {
            const auto& f = std::get<FillCmd>(cmd);
            if (f.color == Token::Line) {
                ++lineRules;
                CHECK(f.rect.w == s); // 1 logical px
                // centred in the separator column
                const int colX = views[0].px.right();
                CHECK(f.rect.x == colX + (m.cellW() - s) / 2);
            }
            if (f.color == Token::Accent) {
                ++accent;
                CHECK((f.rect.w == s || f.rect.h == s));
                CHECK(f.rect.x >= views[0].px.x);
                CHECK(f.rect.right() <= views[0].px.right());
            }
        }
        CHECK(lineRules == 1);
        CHECK(accent == 4);
    }
}
