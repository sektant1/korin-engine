#include "korin/ui/tree_view.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

// The design system's TreeView preview.
//  0 scenes/ (open)   1 level_01.scene   2 menu.scene
//  3 scripts/ (open)  4 player.lua [+]   5 camera.lua
//  6 shaders/ 6 (closed)  7 grid.frag (hidden)
//  8 textures/ 14 (closed)  9 props 24  10 project.lua
TreeView sample() {
    TreeView t;
    t.items = {
        {"scenes/", 0, true, true},
        {"level_01.scene", 1},
        {"menu.scene", 1},
        {"scripts/", 0, true, true},
        {"player.lua", 1, false, false, "", true},
        {"camera.lua", 1},
        {"shaders/", 0, true, false, "6"},
        {"grid.frag", 1},
        {"textures/", 0, true, false, "14"},
        {"props", 0, false, false, "24"},
        {"project.lua", 0},
    };
    t.active = 1;
    t.cursor = 5;
    t.focused = true;
    return t;
}

const TreeRow& row_of(const TreeLayout& L, int item) {
    for (const auto& r : L.rows) {
        if (r.item == item) {
            return r;
        }
    }
    FAIL("no row for item " << item);
    return L.rows.front();
}

KeyEvent k(char32_t c, std::uint8_t mods = mod_none) {
    return {c, mods};
}
} // namespace

TEST_CASE("tree: children of closed folders are hidden") {
    const auto v = tree_visible_items(sample());
    CHECK(v == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 8, 9, 10});
}

TEST_CASE("tree: one grid row per visible item, markers by state") {
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_tree_view(sample(), {0, 0, 360, 20 * m.cell_h()}, th, m);
    REQUIRE(L.rows.size() == 10);
    CHECK(L.row_h == m.cell_h());
    CHECK(L.rows[3].y == 3 * m.cell_h());
    CHECK(row_of(L, 0).marker == "▾");
    CHECK(row_of(L, 6).marker == "▸");
    CHECK(row_of(L, 1).marker == ">");
    CHECK(row_of(L, 2).marker.empty());
    CHECK(row_of(L, 0).name_color == Token::link); // folder
    CHECK(row_of(L, 2).name_color == Token::text); // file
    CHECK(row_of(L, 2).marker_color == Token::muted);
}

TEST_CASE("tree: names line up whatever the marker, and indent 2 cells a level") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const auto L = layout_tree_view(sample(), {0, 0, 360 * s, 20 * m.cell_h()}, th, m);
        CHECK(row_of(L, 0).name_x == row_of(L, 9).name_x); // ▾ folder vs plain file
        CHECK(row_of(L, 1).name_x == row_of(L, 2).name_x); // > active vs plain
        CHECK(row_of(L, 1).name_x - row_of(L, 0).name_x == 2 * m.cell_w());
        CHECK(row_of(L, 0).marker_x == m.px(th.spacing.s3));
        CHECK(row_of(L, 0).name_x == row_of(L, 0).marker_x + 2 * m.cell_w() + m.px(th.spacing.s2));
    }
}

TEST_CASE("tree: a 1 px guide per nesting level, in the level's first cell") {
    const Theme th;
    const auto m = metrics(2);
    const auto L = layout_tree_view(sample(), {10, 0, 720, 20 * m.cell_h()}, th, m);
    CHECK(row_of(L, 0).guides.empty());
    const auto& g = row_of(L, 1).guides;
    REQUIRE(g.size() == 1);
    CHECK(g[0] == Rect{10 + m.cell_w(), row_of(L, 1).y, 2, L.row_h});
}

TEST_CASE("tree: active row is raised with accent bold marker and name") {
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_tree_view(sample(), {0, 0, 360, 20 * m.cell_h()}, th, m);
    const auto& r = row_of(L, 1);
    CHECK(r.background_color == Token::raised);
    CHECK(r.background == Rect{2 * m.cell_w(), r.y, 360 - 2 * m.cell_w(), L.row_h});
    CHECK(r.marker_color == Token::accent);
    CHECK(r.name_color == Token::accent);
    CHECK(r.bold);
    CHECK(row_of(L, 2).background.empty());
}

TEST_CASE("tree: the cursor row is line with everything in text, only when focused") {
    const Theme th;
    const auto m = metrics(1);
    auto t = sample();
    t.cursor = 4; // player.lua [+]
    auto L = layout_tree_view(t, {0, 0, 360, 20 * m.cell_h()}, th, m);
    const auto& r = row_of(L, 4);
    CHECK(r.background_color == Token::line);
    CHECK(r.name_color == Token::text);
    CHECK(r.dirty_color == Token::text);
    CHECK(r.meta_color == Token::text);

    // The cursor on the active row: line wins, the name stays bold.
    t.cursor = 1;
    L = layout_tree_view(t, {0, 0, 360, 20 * m.cell_h()}, th, m);
    CHECK(row_of(L, 1).background_color == Token::line);
    CHECK(row_of(L, 1).name_color == Token::text);
    CHECK(row_of(L, 1).bold);

    t.focused = false;
    L = layout_tree_view(t, {0, 0, 360, 20 * m.cell_h()}, th, m);
    CHECK(row_of(L, 1).background_color == Token::raised);
}

TEST_CASE("tree: meta is right-aligned small muted, [+] dirty in accent") {
    const Theme th;
    const auto m = metrics(1);
    const Rect area{0, 0, 360, 20 * m.cell_h()};
    const auto L = layout_tree_view(sample(), area, th, m);
    const int right = area.right() - m.px(th.spacing.s3);
    const auto& shaders = row_of(L, 6);
    CHECK(shaders.meta == "6");
    CHECK(shaders.meta_x + m.small.advance == right);
    const auto& player = row_of(L, 4);
    CHECK(player.dirty);
    CHECK(player.dirty_color == Token::accent);
    CHECK(player.dirty_x + 3 * m.small.advance == right);
}

TEST_CASE("tree: long names end in an ellipsis and never reach the meta") {
    const Theme th;
    const auto m = metrics(1);
    TreeView t;
    t.items = {{"a_very_long_texture_name_for_the_ground_grid.png", 0, false, false, "14"}};
    const auto L = layout_tree_view(t, {0, 0, 200, 4 * m.cell_h()}, th, m);
    const auto& r = L.rows.at(0);
    CHECK(r.name.ends_with("…"));
    CHECK(r.name_x + codepoint_count(r.name) * m.cell_w() + m.px(th.spacing.s2) <= r.meta_x);
    CHECK(r.meta == "14");
}

TEST_CASE("tree keys: j/k skip hidden items and stop at the ends") {
    auto t = sample();
    t.cursor = 5;
    CHECK(tree_view_key(t, k(U'j')).handled);
    CHECK(t.cursor == 6);
    tree_view_key(t, k(U'j'));
    CHECK(t.cursor == 8); // grid.frag (7) is inside closed shaders/
    tree_view_key(t, k(key::up));
    CHECK(t.cursor == 6);
    tree_view_key(t, k(U'G'));
    CHECK(t.cursor == 10);
    tree_view_key(t, k(U'j'));
    CHECK(t.cursor == 10);
    tree_view_key(t, k(U'g'));
    tree_view_key(t, k(U'g'));
    CHECK(t.cursor == 0);
    tree_view_key(t, k(U'k'));
    CHECK(t.cursor == 0);
    CHECK_FALSE(tree_view_key(t, k(U'x')).handled);
}

TEST_CASE("tree keys: l opens then steps in, h closes then steps out") {
    auto t = sample();
    t.cursor = 6; // shaders/, closed
    tree_view_key(t, k(U'l'));
    CHECK(t.items[6].open);
    CHECK(t.cursor == 6);
    tree_view_key(t, k(U'l'));
    CHECK(t.cursor == 7);
    tree_view_key(t, k(U'h')); // on a file: to the parent
    CHECK(t.cursor == 6);
    tree_view_key(t, k(key::left));
    CHECK_FALSE(t.items[6].open);
    tree_view_key(t, k(U'h')); // top-level closed folder: stays
    CHECK(t.cursor == 6);
}

TEST_CASE("tree keys: <CR> toggles folders and activates items") {
    auto t = sample();
    t.cursor = 3;
    auto r = tree_view_key(t, k(key::enter));
    CHECK(r.handled);
    CHECK(r.activated == -1);
    CHECK_FALSE(t.items[3].open);
    t.cursor = 9;
    r = tree_view_key(t, k(key::enter));
    CHECK(r.activated == 9);
    CHECK(t.active == 9);
}

TEST_CASE("tree: closing a folder over the cursor moves the cursor to the folder") {
    auto t = sample();
    t.cursor = 5; // camera.lua in scripts/
    t.items[3].open = false;
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_tree_view(t, {0, 0, 360, 20 * m.cell_h()}, th, m);
    CHECK(row_of(L, 3).background_color == Token::line); // shown on the folder
    tree_view_key(t, k(U'j'));
    CHECK(t.cursor == 6); // moves on from the folder
}

TEST_CASE("tree: scrolls to keep the cursor scrolloff rows from the edges") {
    const Theme th; // scrolloff 4
    const auto m = metrics(1);
    TreeView t;
    for (int i = 0; i < 50; ++i) {
        t.items.push_back({"item" + std::to_string(i), 0});
    }
    t.focused = true;
    const Rect area{0, 0, 300, 10 * m.cell_h()};

    t.cursor = 5;
    auto L = layout_tree_view(t, area, th, m);
    CHECK(L.page_rows == 10);
    CHECK(L.scroll == 0);
    t.cursor = 6;
    L = layout_tree_view(t, area, th, m);
    CHECK(L.scroll == 1); // cursor row 6 sits 4 rows from the bottom
    CHECK(L.rows.front().item == 1);
    CHECK(L.rows.size() == 10);

    t.scroll = L.scroll;
    t.cursor = 3;
    L = layout_tree_view(t, area, th, m);
    CHECK(L.scroll == 0);

    t.cursor = 49;
    L = layout_tree_view(t, area, th, m);
    CHECK(L.scroll == 40); // the end: no blank rows below
    t.scroll = 1000;
    t.cursor = 0;
    L = layout_tree_view(t, area, th, m);
    CHECK(L.scroll == 0);
}

TEST_CASE("tree: draw emits fills before text, guides in line") {
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_tree_view(sample(), {0, 0, 360, 20 * m.cell_h()}, th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    draw_tree_view(c, L);
    bool small_meta = false, guide = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            small_meta = small_meta || (t->utf8 == "14" && t->role == FontRole::small);
        }
        if (const auto* f = std::get_if<FillCmd>(&cmd)) {
            guide = guide || (f->color == Token::line && f->rect.w == 1);
        }
    }
    CHECK(small_meta);
    CHECK(guide);
}

TEST_CASE("tree keys: - goes to the parent, za toggles, zM/zR collapse/expand all") {
    auto t = sample();
    tree_view_key(t, k(U'-'));
    CHECK(t.cursor == 3); // camera.lua -> scripts/
    tree_view_key(t, k(U'-'));
    CHECK(t.cursor == 3); // top level: stays
    t.cursor = 5;
    tree_view_key(t, k(U'z'));
    CHECK(t.pending_z);
    tree_view_key(t, k(U'a')); // on a file: its folder closes
    CHECK_FALSE(t.items[3].open);
    CHECK(t.cursor == 3);
    tree_view_key(t, k(U'z'));
    tree_view_key(t, k(U'a'));
    CHECK(t.items[3].open);
    tree_view_key(t, k(U'z'));
    const auto r = tree_view_key(t, k(U'R'));
    CHECK(r.expanded_all);
    CHECK(t.items[6].open);
    CHECK(t.items[8].open);
    t.cursor = 4;
    tree_view_key(t, k(U'z'));
    tree_view_key(t, k(U'M'));
    for (const auto& i : t.items) {
        CHECK_FALSE(i.open);
    }
    CHECK(t.cursor == 3);
}

TEST_CASE("tree keys: / searches as you type, n/N jump and reveal, <Esc> goes back") {
    auto t = sample();
    t.cursor = 0;
    tree_view_key(t, k(U'/'));
    CHECK(t.searching);
    tree_view_key(t, k(U'G')); // ignores case: grid.frag, inside closed shaders/
    CHECK(t.cursor == 7);
    CHECK(t.items[6].open);
    tree_view_key(t, k(key::escape));
    CHECK_FALSE(t.searching);
    CHECK(t.cursor == 0);

    tree_view_key(t, k(U'/'));
    for (char32_t c : std::u32string(U".lua")) {
        tree_view_key(t, k(c));
    }
    CHECK(t.cursor == 4); // player.lua
    tree_view_key(t, k(key::enter));
    CHECK_FALSE(t.searching);
    tree_view_key(t, k(U'n'));
    CHECK(t.cursor == 5);
    tree_view_key(t, k(U'n'));
    CHECK(t.cursor == 10); // project.lua
    tree_view_key(t, k(U'n'));
    CHECK(t.cursor == 4); // wraps
    tree_view_key(t, k(U'N'));
    CHECK(t.cursor == 10);

    tree_view_key(t, k(U'/'));
    for (char32_t c : std::u32string(U"zzz")) {
        tree_view_key(t, k(c));
    }
    CHECK(tree_view_key(t, k(key::enter)).not_found);
}
