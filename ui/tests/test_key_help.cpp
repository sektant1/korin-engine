#include "korin/ui/key_help.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

KeyHelp sample(int n) {
    KeyHelp h;
    h.open = true;
    for (int i = 0; i < n; ++i) {
        h.entries.push_back({"n", "<leader>" + std::to_string(i), "action"});
    }
    return h;
}

std::string row_text(const KeyHelpLayout::Row& r) {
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
    input.map(Mode::normal, "<C-h>", [](int) { return CommandResult{}; }, "focus window");
    input.map(Mode::insert, "jk", "<Esc>");
    input.map(Mode::normal, "<C-w>s", [](int) { return CommandResult{}; });
    const auto e = key_help_entries(input, modal_input_builtin_keys());
    REQUIRE(e.size() == 3 + modal_input_builtin_keys().size());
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
        const auto L = layout_key_help(sample(5), screen, th, m);
        CHECK(L.box.x * 2 + L.box.w == screen.w - (screen.w - L.box.w) % 2);
        CHECK(L.title_bar.h == m.cell_h());
        CHECK(L.title_bar.x == L.box.x + s); // inside the 1 px border
        REQUIRE(L.title.size() == 2);
        CHECK(L.title[0].text == "keymaps");
        CHECK(L.title[1].text == "5 mappings · q close");
        CHECK(L.rows.size() == 5);
        CHECK(L.page_rows == 5);
        CHECK(row_text(L.rows[0]) == "n|<leader>0|action|");
        CHECK(L.rows[0].runs[0].color == Token::muted);
        CHECK(L.rows[0].runs[1].color == Token::text);
        for (const auto& r : L.rows) {
            CHECK(r.y >= L.title_bar.bottom());
            CHECK(r.y + L.text_h <= L.box.bottom());
            for (const auto& run : r.runs) {
                CHECK(run.x + codepoint_count(run.text) * m.cell_w() <= L.box.right());
            }
        }
    }
}

TEST_CASE("key help: long lists fit the screen and scroll, clamped") {
    const Theme th;
    const auto m = metrics(1);
    const Rect screen{0, 0, 800, 20 * m.cell_h()};
    auto h = sample(100);
    auto L = layout_key_help(h, screen, th, m);
    CHECK(L.box.bottom() <= screen.bottom());
    CHECK(L.page_rows < 100);
    CHECK(static_cast<int>(L.rows.size()) == L.page_rows);
    CHECK(key_help_key(h, {U'j'}, L));
    CHECK(h.scroll == 1);
    key_help_key(h, {U'G'}, L);
    CHECK(h.scroll == 100 - L.page_rows);
    L = layout_key_help(h, screen, th, m);
    CHECK(row_text(L.rows.back()) == "n|<leader>99|action|");
    key_help_key(h, {U'g'}, L);
    key_help_key(h, {U'g'}, L);
    CHECK(h.scroll == 0);
    key_help_key(h, {U'k'}, L);
    CHECK(h.scroll == 0);
}

TEST_CASE("key help: modal while open, q or Esc close it, closed takes nothing") {
    const Theme th;
    const auto m = metrics(1);
    auto h = sample(3);
    auto L = layout_key_help(h, {0, 0, 800, 600}, th, m);
    CHECK(key_help_key(h, {U'x'}, L)); // swallowed
    CHECK(h.open);
    CHECK(key_help_key(h, {key::escape}, L));
    CHECK_FALSE(h.open);
    CHECK_FALSE(key_help_key(h, {U'j'}, L));
    h.open = true;
    key_help_key(h, {U'q'}, L);
    CHECK_FALSE(h.open);
}

TEST_CASE("key help: draw fills chrome, the bar title, then a 1 px line border") {
    const Theme th;
    const auto m = metrics(1);
    const auto L = layout_key_help(sample(2), {0, 0, 800, 600}, th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    draw_key_help(c, L);
    REQUIRE(dl.cmds.size() >= 3);
    const auto* bg = std::get_if<FillCmd>(&dl.cmds[0]);
    REQUIRE(bg);
    CHECK(bg->color == Token::chrome);
    CHECK(bg->rect == L.box);
    const auto* bar = std::get_if<FillCmd>(&dl.cmds[1]);
    REQUIRE(bar);
    CHECK(bar->color == Token::bar);
    bool title_small = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            title_small = title_small || (t->utf8 == "keymaps" && t->role == FontRole::small && t->bold);
        }
    }
    CHECK(title_small);
}
