#include "korin/ui/status_line.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

StatusLine sample() {
    StatusLine s;
    s.name = "scripts/player.lua";
    s.dirty = true;
    s.fields = {"lua", "6:5", "54%", "16.6 ms"};
    return s;
}
} // namespace

TEST_CASE("height: 1 px border + 2 px padding twice + a 14 px x 1.5 line box") {
    const Theme th;
    CHECK(statusLineHeight(th, metrics(1)) == 1 + 4 + 21);
    CHECK(statusLineHeight(th, metrics(2)) == 2 + 8 + 42);
    CHECK(metrics(1).small.pxSize == 14);
}

TEST_CASE("mode cell is bold, 9 characters wide plus s5 padding and a 1 px rule") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{0, 500, 1440 * s, statusLineHeight(th, m)};
        const auto l = layoutStatusLine(sample(), area, th, m);
        const auto& mode = l.cells.at(0);
        CHECK(mode.rect.w == 2 * 14 * s + 9 * m.small.advance + 1 * s);
        REQUIRE(mode.texts.size() == 1);
        CHECK(mode.texts[0].text == "NORMAL");
        CHECK(mode.texts[0].bold);
        CHECK(mode.texts[0].color == Token::Muted);
        CHECK(mode.texts[0].x == 14 * s);
        // The width never depends on the mode name (no layout shift).
        auto ins = sample();
        ins.mode = Mode::Insert;
        const auto li = layoutStatusLine(ins, area, th, m);
        CHECK(li.cells[0].rect == mode.rect);
        CHECK(li.cells[0].texts[0].color == Token::Accent);
    }
}

TEST_CASE("cells tile the width; rules are 1 px between cells, none after the last") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{0, 0, 1440 * s, statusLineHeight(th, m)};
        const auto l = layoutStatusLine(sample(), area, th, m);
        REQUIRE(l.cells.size() == 6);
        CHECK(l.rules.size() == 5);
        CHECK(l.topBorder == Rect{0, 0, area.w, s});
        int x = 0;
        for (const auto& c : l.cells) {
            CHECK(c.rect.x == x);
            CHECK(c.rect.y == s);
            CHECK(c.rect.bottom() == area.bottom());
            x = c.rect.right();
        }
        CHECK(x == area.right());
        for (std::size_t i = 0; i < l.rules.size(); ++i) {
            CHECK(l.rules[i].w == s);
            CHECK(l.rules[i].right() == l.cells[i].rect.right());
            CHECK(l.rules[i].h == area.h - s);
        }
        CHECK(l.textY == s + 2 * s);
        CHECK(l.textH == m.small.lineH);
    }
}

TEST_CASE("name is text, [+] is accent, fields are muted") {
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutStatusLine(sample(), {0, 0, 1440, 26}, th, m);
    const auto& name = l.cells[1];
    REQUIRE(name.texts.size() == 2);
    CHECK(name.texts[0].text == "scripts/player.lua");
    CHECK(name.texts[0].color == Token::Text);
    CHECK(name.texts[1].text == "[+]");
    CHECK(name.texts[1].color == Token::Accent);
    CHECK(name.texts[1].x == name.texts[0].x + 19 * m.small.advance);
    for (std::size_t i = 2; i < l.cells.size(); ++i) {
        CHECK(l.cells[i].texts[0].color == Token::Muted);
    }
    CHECK(l.cells.back().texts[0].text == "16.6 ms");
}

TEST_CASE("every color pair used passes WCAG AA on chrome") {
    const Theme th;
    for (Token fg : {Token::Muted, Token::Text, Token::Accent, Token::Link}) {
        CAPTURE(tokenName(fg));
        CHECK_FALSE(isForbiddenPair(fg, Token::Chrome));
        CHECK(contrastRatio(th[fg], th[Token::Chrome]) >= 4.5);
    }
}

TEST_CASE("narrow widths drop fields from the right and shorten the name") {
    const Theme th;
    const auto m = metrics(1);
    const int adv = m.small.advance;
    // room for mode + name cell with ~10 chars + "lua" only
    const int w = (2 * 14 + 9 * adv + 1) + (2 * 14 + 10 * adv + 1) + (2 * 14 + 3 * adv);
    const auto l = layoutStatusLine(sample(), {0, 0, w, 26}, th, m);
    REQUIRE(l.cells.size() == 3);
    CHECK(l.cells[2].texts[0].text == "lua");
    const auto& name = l.cells[1].texts;
    REQUIRE(name.size() == 2);
    CHECK(codepointCount(name[0].text) == 10 - 4); // leaves room for " [+]"
    CHECK(name[0].text.ends_with("…"));
    CHECK(name[1].text == "[+]");
    CHECK(l.cells.back().rect.right() == w);
}

TEST_CASE("drawing emits only theme tokens, chrome first") {
    const Theme th;
    const auto m = metrics(2);
    DrawList dl;
    Canvas c(th, m, dl);
    const Rect area{0, 100, 2000, statusLineHeight(th, m)};
    drawStatusLine(c, layoutStatusLine(sample(), area, th, m));
    REQUIRE(!dl.cmds.empty());
    const auto& first = std::get<FillCmd>(dl.cmds.front());
    CHECK(first.rect == area);
    CHECK(first.color == Token::Chrome);
    int texts = 0;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            ++texts;
            CHECK(t->role == FontRole::Small);
        }
    }
    CHECK(texts == 7); // mode, name, [+], 4 fields
}
