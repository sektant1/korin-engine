#include <doctest/doctest.h>

#include "vimkorin/layout_tree.hpp"

#include <set>

using namespace vimkorin;

namespace {
const CellRect kArea{0, 0, 81, 40};

// Every window and separator tiles the area exactly once.
void check_tiles(const Layout& l, CellRect area) {
    long cells = 0;
    for (const auto& w : l.windows) cells += long(w.rect.cols) * w.rect.rows;
    for (const auto& s : l.separators) cells += long(s.rect.cols) * s.rect.rows;
    CHECK(cells == long(area.cols) * area.rows);
    for (const auto& w : l.windows) {
        CHECK(w.rect.col >= area.col);
        CHECK(w.rect.row >= area.row);
        CHECK(w.rect.right() <= area.right());
        CHECK(w.rect.bottom() <= area.bottom());
    }
}
}  // namespace

TEST_CASE("a new tree is one window filling the area") {
    LayoutTree t;
    CHECK(t.window_count() == 1);
    CHECK(t.windows() == std::vector<WindowId>{1});
    auto l = t.layout(kArea);
    REQUIRE(l.windows.size() == 1);
    CHECK(l.windows[0].rect == kArea);
    CHECK(l.separators.empty());
}

TEST_CASE(":vsp puts the new window on the left, with a separator column") {
    LayoutTree t;
    const WindowId w2 = t.vsplit(1);
    CHECK(w2 == 2);
    CHECK(t.windows() == std::vector<WindowId>{2, 1});
    auto l = t.layout(kArea);
    REQUIRE(l.windows.size() == 2);
    CHECK(l.windows[0].rect == CellRect{0, 0, 40, 40});
    CHECK(l.windows[1].rect == CellRect{41, 0, 40, 40});
    REQUIRE(l.separators.size() == 1);
    CHECK(l.separators[0].axis == SplitAxis::vertical);
    CHECK(l.separators[0].rect == CellRect{40, 0, 1, 40});
    check_tiles(l, kArea);
}

TEST_CASE(":sp puts the new window above, with a separator row") {
    LayoutTree t;
    const WindowId w2 = t.hsplit(1);
    auto l = t.layout(kArea);
    CHECK(l.find(w2)->rect == CellRect{0, 0, 81, 20});
    CHECK(l.find(1)->rect == CellRect{0, 21, 81, 19});
    CHECK(l.separators[0].rect == CellRect{0, 20, 81, 1});
    check_tiles(l, kArea);
}

TEST_CASE("nested splits tile the area and ids stay unique") {
    LayoutTree t;
    const WindowId a = t.vsplit(1);   // [a | 1]
    const WindowId b = t.hsplit(1);   // [a | b / 1]
    const WindowId c = t.vsplit(a);   // [c | a | b / 1]
    std::set<WindowId> ids{1, a, b, c};
    CHECK(ids.size() == 4);
    CHECK(t.windows() == std::vector<WindowId>{c, a, b, 1});
    const CellRect area{3, 2, 97, 31};
    auto l = t.layout(area);
    CHECK(l.windows.size() == 4);
    CHECK(l.separators.size() == 3);
    check_tiles(l, area);
    // b sits above 1, both right of the first separator column
    CHECK(l.find(b)->rect.col == l.find(1)->rect.col);
    CHECK(l.find(b)->rect.bottom() + 1 == l.find(1)->rect.row);
}

TEST_CASE("closing a window gives its space back to the sibling") {
    LayoutTree t;
    const WindowId a = t.vsplit(1);
    const WindowId b = t.hsplit(1);
    CHECK(t.close(b));
    CHECK_FALSE(t.contains(b));
    auto l = t.layout(kArea);
    CHECK(l.find(1)->rect == CellRect{41, 0, 40, 40});
    CHECK(t.close(a));
    CHECK(t.layout(kArea).find(1)->rect == kArea);
    CHECK_FALSE(t.close(1));  // last window stays
    CHECK_FALSE(t.close(99));
}

TEST_CASE("closing inside a nested subtree keeps the rest intact") {
    LayoutTree t;
    const WindowId a = t.vsplit(1);  // [a | 1]
    const WindowId b = t.hsplit(1);  // [a | b/1]
    const WindowId c = t.vsplit(b);  // [a | (c|b)/1]
    CHECK(t.close(a));               // [(c|b)/1]
    CHECK(t.windows() == std::vector<WindowId>{c, b, 1});
    auto l = t.layout(kArea);
    check_tiles(l, kArea);
    CHECK(l.find(c)->rect.row == 0);
    CHECK(t.close(c));
    CHECK(t.close(b));
    CHECK(t.windows() == std::vector<WindowId>{1});
}

TEST_CASE("unknown targets are rejected") {
    LayoutTree t;
    CHECK(t.split(42, SplitAxis::vertical) == kNoWindow);
    CHECK(t.window_count() == 1);
}

TEST_CASE("tiny areas never produce negative sizes") {
    LayoutTree t;
    t.vsplit(1);
    t.vsplit(1);
    for (int cols = 0; cols < 6; ++cols) {
        CAPTURE(cols);
        auto l = t.layout({0, 0, cols, 3});
        for (const auto& w : l.windows) {
            CHECK(w.rect.cols >= 0);
            CHECK(w.rect.rows >= 0);
        }
        for (const auto& s : l.separators) CHECK(s.rect.cols >= 0);
        check_tiles(l, {0, 0, cols, 3});
    }
}

TEST_CASE("a split can keep a fixed size, like :30vsplit") {
    LayoutTree t;
    const WindowId left = t.split(1, SplitAxis::vertical, 30);
    const auto L = t.layout({0, 0, 120, 40});
    CHECK(L.find(left)->rect.cols == 30);
    CHECK(L.find(1)->rect.cols == 120 - 30 - 1);
    // Too narrow: the fixed side gives way so the other keeps a column.
    const auto S = t.layout({0, 0, 20, 10});
    CHECK(S.find(left)->rect.cols == 18);
    CHECK(S.find(1)->rect.cols == 1);
}

TEST_CASE("split_root puts a full-height window at the left of everything") {
    LayoutTree t;
    const WindowId top = t.hsplit(1);  // two stacked windows
    const WindowId side = t.split_root(SplitAxis::vertical, 24);
    const auto L = t.layout({0, 0, 100, 30});
    CHECK(L.find(side)->rect == CellRect{0, 0, 24, 30});
    CHECK(L.find(top)->rect.col == 25);
    CHECK(L.find(1)->rect.col == 25);
    CHECK(t.windows() == std::vector<WindowId>{side, top, 1});
    // Closing it gives the space back to the old layout.
    CHECK(t.close(side));
    const auto M = t.layout({0, 0, 100, 30});
    CHECK(M.find(top)->rect.cols == 100);
    CHECK(t.close(top));  // the old root's parent pointers are still right
    CHECK(t.window_count() == 1);
}
