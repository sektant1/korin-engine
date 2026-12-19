#include "korin/ui/text_view.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("text cursor: only Insert blinks and motion restarts visible time") {
    Theme theme;
    CursorBlink blink;
    blink.reset(0);
    CHECK(blink.visible(theme, Mode::Insert, true, 499));
    CHECK_FALSE(blink.visible(theme, Mode::Insert, true, 500));
    CHECK_FALSE(blink.visible(theme, Mode::Insert, true, 1029));
    CHECK(blink.visible(theme, Mode::Insert, true, 1030));
    CHECK_FALSE(blink.visible(theme, Mode::Insert, true, 1560));
    CHECK(blink.nextDeadline(theme, Mode::Insert, true, 499) == 500);
    CHECK(blink.nextDeadline(theme, Mode::Insert, true, 500) == 1030);
    for (auto mode : {Mode::Normal, Mode::Visual, Mode::VisualLine}) {
        CHECK(blink.visible(theme, mode, true, 600));
        CHECK(blink.nextDeadline(theme, mode, true, 600) == -1);
    }
    CHECK(blink.visible(theme, Mode::Insert, false, 600));
    theme.reduceMotion = true;
    CHECK(blink.visible(theme, Mode::Insert, true, 600));
    CHECK(blink.nextDeadline(theme, Mode::Insert, true, 600) == -1);
    theme.reduceMotion = false;
    blink.reset(600);
    CHECK(blink.visible(theme, Mode::Insert, true, 600));
    CHECK(blink.nextDeadline(theme, Mode::Insert, true, 600) == 1100);
}

TEST_CASE("text view: blocks reverse wide glyphs and clip clusters at each scale") {
    Theme theme;
    for (int scale : {1, 2, 3}) {
        auto m = makeCellMetrics(theme, scale, .6f, 1.02f, .3f);
        TextState state;
        state.grid = {3,
                      1,
                      {{"界", Token::CodeText, Token::CodeBg, false, 2},
                       {"", Token::CodeText, Token::CodeBg, false, 0},
                       {"é"}}};
        state.cursor = {0, 0, 2};
        for (auto mode : {Mode::Normal, Mode::Insert}) {
            state.mode = mode;
            DrawList list;
            Canvas canvas(theme, m, list);
            Rect bounds{10, 20, 3 * m.cellW(), m.cellH()};
            drawTextView(canvas, state, bounds, true, true);
            bool block = false, reverse = false, cluster = false;
            for (const auto& cmd : list.cmds) {
                if (auto f = std::get_if<FillCmd>(&cmd); f && f->color == Token::Accent) {
                    CHECK(f->rect == Rect{10, 20, 2 * m.cellW(), m.cellH()});
                    block = true;
                }
                if (auto t = std::get_if<TextCmd>(&cmd)) {
                    CHECK(t->clip.has_value());
                    if (t->utf8 == "界" && t->color == Token::Desk) {
                        reverse = true;
                    }
                    if (t->utf8 == "é") {
                        CHECK(t->x == 10 + 2 * m.cellW());
                        CHECK(t->cluster);
                        cluster = true;
                    }
                }
            }
            CHECK(block);
            CHECK(reverse);
            CHECK(cluster);
        }
    }
}

TEST_CASE("text view: unfocused outline and hidden cursor preserve text") {
    Theme theme;
    auto m = makeCellMetrics(theme, 1, .6f, 1.02f, .3f);
    TextState state;
    state.grid = {1, 1, {{"x"}}};
    for (bool focused : {false, true}) {
        DrawList list;
        Canvas canvas(theme, m, list);
        drawTextView(canvas, state, {0, 0, m.cellW(), m.cellH()}, focused, false);
        int accentRects = 0;
        for (const auto& cmd : list.cmds) {
            if (auto f = std::get_if<FillCmd>(&cmd); f && f->color == Token::Accent) {
                ++accentRects;
            }
            if (auto t = std::get_if<TextCmd>(&cmd)) {
                CHECK(t->color == Token::CodeText);
            }
        }
        CHECK(accentRects == (focused ? 0 : 4));
    }
}

TEST_CASE("text view: empty grids and out of bounds cursors are safe") {
    Theme theme;
    auto m = makeCellMetrics(theme, 1, .6f, 1.02f, .3f);
    DrawList list;
    Canvas canvas(theme, m, list);
    TextState state;
    drawTextView(canvas, state, {0, 0, 10, 19}, true, true);
    REQUIRE(list.cmds.size() == 1);
    state.grid = {1, 1, {{" "}}};
    state.cursor = {10, 10, 1};
    drawTextView(canvas, state, {0, 0, 0, 0}, true, true);
    CHECK(list.cmds.size() == 1);
}
