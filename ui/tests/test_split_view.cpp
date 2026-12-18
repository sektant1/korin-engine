#include <doctest/doctest.h>

#include "vimkorin/split_view.hpp"

using namespace vimkorin;

namespace {
CellMetrics metrics(int scale) { return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f); }
}  // namespace

TEST_CASE("cells map to whole pixels; the last row/column absorbs the remainder") {
    const auto m = metrics(1);  // 10 x 19
    const Rect area{0, 0, 805, 400};
    const CellRect grid = grid_for(area, m);
    CHECK(grid == CellRect{0, 0, 80, 21});
    CHECK(cells_to_px({0, 0, 40, 10}, grid, area, m) == Rect{0, 0, 400, 190});
    CHECK(cells_to_px({41, 0, 39, 21}, grid, area, m) == Rect{410, 0, 395, 400});
}

TEST_CASE("frame: editor fills, centred 1 px separators, 1 px accent focus outline") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        LayoutTree t;
        const WindowId a = t.vsplit(1);
        const Rect area{0, 0, 90 * m.cell_w(), 30 * m.cell_h()};
        const CellRect grid = grid_for(area, m);
        DrawList dl;
        Canvas c(th, m, dl);
        auto views = draw_split_view(c, t.layout(grid), grid, area);
        draw_focus_outline(c, views, a);
        REQUIRE(views.size() == 2);
        int line_rules = 0, accent = 0;
        for (const auto& cmd : dl.cmds) {
            const auto& f = std::get<FillCmd>(cmd);
            if (f.color == Token::line) {
                ++line_rules;
                CHECK(f.rect.w == s);  // 1 logical px
                // centred in the separator column
                const int col_x = views[0].px.right();
                CHECK(f.rect.x == col_x + (m.cell_w() - s) / 2);
            }
            if (f.color == Token::accent) {
                ++accent;
                CHECK((f.rect.w == s || f.rect.h == s));
                CHECK(f.rect.x >= views[0].px.x);
                CHECK(f.rect.right() <= views[0].px.right());
            }
        }
        CHECK(line_rules == 1);
        CHECK(accent == 4);
    }
}
