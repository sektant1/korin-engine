#include "korin/ui/tree_view.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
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

const TreeRow& rowOf(const TreeLayout& l, int item) {
    for (const auto& r : l.rows) {
        if (r.item == item) {
            return r;
        }
    }
    FAIL("no row for item " << item);
    return l.rows.front();
}

KeyEvent k(char32_t c, std::uint8_t mods = ModNone) {
    return {c, mods};
}
} // namespace

TEST_CASE("tree: children of closed folders are hidden") {
    const auto v = treeVisibleItems(sample());
    CHECK(v == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 8, 9, 10});
}

TEST_CASE("tree: one grid row per visible item, markers by state") {
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutTreeView(sample(), {0, 0, 360, 20 * m.cellH()}, th, m);
    REQUIRE(l.rows.size() == 10);
    CHECK(l.rowH == m.cellH());
    CHECK(l.rows[3].y == 3 * m.cellH());
    CHECK(rowOf(l, 0).marker == "▾");
    CHECK(rowOf(l, 6).marker == "▸");
    CHECK(rowOf(l, 1).marker == ">");
    CHECK(rowOf(l, 2).marker.empty());
    CHECK(rowOf(l, 0).nameColor == Token::Link); // folder
    CHECK(rowOf(l, 2).nameColor == Token::Text); // file
    CHECK(rowOf(l, 2).markerColor == Token::Muted);
}

TEST_CASE("tree: names line up whatever the marker, and indent 2 cells a level") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const auto l = layoutTreeView(sample(), {0, 0, 360 * s, 20 * m.cellH()}, th, m);
        CHECK(rowOf(l, 0).nameX == rowOf(l, 9).nameX); // ▾ folder vs plain file
        CHECK(rowOf(l, 1).nameX == rowOf(l, 2).nameX); // > active vs plain
        CHECK(rowOf(l, 1).nameX - rowOf(l, 0).nameX == 2 * m.cellW());
        CHECK(rowOf(l, 0).markerX == m.px(th.spacing.s3));
        CHECK(rowOf(l, 0).nameX == rowOf(l, 0).markerX + 2 * m.cellW() + m.px(th.spacing.s2));
    }
}

TEST_CASE("tree: a 1 px guide per nesting level, in the level's first cell") {
    const Theme th;
    const auto m = metrics(2);
    const auto l = layoutTreeView(sample(), {10, 0, 720, 20 * m.cellH()}, th, m);
    CHECK(rowOf(l, 0).guides.empty());
    const auto& g = rowOf(l, 1).guides;
    REQUIRE(g.size() == 1);
    CHECK(g[0] == Rect{10 + m.cellW(), rowOf(l, 1).y, 2, l.rowH});
}

TEST_CASE("tree: active row is raised with accent bold marker and name") {
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutTreeView(sample(), {0, 0, 360, 20 * m.cellH()}, th, m);
    const auto& r = rowOf(l, 1);
    CHECK(r.backgroundColor == Token::Raised);
    CHECK(r.background == Rect{2 * m.cellW(), r.y, 360 - 2 * m.cellW(), l.rowH});
    CHECK(r.markerColor == Token::Accent);
    CHECK(r.nameColor == Token::Accent);
    CHECK(r.bold);
    CHECK(rowOf(l, 2).background.empty());
}

TEST_CASE("tree: the cursor row is line with everything in text, only when focused") {
    const Theme th;
    const auto m = metrics(1);
    auto t = sample();
    t.cursor = 4; // player.lua [+]
    auto l = layoutTreeView(t, {0, 0, 360, 20 * m.cellH()}, th, m);
    const auto& r = rowOf(l, 4);
    CHECK(r.backgroundColor == Token::Line);
    CHECK(r.nameColor == Token::Text);
    CHECK(r.dirtyColor == Token::Text);
    CHECK(r.metaColor == Token::Text);

    // The cursor on the active row: line wins, the name stays bold.
    t.cursor = 1;
    l = layoutTreeView(t, {0, 0, 360, 20 * m.cellH()}, th, m);
    CHECK(rowOf(l, 1).backgroundColor == Token::Line);
    CHECK(rowOf(l, 1).nameColor == Token::Text);
    CHECK(rowOf(l, 1).bold);

    t.focused = false;
    l = layoutTreeView(t, {0, 0, 360, 20 * m.cellH()}, th, m);
    CHECK(rowOf(l, 1).backgroundColor == Token::Raised);
}

TEST_CASE("tree: meta is right-aligned small muted, [+] dirty in accent") {
    const Theme th;
    const auto m = metrics(1);
    const Rect area{0, 0, 360, 20 * m.cellH()};
    const auto l = layoutTreeView(sample(), area, th, m);
    const int right = area.right() - m.px(th.spacing.s3);
    const auto& shaders = rowOf(l, 6);
    CHECK(shaders.meta == "6");
    CHECK(shaders.metaX + m.small.advance == right);
    const auto& player = rowOf(l, 4);
    CHECK(player.dirty);
    CHECK(player.dirtyColor == Token::Accent);
    CHECK(player.dirtyX + 3 * m.small.advance == right);
}

TEST_CASE("tree: long names end in an ellipsis and never reach the meta") {
    const Theme th;
    const auto m = metrics(1);
    TreeView t;
    t.items = {{"a_very_long_texture_name_for_the_ground_grid.png", 0, false, false, "14"}};
    const auto l = layoutTreeView(t, {0, 0, 200, 4 * m.cellH()}, th, m);
    const auto& r = l.rows.at(0);
    CHECK(r.name.ends_with("…"));
    CHECK(r.nameX + codepointCount(r.name) * m.cellW() + m.px(th.spacing.s2) <= r.metaX);
    CHECK(r.meta == "14");
}

TEST_CASE("tree keys: j/k skip hidden items and stop at the ends") {
    auto t = sample();
    t.cursor = 5;
    CHECK(treeViewKey(t, k(U'j')).handled);
    CHECK(t.cursor == 6);
    treeViewKey(t, k(U'j'));
    CHECK(t.cursor == 8); // grid.frag (7) is inside closed shaders/
    treeViewKey(t, k(key::kUp));
    CHECK(t.cursor == 6);
    treeViewKey(t, k(U'G'));
    CHECK(t.cursor == 10);
    treeViewKey(t, k(U'j'));
    CHECK(t.cursor == 10);
    treeViewKey(t, k(U'g'));
    treeViewKey(t, k(U'g'));
    CHECK(t.cursor == 0);
    treeViewKey(t, k(U'k'));
    CHECK(t.cursor == 0);
    CHECK_FALSE(treeViewKey(t, k(U'x')).handled);
}

TEST_CASE("tree keys: l opens then steps in, h closes then steps out") {
    auto t = sample();
    t.cursor = 6; // shaders/, closed
    treeViewKey(t, k(U'l'));
    CHECK(t.items[6].open);
    CHECK(t.cursor == 6);
    treeViewKey(t, k(U'l'));
    CHECK(t.cursor == 7);
    treeViewKey(t, k(U'h')); // on a file: to the parent
    CHECK(t.cursor == 6);
    treeViewKey(t, k(key::kLeft));
    CHECK_FALSE(t.items[6].open);
    treeViewKey(t, k(U'h')); // top-level closed folder: stays
    CHECK(t.cursor == 6);
}

TEST_CASE("tree keys: <CR> toggles folders and activates items") {
    auto t = sample();
    t.cursor = 3;
    auto r = treeViewKey(t, k(key::kEnter));
    CHECK(r.handled);
    CHECK(r.activated == -1);
    CHECK_FALSE(t.items[3].open);
    t.cursor = 9;
    r = treeViewKey(t, k(key::kEnter));
    CHECK(r.activated == 9);
    CHECK(t.active == 9);
}

TEST_CASE("tree: closing a folder over the cursor moves the cursor to the folder") {
    auto t = sample();
    t.cursor = 5; // camera.lua in scripts/
    t.items[3].open = false;
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutTreeView(t, {0, 0, 360, 20 * m.cellH()}, th, m);
    CHECK(rowOf(l, 3).backgroundColor == Token::Line); // shown on the folder
    treeViewKey(t, k(U'j'));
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
    const Rect area{0, 0, 300, 10 * m.cellH()};

    t.cursor = 5;
    auto l = layoutTreeView(t, area, th, m);
    CHECK(l.pageRows == 10);
    CHECK(l.scroll == 0);
    t.cursor = 6;
    l = layoutTreeView(t, area, th, m);
    CHECK(l.scroll == 1); // cursor row 6 sits 4 rows from the bottom
    CHECK(l.rows.front().item == 1);
    CHECK(l.rows.size() == 10);

    t.scroll = l.scroll;
    t.cursor = 3;
    l = layoutTreeView(t, area, th, m);
    CHECK(l.scroll == 0);

    t.cursor = 49;
    l = layoutTreeView(t, area, th, m);
    CHECK(l.scroll == 40); // the end: no blank rows below
    t.scroll = 1000;
    t.cursor = 0;
    l = layoutTreeView(t, area, th, m);
    CHECK(l.scroll == 0);
}

TEST_CASE("tree: draw emits fills before text, guides in line") {
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutTreeView(sample(), {0, 0, 360, 20 * m.cellH()}, th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    drawTreeView(c, l);
    bool smallMeta = false, guide = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            smallMeta = smallMeta || (t->utf8 == "14" && t->role == FontRole::Small);
        }
        if (const auto* f = std::get_if<FillCmd>(&cmd)) {
            guide = guide || (f->color == Token::Line && f->rect.w == 1);
        }
    }
    CHECK(smallMeta);
    CHECK(guide);
}

TEST_CASE("tree keys: - goes to the parent, za toggles, zM/zR collapse/expand all") {
    auto t = sample();
    treeViewKey(t, k(U'-'));
    CHECK(t.cursor == 3); // camera.lua -> scripts/
    treeViewKey(t, k(U'-'));
    CHECK(t.cursor == 3); // top level: stays
    t.cursor = 5;
    treeViewKey(t, k(U'z'));
    CHECK(t.pendingZ);
    treeViewKey(t, k(U'a')); // on a file: its folder closes
    CHECK_FALSE(t.items[3].open);
    CHECK(t.cursor == 3);
    treeViewKey(t, k(U'z'));
    treeViewKey(t, k(U'a'));
    CHECK(t.items[3].open);
    treeViewKey(t, k(U'z'));
    const auto r = treeViewKey(t, k(U'R'));
    CHECK(r.expandedAll);
    CHECK(t.items[6].open);
    CHECK(t.items[8].open);
    t.cursor = 4;
    treeViewKey(t, k(U'z'));
    treeViewKey(t, k(U'M'));
    for (const auto& i : t.items) {
        CHECK_FALSE(i.open);
    }
    CHECK(t.cursor == 3);
}

TEST_CASE("tree keys: / searches as you type, n/N jump and reveal, <Esc> goes back") {
    auto t = sample();
    t.cursor = 0;
    treeViewKey(t, k(U'/'));
    CHECK(t.searching);
    treeViewKey(t, k(U'G')); // ignores case: grid.frag, inside closed shaders/
    CHECK(t.cursor == 7);
    CHECK(t.items[6].open);
    treeViewKey(t, k(key::kEscape));
    CHECK_FALSE(t.searching);
    CHECK(t.cursor == 0);

    treeViewKey(t, k(U'/'));
    for (char32_t c : std::u32string(U".lua")) {
        treeViewKey(t, k(c));
    }
    CHECK(t.cursor == 4); // player.lua
    treeViewKey(t, k(key::kEnter));
    CHECK_FALSE(t.searching);
    treeViewKey(t, k(U'n'));
    CHECK(t.cursor == 5);
    treeViewKey(t, k(U'n'));
    CHECK(t.cursor == 10); // project.lua
    treeViewKey(t, k(U'n'));
    CHECK(t.cursor == 4); // wraps
    treeViewKey(t, k(U'N'));
    CHECK(t.cursor == 10);

    treeViewKey(t, k(U'/'));
    for (char32_t c : std::u32string(U"zzz")) {
        treeViewKey(t, k(c));
    }
    CHECK(treeViewKey(t, k(key::kEnter)).notFound);
}
