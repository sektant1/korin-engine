#include "korin/ui/key_notation.h"
#include "korin/ui/which_key.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

KeyAction act(std::string desc) {
    KeyAction a;
    a.fn = [](int) { return CommandResult{}; };
    a.desc = std::move(desc);
    return a;
}

Keymap sample_map() {
    Keymap k;
    k.set(parse_keys(" b"), act("build the game"));
    k.set(parse_keys(" B"), act("clean build"));
    k.set(parse_keys(" e"), act("toggle explorer"));
    k.set(parse_keys(" ws"), act("split"));
    k.set(parse_keys(" wv"), act("vsplit"));
    k.set(parse_keys(" x"), act("")); // callback, no desc: hidden
    k.set(parse_keys("gg"), act("top"));
    return k;
}

WhichKey open_sample(int n) {
    WhichKey wk;
    wk.open = true;
    wk.title = "explorer";
    wk.prefix = parse_keys(" ");
    wk.prefix_text = "Space";
    for (int i = 0; i < n; ++i) {
        wk.items.push_back({std::string(1, char('a' + i % 26)), "item", false});
    }
    return wk;
}
} // namespace

TEST_CASE("which key: lists the next keys after a prefix, groups with +") {
    const auto items = which_key_items(sample_map(), parse_keys(" "));
    REQUIRE(items.size() == 4);
    CHECK(items[0].key == "b");
    CHECK(items[0].label == "build the game");
    CHECK(items[1].key == "B");
    CHECK(items[2].key == "e");
    CHECK(items[3].key == "w");
    CHECK(items[3].group);
    CHECK(items[3].label == "+2 keys");

    WhichKeyGroups groups;
    groups[parse_keys(" w")] = "windows";
    CHECK(which_key_items(sample_map(), parse_keys(" "), groups)[3].label == "+windows");

    const auto w = which_key_items(sample_map(), parse_keys(" w"));
    REQUIRE(w.size() == 2);
    CHECK(w[0].label == "split");
    CHECK_FALSE(w[0].group);
}

TEST_CASE("which key: closed lays out nothing") {
    const auto L = layout_which_key(WhichKey{}, {0, 0, 800, 600}, {0, 0, 800, 600}, Theme{}, metrics(1));
    CHECK(L.box.empty());
}

TEST_CASE("which key: bottom right inside the panel, keys right-aligned in 6 cells") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect screen{0, 0, 1280 * s, 800 * s};
        const Rect panel{100 * s, 50 * s, 900 * s, 600 * s};
        auto wk = open_sample(4);
        wk.items[1].key = "<C-w>";
        wk.items[2].group = true;
        const auto L = layout_which_key(wk, panel, screen, th, m);
        CHECK(L.box.right() == panel.right() - m.px(th.spacing.s3));
        CHECK(L.box.bottom() == panel.bottom() - m.px(th.spacing.s3));
        CHECK(L.box.w >= kWhichKeyMinCols * m.cell_w());
        REQUIRE(L.cells.size() == 4);
        const int adv = m.cell_w();
        // Every key ends at the same x: the right edge of the 6-cell key column.
        const int key_end = L.cells[0].key.x + adv;
        CHECK(L.cells[1].key.x + 5 * adv == key_end);
        CHECK(L.cells[0].key.color == Token::accent);
        CHECK(L.cells[0].label.color == Token::text);
        CHECK(L.cells[2].label.color == Token::link);
        CHECK(L.cells[0].label.x == key_end + m.px(th.spacing.s2));
        REQUIRE(L.title.size() == 2);
        CHECK(L.title[0].bold);
        CHECK(L.title[1].text == "Space");
        CHECK(L.title[1].color == Token::muted);
    }
}

TEST_CASE("which key: many keys fill columns, the box stays on screen") {
    const Theme th;
    const auto m = metrics(1);
    const Rect screen{0, 0, 1280, 800};
    const auto L = layout_which_key(open_sample(24), screen, screen, th, m);
    REQUIRE(L.cells.size() == 24);
    CHECK(L.box.w <= kWhichKeyMaxCols * m.cell_w() + 2 * m.px(th.spacing.s3) + 2);
    CHECK(L.cells[1].key.x == L.cells[0].key.x); // down first
    CHECK(L.cells[23].key.x > L.cells[0].key.x); // then the next column
    CHECK(L.box.x >= 0);
    CHECK(L.box.y >= 0);

    Rect tiny{0, 0, 400, 200};
    const auto T = layout_which_key(open_sample(24), tiny, tiny, th, m);
    CHECK(T.box.bottom() <= tiny.bottom());
    CHECK(T.box.right() <= tiny.right());
}

TEST_CASE("which key: draws a chrome box with a line border") {
    const Theme th;
    const auto m = metrics(1);
    DrawList dl;
    Canvas c(th, m, dl);
    const Rect screen{0, 0, 800, 600};
    const auto L = layout_which_key(open_sample(3), screen, screen, th, m);
    draw_which_key(c, L);
    REQUIRE_FALSE(dl.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&dl.cmds[0]);
    REQUIRE(bg);
    CHECK(bg->color == Token::chrome);
    CHECK(bg->rect == L.box);
    int accent_texts = 0;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            accent_texts += t->color == Token::accent;
        }
    }
    CHECK(accent_texts == 3);
}
