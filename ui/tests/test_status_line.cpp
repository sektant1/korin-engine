#include "korin/ui/status_line.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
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
    CHECK(status_line_height(th, metrics(1)) == 1 + 4 + 21);
    CHECK(status_line_height(th, metrics(2)) == 2 + 8 + 42);
    CHECK(metrics(1).small.px_size == 14);
}

TEST_CASE("mode cell is bold, 9 characters wide plus s5 padding and a 1 px rule") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{0, 500, 1440 * s, status_line_height(th, m)};
        const auto L = layout_status_line(sample(), area, th, m);
        const auto& mode = L.cells.at(0);
        CHECK(mode.rect.w == 2 * 14 * s + 9 * m.small.advance + 1 * s);
        REQUIRE(mode.texts.size() == 1);
        CHECK(mode.texts[0].text == "NORMAL");
        CHECK(mode.texts[0].bold);
        CHECK(mode.texts[0].color == Token::muted);
        CHECK(mode.texts[0].x == 14 * s);
        // The width never depends on the mode name (no layout shift).
        auto ins = sample();
        ins.mode = Mode::insert;
        const auto Li = layout_status_line(ins, area, th, m);
        CHECK(Li.cells[0].rect == mode.rect);
        CHECK(Li.cells[0].texts[0].color == Token::accent);
    }
}

TEST_CASE("cells tile the width; rules are 1 px between cells, none after the last") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{0, 0, 1440 * s, status_line_height(th, m)};
        const auto L = layout_status_line(sample(), area, th, m);
        REQUIRE(L.cells.size() == 6);
        CHECK(L.rules.size() == 5);
        CHECK(L.top_border == Rect{0, 0, area.w, s});
        int x = 0;
        for (const auto& c : L.cells) {
            CHECK(c.rect.x == x);
            CHECK(c.rect.y == s);
            CHECK(c.rect.bottom() == area.bottom());
            x = c.rect.right();
        }
        CHECK(x == area.right());
        for (std::size_t i = 0; i < L.rules.size(); ++i) {
            CHECK(L.rules[i].w == s);
            CHECK(L.rules[i].right() == L.cells[i].rect.right());
            CHECK(L.rules[i].h == area.h - s);
        }
        CHECK(L.text_y == s + 2 * s);
        CHECK(L.text_h == m.small.line_h);
    }
}

TEST_CASE("name is text, [+] is accent, fields are muted") {
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_status_line(sample(), {0, 0, 1440, 26}, th, m);
    const auto& name = L.cells[1];
    REQUIRE(name.texts.size() == 2);
    CHECK(name.texts[0].text == "scripts/player.lua");
    CHECK(name.texts[0].color == Token::text);
    CHECK(name.texts[1].text == "[+]");
    CHECK(name.texts[1].color == Token::accent);
    CHECK(name.texts[1].x == name.texts[0].x + 19 * m.small.advance);
    for (std::size_t i = 2; i < L.cells.size(); ++i) {
        CHECK(L.cells[i].texts[0].color == Token::muted);
    }
    CHECK(L.cells.back().texts[0].text == "16.6 ms");
}

TEST_CASE("every color pair used passes WCAG AA on chrome") {
    const Theme th;
    for (Token fg : {Token::muted, Token::text, Token::accent, Token::link}) {
        CAPTURE(token_name(fg));
        CHECK_FALSE(is_forbidden_pair(fg, Token::chrome));
        CHECK(contrast_ratio(th[fg], th[Token::chrome]) >= 4.5);
    }
}

TEST_CASE("narrow widths drop fields from the right and shorten the name") {
    const Theme th;
    const auto m = metrics(1);
    const int adv = m.small.advance;
    // room for mode + name cell with ~10 chars + "lua" only
    const int w = (2 * 14 + 9 * adv + 1) + (2 * 14 + 10 * adv + 1) + (2 * 14 + 3 * adv);
    const auto L = layout_status_line(sample(), {0, 0, w, 26}, th, m);
    REQUIRE(L.cells.size() == 3);
    CHECK(L.cells[2].texts[0].text == "lua");
    const auto& name = L.cells[1].texts;
    REQUIRE(name.size() == 2);
    CHECK(codepoint_count(name[0].text) == 10 - 4); // leaves room for " [+]"
    CHECK(name[0].text.ends_with("…"));
    CHECK(name[1].text == "[+]");
    CHECK(L.cells.back().rect.right() == w);
}

TEST_CASE("drawing emits only theme tokens, chrome first") {
    const Theme th;
    const auto m = metrics(2);
    DrawList dl;
    Canvas c(th, m, dl);
    const Rect area{0, 100, 2000, status_line_height(th, m)};
    draw_status_line(c, layout_status_line(sample(), area, th, m));
    REQUIRE(!dl.cmds.empty());
    const auto& first = std::get<FillCmd>(dl.cmds.front());
    CHECK(first.rect == area);
    CHECK(first.color == Token::chrome);
    int texts = 0;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            ++texts;
            CHECK(t->role == FontRole::small);
        }
    }
    CHECK(texts == 7); // mode, name, [+], 4 fields
}
