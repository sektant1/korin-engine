#include "korin/ui/layout_tree.h"

#include <cstdlib>
#include <doctest/doctest.h>
#include <set>

using namespace kr::ui;

namespace {
const CellRect kArea{0, 0, 81, 40};

// Every window and separator tiles the area exactly once.
void check_tiles(const Layout& l, CellRect area) {
    long cells = 0;
    for (const auto& w : l.windows) {
        cells += long(w.rect.cols) * w.rect.rows;
    }
    for (const auto& s : l.separators) {
        cells += long(s.rect.cols) * s.rect.rows;
    }
    CHECK(cells == long(area.cols) * area.rows);
    for (const auto& w : l.windows) {
        CHECK(w.rect.col >= area.col);
        CHECK(w.rect.row >= area.row);
        CHECK(w.rect.right() <= area.right());
        CHECK(w.rect.bottom() <= area.bottom());
    }
}
} // namespace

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
    const WindowId a = t.vsplit(1); // [a | 1]
    const WindowId b = t.hsplit(1); // [a | b / 1]
    const WindowId c = t.vsplit(a); // [c | a | b / 1]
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
    CHECK_FALSE(t.close(1)); // last window stays
    CHECK_FALSE(t.close(99));
}

TEST_CASE("closing inside a nested subtree keeps the rest intact") {
    LayoutTree t;
    const WindowId a = t.vsplit(1); // [a | 1]
    const WindowId b = t.hsplit(1); // [a | b/1]
    const WindowId c = t.vsplit(b); // [a | (c|b)/1]
    CHECK(t.close(a));              // [(c|b)/1]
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
        for (const auto& s : l.separators) {
            CHECK(s.rect.cols >= 0);
        }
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
    const WindowId top = t.hsplit(1); // two stacked windows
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
    CHECK(t.close(top)); // the old root's parent pointers are still right
    CHECK(t.window_count() == 1);
}

// --- Pinned side window --------------------------------------------------------------

namespace {
const CellRect& rect_of(const Layout& l, WindowId id) {
    const WindowRect* w = l.find(id);
    REQUIRE(w);
    return w->rect;
}

// The pinned window is the full-height leftmost column, `cols` wide.
void check_pinned(const LayoutTree& t, WindowId pin, int cols) {
    const Layout l = t.layout(kArea);
    const CellRect& r = rect_of(l, pin);
    CHECK(r == CellRect{0, 0, cols, kArea.rows});
    check_tiles(l, kArea);
}
} // namespace

TEST_CASE("pinned: splits, split_root and move_to_edge never move the pinned window") {
    LayoutTree t;
    const WindowId pin = t.pin_left(20);
    CHECK(t.pinned() == pin);
    CHECK(t.pin_left(30) == pin); // only one
    check_pinned(t, pin, 20);
    CHECK(t.split(pin, SplitAxis::vertical) == kNoWindow);
    CHECK(t.split(pin, SplitAxis::horizontal) == kNoWindow);
    const WindowId a = t.split(1, SplitAxis::vertical);
    const WindowId b = t.split(a, SplitAxis::horizontal);
    check_pinned(t, pin, 20);
    const WindowId top = t.split_root(SplitAxis::horizontal);
    check_pinned(t, pin, 20);
    CHECK(rect_of(t.layout(kArea), top).col == 21); // right of the pin, full width of the rest
    CHECK(rect_of(t.layout(kArea), top).cols == kArea.cols - 21);
    const WindowId left = t.split_root(SplitAxis::vertical);
    check_pinned(t, pin, 20);
    CHECK(rect_of(t.layout(kArea), left).col == 21);
    for (bool first : {true, false}) {
        for (SplitAxis ax : {SplitAxis::vertical, SplitAxis::horizontal}) {
            CHECK(t.move_to_edge(b, ax, first));
            check_pinned(t, pin, 20);
        }
    }
    CHECK_FALSE(t.move_to_edge(pin, SplitAxis::vertical, false));
    CHECK(t.exchange(pin) == kNoWindow);
    t.equalize();
    check_pinned(t, pin, 20);
}

TEST_CASE("pinned: the last unpinned window can't be exchanged with it; closing unpins") {
    LayoutTree t;
    const WindowId pin = t.pin_left(20);
    CHECK(t.exchange(1) == kNoWindow);
    CHECK_FALSE(t.move_to_edge(1, SplitAxis::vertical, true));
    CHECK(t.close(1));
    CHECK(t.windows() == std::vector<WindowId>{pin});
    // A new window comes back to the right of it.
    const WindowId w = t.split_root(SplitAxis::vertical);
    check_pinned(t, pin, 20);
    CHECK(rect_of(t.layout(kArea), w).col == 21);
    CHECK(t.close(pin));
    CHECK(t.pinned() == kNoWindow);
    CHECK(t.windows() == std::vector<WindowId>{w});
}

TEST_CASE("pinned: resizing it keeps a fixed width that follows window resizes") {
    LayoutTree t;
    const WindowId pin = t.pin_left(20);
    CHECK(t.resize(pin, SplitAxis::vertical, 5, kArea));
    check_pinned(t, pin, 25);
    const CellRect wide{0, 0, 161, 40};
    CHECK(rect_of(t.layout(wide), pin).cols == 25);
}

// --- Sizes ---------------------------------------------------------------------------

TEST_CASE("resize grows or shrinks a window by moving the nearest separator") {
    LayoutTree t;
    const WindowId left = t.split(1, SplitAxis::vertical); // [left | 1], 40 + 1 + 40
    CHECK(rect_of(t.layout(kArea), left).cols == 40);
    CHECK(t.resize(left, SplitAxis::vertical, 5, kArea));
    CHECK(rect_of(t.layout(kArea), left).cols == 45);
    CHECK(rect_of(t.layout(kArea), 1).cols == 35);
    CHECK(t.resize(1, SplitAxis::vertical, 10, kArea)); // second child: the separator moves left
    CHECK(rect_of(t.layout(kArea), 1).cols == 45);
    CHECK_FALSE(t.resize(1, SplitAxis::horizontal, 3, kArea)); // no horizontal split
    // A share, not a fixed size: it scales with the area.
    CHECK(std::abs(rect_of(t.layout({0, 0, 161, 40}), 1).cols - 90) <= 1);
    check_tiles(t.layout(kArea), kArea);
}

TEST_CASE("resize takes what the nearest split can't give from the next one up") {
    LayoutTree t;
    const WindowId a = t.split(1, SplitAxis::vertical);        // [a | 1]
    const WindowId b = t.split(1, SplitAxis::vertical);        // [a | [b | 1]]
    CHECK(t.set_size(1, SplitAxis::vertical, 1000, kArea));    // maximize, like <C-w>|
    CHECK(rect_of(t.layout(kArea), 1).cols == kArea.cols - 4); // a and b keep one column
    CHECK(rect_of(t.layout(kArea), a).cols == 1);
    CHECK(rect_of(t.layout(kArea), b).cols == 1);
    CHECK(t.set_size(1, SplitAxis::vertical, 10, kArea));
    CHECK(rect_of(t.layout(kArea), 1).cols == 10);
    check_tiles(t.layout(kArea), kArea);
}

TEST_CASE("equalize counts windows along each axis") {
    LayoutTree t;
    const WindowId a = t.split(1, SplitAxis::vertical);
    t.split(1, SplitAxis::vertical); // [a | [b | 1]]: a gets half by default
    CHECK(rect_of(t.layout(kArea), a).cols == 40);
    t.equalize();
    const Layout l = t.layout(kArea); // 81 = 3 windows + 2 separators: 26 or 27 each
    for (const auto& w : l.windows) {
        CHECK(std::abs(w.rect.cols - 26) <= 1);
    }
}

TEST_CASE("drag_separator moves the separator in Layout::separators order") {
    LayoutTree t;
    const WindowId top = t.split(1, SplitAxis::horizontal); // [top / 1], 20 + 1 + 19
    const Layout before = t.layout(kArea);
    REQUIRE(before.separators.size() == 1);
    CHECK(before.separators[0].split == kArea);
    CHECK(t.drag_separator(0, -5, kArea));
    CHECK(rect_of(t.layout(kArea), top).rows == rect_of(before, top).rows - 5);
    CHECK_FALSE(t.drag_separator(3, 1, kArea));
    t.drag_separator(0, -100, kArea);
    CHECK(rect_of(t.layout(kArea), top).rows == 1); // never below one row
}

// --- Moving windows ------------------------------------------------------------------

TEST_CASE("exchange swaps places with the sibling window") {
    LayoutTree t;
    const WindowId left = t.split(1, SplitAxis::vertical);
    const CellRect where = rect_of(t.layout(kArea), left);
    CHECK(t.exchange(left) == 1);
    CHECK(rect_of(t.layout(kArea), 1) == where);
    CHECK(t.windows() == std::vector<WindowId>{1, left});
}

TEST_CASE("move_to_edge puts a window along a whole side") {
    LayoutTree t;
    const WindowId a = t.split(1, SplitAxis::vertical);
    const WindowId b = t.split(1, SplitAxis::horizontal);   // [a | [b / 1]]
    CHECK(t.move_to_edge(b, SplitAxis::horizontal, false)); // <C-w>J: bottom, full width
    const CellRect r = rect_of(t.layout(kArea), b);
    CHECK(r.col == 0);
    CHECK(r.cols == kArea.cols);
    CHECK(r.bottom() == kArea.bottom());
    CHECK(t.move_to_edge(a, SplitAxis::vertical, false)); // <C-w>L
    CHECK(rect_of(t.layout(kArea), a).right() == kArea.right());
    CHECK(rect_of(t.layout(kArea), a).rows == kArea.rows);
    check_tiles(t.layout(kArea), kArea);
}

TEST_CASE("pinned: maximizing another window never squeezes the pinned one") {
    LayoutTree t;
    const WindowId pin = t.pin_left(20);
    const WindowId a = t.split(1, SplitAxis::vertical);
    CHECK(t.set_size(a, SplitAxis::vertical, 1000, kArea));
    check_pinned(t, pin, 20);
    CHECK(rect_of(t.layout(kArea), 1).cols == 1);
    CHECK_FALSE(t.resize(1, SplitAxis::vertical, -5, kArea)); // only the pinned split is left
    check_pinned(t, pin, 20);
}

TEST_CASE("layout files: serialize and parse give back the same windows and sizes") {
    LayoutTree t;
    const CellRect area{0, 0, 120, 40};
    const WindowId pinned = t.pin_left(30);
    const WindowId a = t.vsplit(1);
    const WindowId b = t.hsplit(1);
    t.resize(a, SplitAxis::vertical, 7, area);
    t.resize(b, SplitAxis::horizontal, -3, area);
    const std::string text = t.serialize();
    CHECK(text.starts_with("pinned "));

    auto back = LayoutTree::parse(text);
    REQUIRE(back);
    CHECK(back->pinned() == pinned);
    CHECK(back->windows() == t.windows());
    const Layout la = t.layout(area), lb = back->layout(area);
    REQUIRE(la.windows.size() == lb.windows.size());
    for (std::size_t i = 0; i < la.windows.size(); ++i) {
        CHECK(la.windows[i].id == lb.windows[i].id);
        CHECK(la.windows[i].rect == lb.windows[i].rect);
    }
    CHECK(back->serialize() == text);
    // New windows never reuse an id from the file.
    const WindowId fresh = back->vsplit(a);
    CHECK(fresh > std::max(std::max(pinned, a), std::max(b, WindowId{1})));
}

TEST_CASE("layout files: malformed text is refused") {
    CHECK_FALSE(LayoutTree::parse(""));
    CHECK_FALSE(LayoutTree::parse("window 0\n"));
    CHECK_FALSE(LayoutTree::parse("split v 0.5 0\nwindow 1\n"));                         // missing child
    CHECK_FALSE(LayoutTree::parse("split v 0.5 0\nwindow 1\nwindow 1\n"));               // duplicate id
    CHECK_FALSE(LayoutTree::parse("split x 0.5 0\nwindow 1\nwindow 2\n"));               // axis
    CHECK_FALSE(LayoutTree::parse("split v 1.5 0\nwindow 1\nwindow 2\n"));               // ratio
    CHECK_FALSE(LayoutTree::parse("window 1\nwindow 2\n"));                              // trailing node
    CHECK_FALSE(LayoutTree::parse("pinned 2 30\nsplit v 0.5 30\nwindow 1\nwindow 2\n")); // not left
    std::string deep;
    for (int i = 0; i < 1000; ++i) {
        deep += "split v 0.5 0\n";
    }
    CHECK_FALSE(LayoutTree::parse(deep));
    auto one = LayoutTree::parse("window 7\n");
    REQUIRE(one);
    CHECK(one->windows() == std::vector<WindowId>{7});
}
