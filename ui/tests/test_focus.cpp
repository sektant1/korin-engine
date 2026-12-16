#include <doctest/doctest.h>

#include "vimkorin/focus.hpp"

using namespace vimkorin;

TEST_CASE("only Ctrl+h/j/k/l map to focus directions") {
    CHECK(focus_direction({U'h', mod_ctrl}) == Direction::left);
    CHECK(focus_direction({U'j', mod_ctrl}) == Direction::down);
    CHECK(focus_direction({U'k', mod_ctrl}) == Direction::up);
    CHECK(focus_direction({U'l', mod_ctrl}) == Direction::right);
    CHECK_FALSE(focus_direction({U'h', mod_none}));
    CHECK_FALSE(focus_direction({U'h', mod_ctrl | mod_shift}));
    CHECK_FALSE(focus_direction({U'x', mod_ctrl}));
}

namespace {
// The sandbox layout: [a | b / 1]  (a: left column; b above 1 on the right)
struct ThreeWay {
    LayoutTree tree;
    WindowId a = tree.vsplit(1);
    WindowId b = tree.hsplit(1);
    Layout layout = tree.layout({0, 0, 81, 41});
};
}  // namespace

TEST_CASE("moving between three windows by geometry") {
    ThreeWay t;
    // right from a: b and 1 both qualify; b holds a's top row (the default anchor)
    CHECK(focus_neighbor(t.layout, t.a, Direction::right) == t.b);
    // ...but with the cursor near the bottom, 1 is the window beside it
    CHECK(focus_neighbor(t.layout, t.a, Direction::right, 35) == 1);
    CHECK(focus_neighbor(t.layout, t.b, Direction::down) == 1);
    CHECK(focus_neighbor(t.layout, 1, Direction::up) == t.b);
    CHECK(focus_neighbor(t.layout, t.b, Direction::left) == t.a);
    CHECK(focus_neighbor(t.layout, 1, Direction::left) == t.a);
}

TEST_CASE("no window in that direction keeps focus where it is") {
    ThreeWay t;
    CHECK(focus_neighbor(t.layout, t.a, Direction::left) == t.a);
    CHECK(focus_neighbor(t.layout, t.a, Direction::up) == t.a);
    CHECK(focus_neighbor(t.layout, t.a, Direction::down) == t.a);
    CHECK(focus_neighbor(t.layout, t.b, Direction::up) == t.b);
    CHECK(focus_neighbor(t.layout, 1, Direction::right) == 1);
    CHECK(focus_neighbor(t.layout, 99, Direction::right) == 99);
}

TEST_CASE("the nearest window wins over a farther one in line") {
    LayoutTree tree;            // [c | a | 1]
    const WindowId a = tree.vsplit(1);
    const WindowId c = tree.vsplit(a);
    const Layout l = tree.layout({0, 0, 90, 20});
    CHECK(focus_neighbor(l, c, Direction::right) == a);
    CHECK(focus_neighbor(l, a, Direction::right) == 1);
    CHECK(focus_neighbor(l, 1, Direction::left) == a);
}

TEST_CASE("vertical moves stay in their column in a 2x2 grid") {
    // [top_left / left] beside [top_right / 1]
    LayoutTree tree;
    const WindowId left = tree.vsplit(1);  // [left | 1]
    const WindowId top_left = tree.hsplit(left);
    const WindowId top_right = tree.hsplit(1);
    Layout l = tree.layout({0, 0, 81, 41});
    CHECK(focus_neighbor(l, top_left, Direction::down) == left);
    CHECK(focus_neighbor(l, top_right, Direction::down) == 1);
    CHECK(focus_neighbor(l, left, Direction::up) == top_left);
    CHECK(focus_neighbor(l, top_left, Direction::right) == top_right);
    CHECK(focus_neighbor(l, left, Direction::right) == 1);
}

TEST_CASE("zero-sized windows are skipped") {
    LayoutTree tree;
    const WindowId a = tree.vsplit(1);
    const Layout l = tree.layout({0, 0, 2, 5});  // a gets 1 col, 1 gets 0
    CHECK(focus_neighbor(l, a, Direction::right) == a);
}
