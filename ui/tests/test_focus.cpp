#include "korin/ui/focus.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("only Ctrl+h/j/k/l map to focus directions") {
    CHECK(focusDirection({U'h', ModCtrl}) == Direction::Left);
    CHECK(focusDirection({U'j', ModCtrl}) == Direction::Down);
    CHECK(focusDirection({U'k', ModCtrl}) == Direction::Up);
    CHECK(focusDirection({U'l', ModCtrl}) == Direction::Right);
    CHECK_FALSE(focusDirection({U'h', ModNone}));
    CHECK_FALSE(focusDirection({U'h', ModCtrl | ModShift}));
    CHECK_FALSE(focusDirection({U'x', ModCtrl}));
}

namespace {
// The sandbox layout: [a | b / 1]  (a: left column; b above 1 on the right)
struct ThreeWay {
    LayoutTree tree;
    WindowId a = tree.vsplit(1);
    WindowId b = tree.hsplit(1);
    Layout layout = tree.layout({0, 0, 81, 41});
};
} // namespace

TEST_CASE("moving between three windows by geometry") {
    ThreeWay t;
    // right from a: b and 1 both qualify; b holds a's top row (the default anchor)
    CHECK(focusNeighbor(t.layout, t.a, Direction::Right) == t.b);
    // ...but with the cursor near the bottom, 1 is the window beside it
    CHECK(focusNeighbor(t.layout, t.a, Direction::Right, 35) == 1);
    CHECK(focusNeighbor(t.layout, t.b, Direction::Down) == 1);
    CHECK(focusNeighbor(t.layout, 1, Direction::Up) == t.b);
    CHECK(focusNeighbor(t.layout, t.b, Direction::Left) == t.a);
    CHECK(focusNeighbor(t.layout, 1, Direction::Left) == t.a);
}

TEST_CASE("no window in that direction keeps focus where it is") {
    ThreeWay t;
    CHECK(focusNeighbor(t.layout, t.a, Direction::Left) == t.a);
    CHECK(focusNeighbor(t.layout, t.a, Direction::Up) == t.a);
    CHECK(focusNeighbor(t.layout, t.a, Direction::Down) == t.a);
    CHECK(focusNeighbor(t.layout, t.b, Direction::Up) == t.b);
    CHECK(focusNeighbor(t.layout, 1, Direction::Right) == 1);
    CHECK(focusNeighbor(t.layout, 99, Direction::Right) == 99);
}

TEST_CASE("the nearest window wins over a farther one in line") {
    LayoutTree tree; // [c | a | 1]
    const WindowId a = tree.vsplit(1);
    const WindowId c = tree.vsplit(a);
    const Layout l = tree.layout({0, 0, 90, 20});
    CHECK(focusNeighbor(l, c, Direction::Right) == a);
    CHECK(focusNeighbor(l, a, Direction::Right) == 1);
    CHECK(focusNeighbor(l, 1, Direction::Left) == a);
}

TEST_CASE("vertical moves stay in their column in a 2x2 grid") {
    // [top_left / left] beside [top_right / 1]
    LayoutTree tree;
    const WindowId left = tree.vsplit(1); // [left | 1]
    const WindowId topLeft = tree.hsplit(left);
    const WindowId topRight = tree.hsplit(1);
    Layout l = tree.layout({0, 0, 81, 41});
    CHECK(focusNeighbor(l, topLeft, Direction::Down) == left);
    CHECK(focusNeighbor(l, topRight, Direction::Down) == 1);
    CHECK(focusNeighbor(l, left, Direction::Up) == topLeft);
    CHECK(focusNeighbor(l, topLeft, Direction::Right) == topRight);
    CHECK(focusNeighbor(l, left, Direction::Right) == 1);
}

TEST_CASE("zero-sized windows are skipped") {
    LayoutTree tree;
    const WindowId a = tree.vsplit(1);
    const Layout l = tree.layout({0, 0, 2, 5}); // a gets 1 col, 1 gets 0
    CHECK(focusNeighbor(l, a, Direction::Right) == a);
}
