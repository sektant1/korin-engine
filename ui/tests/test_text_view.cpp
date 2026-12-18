#include "korin/ui/text_view.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("text cursor: only Insert blinks and motion restarts visible time") {
    Theme theme;
    CursorBlink blink;
    blink.reset(0);
    CHECK(blink.visible(theme, Mode::insert, true, 499));
    CHECK_FALSE(blink.visible(theme, Mode::insert, true, 500));
    CHECK_FALSE(blink.visible(theme, Mode::insert, true, 1029));
    CHECK(blink.visible(theme, Mode::insert, true, 1030));
    CHECK_FALSE(blink.visible(theme, Mode::insert, true, 1560));
    CHECK(blink.next_deadline(theme, Mode::insert, true, 499) == 500);
    CHECK(blink.next_deadline(theme, Mode::insert, true, 500) == 1030);
    for (auto mode : {Mode::normal, Mode::visual, Mode::visual_line}) {
        CHECK(blink.visible(theme, mode, true, 600));
        CHECK(blink.next_deadline(theme, mode, true, 600) == -1);
    }
    CHECK(blink.visible(theme, Mode::insert, false, 600));
    theme.reduce_motion = true;
    CHECK(blink.visible(theme, Mode::insert, true, 600));
    CHECK(blink.next_deadline(theme, Mode::insert, true, 600) == -1);
    theme.reduce_motion = false;
    blink.reset(600);
    CHECK(blink.visible(theme, Mode::insert, true, 600));
    CHECK(blink.next_deadline(theme, Mode::insert, true, 600) == 1100);
}

TEST_CASE("text view: blocks reverse wide glyphs and clip clusters at each scale") {
    Theme theme;
    for (int scale : {1, 2, 3}) {
        auto m = make_cell_metrics(theme, scale, .6f, 1.02f, .3f);
        TextState state;
        state.grid = {3,
                      1,
                      {{"界", Token::code_text, Token::code_bg, false, 2},
                       {"", Token::code_text, Token::code_bg, false, 0},
                       {"é"}}};
        state.cursor = {0, 0, 2};
        for (auto mode : {Mode::normal, Mode::insert}) {
            state.mode = mode;
            DrawList list;
            Canvas canvas(theme, m, list);
            Rect bounds{10, 20, 3 * m.cell_w(), m.cell_h()};
            draw_text_view(canvas, state, bounds, true, true);
            bool block = false, reverse = false, cluster = false;
            for (const auto& cmd : list.cmds) {
                if (auto f = std::get_if<FillCmd>(&cmd); f && f->color == Token::accent) {
                    CHECK(f->rect == Rect{10, 20, 2 * m.cell_w(), m.cell_h()});
                    block = true;
                }
                if (auto t = std::get_if<TextCmd>(&cmd)) {
                    CHECK(t->clip.has_value());
                    if (t->utf8 == "界" && t->color == Token::desk) {
                        reverse = true;
                    }
                    if (t->utf8 == "é") {
                        CHECK(t->x == 10 + 2 * m.cell_w());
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
    auto m = make_cell_metrics(theme, 1, .6f, 1.02f, .3f);
    TextState state;
    state.grid = {1, 1, {{"x"}}};
    for (bool focused : {false, true}) {
        DrawList list;
        Canvas canvas(theme, m, list);
        draw_text_view(canvas, state, {0, 0, m.cell_w(), m.cell_h()}, focused, false);
        int accent_rects = 0;
        for (const auto& cmd : list.cmds) {
            if (auto f = std::get_if<FillCmd>(&cmd); f && f->color == Token::accent) {
                ++accent_rects;
            }
            if (auto t = std::get_if<TextCmd>(&cmd)) {
                CHECK(t->color == Token::code_text);
            }
        }
        CHECK(accent_rects == (focused ? 0 : 4));
    }
}

TEST_CASE("text view: empty grids and out of bounds cursors are safe") {
    Theme theme;
    auto m = make_cell_metrics(theme, 1, .6f, 1.02f, .3f);
    DrawList list;
    Canvas canvas(theme, m, list);
    TextState state;
    draw_text_view(canvas, state, {0, 0, 10, 19}, true, true);
    REQUIRE(list.cmds.size() == 1);
    state.grid = {1, 1, {{" "}}};
    state.cursor = {10, 10, 1};
    draw_text_view(canvas, state, {0, 0, 0, 0}, true, true);
    CHECK(list.cmds.size() == 1);
}
