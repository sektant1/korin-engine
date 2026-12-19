#include "korin/ui/key_notation.h"
#include "korin/ui/which_key.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

KeyAction act(std::string desc) {
    KeyAction a;
    a.fn = [](int) { return CommandResult{}; };
    a.desc = std::move(desc);
    return a;
}

Keymap sampleMap() {
    Keymap k;
    k.set(parseKeys(" b"), act("build the game"));
    k.set(parseKeys(" B"), act("clean build"));
    k.set(parseKeys(" e"), act("toggle explorer"));
    k.set(parseKeys(" ws"), act("split"));
    k.set(parseKeys(" wv"), act("vsplit"));
    k.set(parseKeys(" x"), act("")); // callback, no desc: hidden
    k.set(parseKeys("gg"), act("top"));
    return k;
}

WhichKey openSample(int n) {
    WhichKey wk;
    wk.open = true;
    wk.title = "explorer";
    wk.prefix = parseKeys(" ");
    wk.prefixText = "Space";
    for (int i = 0; i < n; ++i) {
        wk.items.push_back({std::string(1, char('a' + i % 26)), "item", false});
    }
    return wk;
}
} // namespace

TEST_CASE("which key: lists the next keys after a prefix, groups with +") {
    const auto items = whichKeyItems(sampleMap(), parseKeys(" "));
    REQUIRE(items.size() == 4);
    CHECK(items[0].key == "b");
    CHECK(items[0].label == "build the game");
    CHECK(items[1].key == "B");
    CHECK(items[2].key == "e");
    CHECK(items[3].key == "w");
    CHECK(items[3].group);
    CHECK(items[3].label == "+2 keys");

    WhichKeyGroups groups;
    groups[parseKeys(" w")] = "windows";
    CHECK(whichKeyItems(sampleMap(), parseKeys(" "), groups)[3].label == "+windows");

    const auto w = whichKeyItems(sampleMap(), parseKeys(" w"));
    REQUIRE(w.size() == 2);
    CHECK(w[0].label == "split");
    CHECK_FALSE(w[0].group);
}

TEST_CASE("which key: closed lays out nothing") {
    const auto l = layoutWhichKey(WhichKey{}, {0, 0, 800, 600}, {0, 0, 800, 600}, Theme{}, metrics(1));
    CHECK(l.box.empty());
}

TEST_CASE("which key: bottom right inside the panel, keys right-aligned in 6 cells") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect screen{0, 0, 1280 * s, 800 * s};
        const Rect panel{100 * s, 50 * s, 900 * s, 600 * s};
        auto wk = openSample(4);
        wk.items[1].key = "<C-w>";
        wk.items[2].group = true;
        const auto l = layoutWhichKey(wk, panel, screen, th, m);
        CHECK(l.box.right() == panel.right() - m.px(th.spacing.s3));
        CHECK(l.box.bottom() == panel.bottom() - m.px(th.spacing.s3));
        CHECK(l.box.w >= kWhichKeyMinCols * m.cellW());
        REQUIRE(l.cells.size() == 4);
        const int adv = m.cellW();
        // Every key ends at the same x: the right edge of the 6-cell key column.
        const int keyEnd = l.cells[0].key.x + adv;
        CHECK(l.cells[1].key.x + 5 * adv == keyEnd);
        CHECK(l.cells[0].key.color == Token::Accent);
        CHECK(l.cells[0].label.color == Token::Text);
        CHECK(l.cells[2].label.color == Token::Link);
        CHECK(l.cells[0].label.x == keyEnd + m.px(th.spacing.s2));
        REQUIRE(l.title.size() == 2);
        CHECK(l.title[0].bold);
        CHECK(l.title[1].text == "Space");
        CHECK(l.title[1].color == Token::Muted);
    }
}

TEST_CASE("which key: many keys fill columns, the box stays on screen") {
    const Theme th;
    const auto m = metrics(1);
    const Rect screen{0, 0, 1280, 800};
    const auto l = layoutWhichKey(openSample(24), screen, screen, th, m);
    REQUIRE(l.cells.size() == 24);
    CHECK(l.box.w <= kWhichKeyMaxCols * m.cellW() + 2 * m.px(th.spacing.s3) + 2);
    CHECK(l.cells[1].key.x == l.cells[0].key.x); // down first
    CHECK(l.cells[23].key.x > l.cells[0].key.x); // then the next column
    CHECK(l.box.x >= 0);
    CHECK(l.box.y >= 0);

    Rect tiny{0, 0, 400, 200};
    const auto t = layoutWhichKey(openSample(24), tiny, tiny, th, m);
    CHECK(t.box.bottom() <= tiny.bottom());
    CHECK(t.box.right() <= tiny.right());
}

TEST_CASE("which key: draws a chrome box with a line border") {
    const Theme th;
    const auto m = metrics(1);
    DrawList dl;
    Canvas c(th, m, dl);
    const Rect screen{0, 0, 800, 600};
    const auto l = layoutWhichKey(openSample(3), screen, screen, th, m);
    drawWhichKey(c, l);
    REQUIRE_FALSE(dl.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&dl.cmds[0]);
    REQUIRE(bg);
    CHECK(bg->color == Token::Chrome);
    CHECK(bg->rect == l.box);
    int accentTexts = 0;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            accentTexts += t->color == Token::Accent;
        }
    }
    CHECK(accentTexts == 3);
}
