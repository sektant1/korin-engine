#include "korin/ui/key_help.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

KeyHelp sample(int n) {
    KeyHelp h;
    h.open = true;
    for (int i = 0; i < n; ++i) {
        h.entries.push_back({"n", "<leader>" + std::to_string(i), "action"});
    }
    return h;
}

std::string rowText(const KeyHelpLayout::Row& r) {
    std::string s;
    for (const auto& run : r.runs) {
        s += run.text + "|";
    }
    return s;
}
} // namespace

TEST_CASE("key help: lists every mode's mappings plus extras, sorted by mode then keys") {
    CommandRegistry reg;
    ModalInput input(reg);
    input.map(Mode::Normal, "<C-h>", [](int) { return CommandResult{}; }, "focus window");
    input.map(Mode::Insert, "jk", "<Esc>");
    input.map(Mode::Normal, "<C-w>s", [](int) { return CommandResult{}; });
    const auto e = keyHelpEntries(input, modalInputBuiltinKeys());
    REQUIRE(e.size() == 3 + modalInputBuiltinKeys().size());
    // Normal first, then Insert, then Command.
    int last = 0;
    for (const auto& x : e) {
        const int r = x.mode == "n" ? 0 : x.mode == "i" ? 1 : 2;
        CHECK(r >= last);
        last = r;
    }
    auto find = [&](const std::string& mode, const std::string& keys) {
        for (const auto& x : e) {
            if (x.mode == mode && x.keys == keys) {
                return x.desc;
            }
        }
        return std::string("<missing>");
    };
    CHECK(find("n", "<C-h>") == "focus window");
    CHECK(find("i", "jk") == "<Esc>");                // no desc: the right-hand side
    CHECK(find("n", "<C-w>s") == "<function>");       // no desc, a callback
    CHECK(find("n", ":") == "open the command line"); // built-in
}

TEST_CASE("key help: a centered chrome box with a bar title and the mapping count") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect screen{0, 0, 1280 * s, 800 * s};
        const auto l = layoutKeyHelp(sample(5), screen, th, m);
        CHECK(l.box.x * 2 + l.box.w == screen.w - (screen.w - l.box.w) % 2);
        CHECK(l.titleBar.h == m.cellH());
        CHECK(l.titleBar.x == l.box.x + s); // inside the 1 px border
        REQUIRE(l.title.size() == 2);
        CHECK(l.title[0].text == "keymaps");
        CHECK(l.title[1].text == "5 mappings · q close");
        CHECK(l.rows.size() == 5);
        CHECK(l.pageRows == 5);
        CHECK(rowText(l.rows[0]) == "n|<leader>0|action|");
        CHECK(l.rows[0].runs[0].color == Token::Muted);
        CHECK(l.rows[0].runs[1].color == Token::Text);
        for (const auto& r : l.rows) {
            CHECK(r.y >= l.titleBar.bottom());
            CHECK(r.y + l.textH <= l.box.bottom());
            for (const auto& run : r.runs) {
                CHECK(run.x + codepointCount(run.text) * m.cellW() <= l.box.right());
            }
        }
    }
}

TEST_CASE("key help: long lists fit the screen and scroll, clamped") {
    const Theme th;
    const auto m = metrics(1);
    const Rect screen{0, 0, 800, 20 * m.cellH()};
    auto h = sample(100);
    auto l = layoutKeyHelp(h, screen, th, m);
    CHECK(l.box.bottom() <= screen.bottom());
    CHECK(l.pageRows < 100);
    CHECK(static_cast<int>(l.rows.size()) == l.pageRows);
    CHECK(keyHelpKey(h, {U'j'}, l));
    CHECK(h.scroll == 1);
    keyHelpKey(h, {U'G'}, l);
    CHECK(h.scroll == 100 - l.pageRows);
    l = layoutKeyHelp(h, screen, th, m);
    CHECK(rowText(l.rows.back()) == "n|<leader>99|action|");
    keyHelpKey(h, {U'g'}, l);
    keyHelpKey(h, {U'g'}, l);
    CHECK(h.scroll == 0);
    keyHelpKey(h, {U'k'}, l);
    CHECK(h.scroll == 0);
}

TEST_CASE("key help: modal while open, q or Esc close it, closed takes nothing") {
    const Theme th;
    const auto m = metrics(1);
    auto h = sample(3);
    auto l = layoutKeyHelp(h, {0, 0, 800, 600}, th, m);
    CHECK(keyHelpKey(h, {U'x'}, l)); // swallowed
    CHECK(h.open);
    CHECK(keyHelpKey(h, {key::kEscape}, l));
    CHECK_FALSE(h.open);
    CHECK_FALSE(keyHelpKey(h, {U'j'}, l));
    h.open = true;
    keyHelpKey(h, {U'q'}, l);
    CHECK_FALSE(h.open);
}

TEST_CASE("key help: draw fills chrome, the bar title, then a 1 px line border") {
    const Theme th;
    const auto m = metrics(1);
    const auto l = layoutKeyHelp(sample(2), {0, 0, 800, 600}, th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    drawKeyHelp(c, l);
    REQUIRE(dl.cmds.size() >= 3);
    const auto* bg = std::get_if<FillCmd>(&dl.cmds[0]);
    REQUIRE(bg);
    CHECK(bg->color == Token::Chrome);
    CHECK(bg->rect == l.box);
    const auto* bar = std::get_if<FillCmd>(&dl.cmds[1]);
    REQUIRE(bar);
    CHECK(bar->color == Token::Bar);
    bool titleSmall = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            titleSmall = titleSmall || (t->utf8 == "keymaps" && t->role == FontRole::Small && t->bold);
        }
    }
    CHECK(titleSmall);
}
