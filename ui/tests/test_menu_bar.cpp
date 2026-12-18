#include "korin/ui/menu_bar.h"

#include <doctest/doctest.h>
#include <variant>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

bool grid_on = true;

MenuBar sample() {
    MenuBar b;
    b.name = "engine";
    b.tagline = "sandbox · vulkan · debug";
    for (const char* t : {"Scene", "Assets"}) {
        b.menu(t);
    }
    b.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
    b.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    b.add_separator("Build");
    b.add("Build", {.label = "Show grid", .command = "ToggleGrid", .checked = [] { return grid_on; }});
    b.add("Build", {.label = "Start debugger", .command = "DebugStart", .keys = "<F5>", .enabled = false});
    b.menu("Run");
    b.add("Help", {.label = "Keymaps", .command = "Keymaps"});
    b.current = 0;
    return b;
}

constexpr int kBuild = 2;

Rect screen(const CellMetrics& m) {
    return {0, 0, 1440 * m.scale, 900 * m.scale};
}

MenuBarLayout lay(const MenuBar& b, const MenuBarState& st, const CellMetrics& m) {
    const Theme th;
    return layout_menu_bar(b, st, {0, 0, screen(m).w, menu_bar_height(th, m)}, screen(m), th, m);
}

KeyEvent k(char32_t c, std::uint8_t mods = mod_none) {
    return {c, mods};
}

MouseEvent mouse(MouseEvent::Kind kind, int x, int y, MouseButton b = MouseButton::left) {
    MouseEvent e;
    e.kind = kind;
    e.x = x;
    e.y = y;
    e.button = b;
    return e;
}

int cx(Rect r) {
    return r.x + r.w / 2;
}

int cy(Rect r) {
    return r.y + r.h / 2;
}
} // namespace

// --- Bar layout --------------------------------------------------------------------------

TEST_CASE("menu bar height: one grid cell, 1 px row and bar padding twice, 1 px border") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        const auto m = metrics(s);
        CHECK(menu_bar_height(th, m) == m.cell_h() + 4 * s + s);
    }
}

TEST_CASE("menu bar: a popup row on its side, on whole physical pixels") {
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const int adv = m.grid.advance;
        const auto L = lay(sample(), {}, m);
        CHECK(L.bottom_border == Rect{0, L.area.h - s, L.area.w, s});
        CHECK(L.text_y == 2 * s);
        CHECK(L.text_h == m.cell_h());
        CHECK(L.name_x == (4 + 6) * s); // s2 bar padding + s3 name padding
        CHECK(L.mark_x == L.name_x + 6 * adv);
        REQUIRE(L.items.size() == 5);
        // s3 after the `_`, then s4, then titles padded s3 with no gaps.
        CHECK(L.items[0].rect.x == L.mark_x + adv + (6 + 8) * s);
        CHECK(L.items[0].text_x == L.items[0].rect.x + 6 * s);
        CHECK(L.items[0].rect.w == 12 * s + 5 * adv);
        CHECK(L.items[1].rect.x == L.items[0].rect.right());
        CHECK(L.items[0].rect == Rect{L.items[0].rect.x, s, L.items[0].rect.w, m.cell_h() + 2 * s});
        // Key letters: the first letter by default.
        CHECK(L.items[0].before.empty());
        CHECK(L.items[0].key == "S");
        CHECK(L.items[0].after == "cene");
        CHECK(L.items[0].key_x == L.items[0].text_x);
        CHECK(L.items[0].current);
        CHECK_FALSE(L.items[0].underline.empty());
        CHECK(L.items[0].underline.w == adv);
        CHECK(L.items[0].underline.h == s);
        CHECK(L.items[0].underline.bottom() <= L.items[0].rect.bottom());
        CHECK_FALSE(L.items[1].current);
        CHECK(L.items[1].underline.empty());
        // The context label in brackets, grid size, s2 + s3 from the right edge.
        CHECK(L.tagline == "[sandbox · vulkan · debug]");
        CHECK(L.tagline_x + codepoint_count(L.tagline) * adv == L.area.w - 10 * s);
        CHECK(L.popup_menu == -1);
        CHECK(L.rows.empty());
    }
}

TEST_CASE("menu bar: an explicit key letter splits the title and answers Alt+letter") {
    MenuBar bar = sample();
    bar.menus[1].key = U's'; // Assets: the first s
    const auto m = metrics(1);
    const auto L = lay(bar, {}, m);
    CHECK(L.items[1].before == "A");
    CHECK(L.items[1].key == "s");
    CHECK(L.items[1].after == "sets");
    CHECK(L.items[1].key_x == L.items[1].text_x + m.grid.advance);
    CHECK(menu_bar_find_key(bar, U'S') == 0); // Scene keeps its S
    bar.menus[0].key = U'c';
    CHECK(menu_bar_find_key(bar, U'S') == 1);
    MenuBarState st;
    CHECK(menu_bar_key(bar, st, k(U'c', mod_alt)).consumed);
    CHECK(st.open == 0);
}

TEST_CASE("menu bar narrow: the context label goes first, then titles from the right") {
    const Theme th;
    const auto m = metrics(1);
    const int h = menu_bar_height(th, m);
    const auto wide = lay(sample(), {}, m);
    const int end = wide.items.back().rect.right();
    auto at = [&](int w) { return layout_menu_bar(sample(), {}, {0, 0, w, h}, {0, 0, w, 900}, th, m); };
    CHECK(at(end + 4 + 10).tagline.empty());
    CHECK(at(end + 4).items.size() == 5);
    CHECK(at(end + 4 - 1).items.size() == 4);
}

TEST_CASE("menu bar draw: current on line with an underlined key, key letters in accent") {
    const Theme th;
    const auto m = metrics(1);
    DrawList out;
    Canvas c(th, m, out);
    MenuBarState st;
    st.hover = 3;
    const auto L = lay(sample(), st, m);
    draw_menu_bar(c, L);
    int raised = 0, line = 0, accent_fills = 0, underline = 0;
    std::vector<std::string> accent_text;
    for (const auto& cmd : out.cmds) {
        if (const auto* r = std::get_if<FillCmd>(&cmd)) {
            raised += r->color == Token::raised;
            line += r->color == Token::line && r->rect == L.items[0].rect;
            accent_fills += r->color == Token::accent;
            underline += r->color == Token::text && r->rect == L.items[0].underline;
        } else if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            if (t->color == Token::accent) {
                accent_text.push_back(t->utf8);
            }
            if (t->utf8 == "S") {
                CHECK(t->color == Token::text); // the current key letter
            }
            if (t->utf8 == L.tagline) {
                CHECK(t->color == Token::muted);
                CHECK(t->role == FontRole::grid);
            }
        }
    }
    CHECK(raised == 1); // hover only; the current item is on line
    CHECK(line == 1);
    CHECK(underline == 1);
    CHECK(accent_fills == 0); // no accent underlines any more
    CHECK(accent_text == std::vector<std::string>{"_", "A", "B", "R", "H"});
}

// --- Dropdown layout ---------------------------------------------------------------------

TEST_CASE("dropdown: under its title, sharing the bar border, whole rows, marker and keys") {
    for (int s : {1, 2}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const auto bar = sample();
        MenuBarState st;
        menu_bar_open(bar, st, kBuild);
        CHECK(st.selected == 0);
        const auto L = lay(bar, st, m);
        CHECK(L.items[kBuild].current);  // the open title looks current
        CHECK_FALSE(L.items[0].current); // one accent underline at a time
        CHECK(L.popup_menu == kBuild);
        CHECK(L.popup.x == L.items[kBuild].rect.x);
        CHECK(L.popup.y == L.bottom_border.y);
        REQUIRE(L.rows.size() == 5);
        CHECK(L.rows[0].rect.h == m.cell_h());
        CHECK(L.rows[2].separator);
        CHECK(L.rows[2].rect.h == (4 + 1 + 4) * s);
        CHECK(L.rows[0].selected);
        CHECK(L.rows[0].text == "> "
                                "    "
                                "Build game"); // toggle column for every row
        CHECK(L.rows[1].text == "  "
                                "    "
                                "Clean build");
        CHECK(L.rows[3].text == "  [x] Show grid");
        CHECK(L.rows[0].keys == "<leader>b");
        CHECK_FALSE(L.rows[4].enabled);
        // The content is wider than the 24-cell minimum; keys right-aligned at s3 padding.
        const int cols = (L.popup.w - 2 * 6 * s - 2 * s) / m.grid.advance;
        CHECK(cols == 31);
        CHECK(L.rows[0].keys_x + 9 * m.grid.advance == L.rows[0].rect.right() - 6 * s);
        CHECK(L.popup.bottom() == L.rows.back().rect.bottom() + s);
    }
}

TEST_CASE("dropdown stays inside the screen") {
    const Theme th;
    const auto m = metrics(1);
    auto bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild);
    const int title_x = lay(bar, st, m).items[kBuild].rect.x;
    const Rect narrow{0, 0, title_x + 100, 900};
    const auto L = layout_menu_bar(bar, st, {0, 0, narrow.w, menu_bar_height(th, m)}, narrow, th, m);
    CHECK(L.popup.right() == narrow.right());
}

TEST_CASE("dropdown draw: chrome box with a line border, selected row on line, dashed rule") {
    const Theme th;
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild);
    const auto L = lay(bar, st, m);
    DrawList out;
    Canvas c(th, m, out);
    draw_menu_popup(c, L);
    REQUIRE(!out.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&out.cmds.front());
    REQUIRE(bg);
    CHECK(bg->rect == L.popup);
    CHECK(bg->color == Token::chrome);
    bool selected_bg = false, muted_disabled = false, selected_keys_text = false;
    for (const auto& cmd : out.cmds) {
        if (const auto* r = std::get_if<FillCmd>(&cmd)) {
            selected_bg = selected_bg || (r->color == Token::line && r->rect == L.rows[0].rect);
            CHECK(r->color != Token::accent);
        } else if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            if (t->utf8.ends_with("Start debugger")) {
                muted_disabled = t->color == Token::muted;
            }
            if (t->utf8 == L.rows[0].keys) {
                selected_keys_text = t->color == Token::text;
            }
        }
    }
    CHECK(selected_bg);
    CHECK(muted_disabled);
    CHECK(selected_keys_text); // muted doesn't read on line
    // Nothing is drawn while closed.
    DrawList none;
    Canvas c2(th, m, none);
    draw_menu_popup(c2, lay(bar, {}, m));
    CHECK(none.cmds.empty());
}

// --- Model -------------------------------------------------------------------------------

TEST_CASE("model: add makes menus, remove_owned_by drops a script's entries and its empty menus") {
    MenuBar b = sample();
    int owner = 0;
    b.add("Build", {.label = "Mine", .command = "Mine", .owner = &owner});
    b.add("Tools", {.label = "Tool", .command = "Tool", .owner = &owner});
    b.add_separator("Tools", &owner);
    CHECK(b.menus.size() == 6);
    CHECK(b.remove_owned_by(&owner) == 3);
    CHECK(b.menus.size() == 5); // Tools went away; Build and the empty Run stay
    CHECK(b.menu("Build").entries.size() == 5);
    CHECK(b.remove("Help", "Keymaps"));
    CHECK_FALSE(b.remove("Help", "Keymaps"));
    CHECK(menu_bar_find(b, "as") == 1);
    CHECK(menu_bar_find(b, "x") == -1);
}

TEST_CASE("sync_menu_bar enables entries whose command is registered") {
    MenuBar b = sample();
    CommandRegistry reg;
    reg.add("BuildGame", [](const CommandArgs&) { return CommandResult{}; });
    sync_menu_bar(b, reg);
    const auto& e = b.menu("Build").entries;
    CHECK(e[0].enabled);
    CHECK(e[1].enabled); // "BuildGame!" is BuildGame with a bang
    CHECK_FALSE(e[3].enabled);
    CHECK_FALSE(b.menu("Help").entries[0].enabled);
}

// --- Keys --------------------------------------------------------------------------------

TEST_CASE("keys: F10 and Alt+letter open, nothing else is taken while closed") {
    const auto bar = sample();
    MenuBarState st;
    CHECK_FALSE(menu_bar_key(bar, st, k(U'j')).consumed);
    CHECK_FALSE(menu_bar_key(bar, st, k(U'z', mod_alt)).consumed);
    CHECK(menu_bar_key(bar, st, k(key::f(10))).consumed);
    CHECK(st.open == 0);
    menu_bar_close(st);
    CHECK(menu_bar_key(bar, st, k(U'b', mod_alt)).consumed);
    CHECK(st.open == kBuild);
    CHECK(st.selected == 0);
}

TEST_CASE("menu keys: F10 and F10 close; Alt+letter is a menu mnemonic") {
    const auto bar = sample();
    MenuBarState st;
    CHECK(menu_bar_key(bar, st, k(key::f(10))).consumed);
    CHECK(st.open == 0);
    CHECK(menu_bar_key(bar, st, k(key::f(10))).consumed);
    CHECK_FALSE(st.is_open());
}

TEST_CASE("keys: j/k skip separators and disabled entries and wrap; h/l switch menus") {
    const auto bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild);
    menu_bar_key(bar, st, k(U'j'));
    CHECK(st.selected == 1);
    menu_bar_key(bar, st, k(U'j'));
    CHECK(st.selected == 3); // past the rule
    menu_bar_key(bar, st, k(key::down));
    CHECK(st.selected == 0); // past the disabled entry, wrapped
    menu_bar_key(bar, st, k(U'k'));
    CHECK(st.selected == 3);
    menu_bar_key(bar, st, k(key::tab, mod_shift));
    CHECK(st.selected == 1);
    menu_bar_key(bar, st, k(U'l'));
    CHECK(st.open == 3); // Run: no entries
    CHECK(st.selected == -1);
    menu_bar_key(bar, st, k(key::right));
    CHECK(st.open == 4);
    menu_bar_key(bar, st, k(U'l'));
    CHECK(st.open == 0); // wraps
    menu_bar_key(bar, st, k(U'h'));
    CHECK(st.open == 4);
    CHECK(menu_bar_key(bar, st, k(U'x')).consumed); // modal: every key is the menu's
    CHECK(menu_bar_key(bar, st, k(key::escape)).consumed);
    CHECK_FALSE(st.is_open());
}

TEST_CASE("keys: Enter runs the selected entry and closes; a unique letter runs at once") {
    const auto bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild);
    menu_bar_key(bar, st, k(U'j'));
    auto a = menu_bar_key(bar, st, k(key::enter));
    CHECK(a.consumed);
    CHECK(a.command == "BuildGame!");
    CHECK_FALSE(st.is_open());

    menu_bar_open(bar, st, kBuild);
    a = menu_bar_key(bar, st, k(U's')); // Show grid; Start debugger is disabled
    CHECK(a.command == "ToggleGrid");
    CHECK_FALSE(st.is_open());

    menu_bar_open(bar, st, kBuild);
    a = menu_bar_key(bar, st, k(U'b')); // only "Build game" starts with b
    CHECK(a.command == "BuildGame");

    menu_bar_open(bar, st, 3); // empty menu: Enter just stays
    a = menu_bar_key(bar, st, k(key::enter));
    CHECK(a.command.empty());
}

TEST_CASE("keys: a letter shared by several entries cycles through them") {
    MenuBar bar;
    bar.add("File", {.label = "Save", .command = "w"});
    bar.add("File", {.label = "Open", .command = "e"});
    bar.add("File", {.label = "Save all", .command = "wa"});
    MenuBarState st;
    menu_bar_open(bar, st, 0);
    CHECK(st.selected == 0);
    CHECK(menu_bar_key(bar, st, k(U's')).command.empty());
    CHECK(st.selected == 2);
    menu_bar_key(bar, st, k(U'S'));
    CHECK(st.selected == 0);
}

// --- Mouse -------------------------------------------------------------------------------

TEST_CASE("mouse: hover, click a title to open and again to close") {
    const auto m = metrics(2);
    const auto bar = sample();
    MenuBarState st;
    auto L = lay(bar, st, m);
    const Rect build = L.items[kBuild].rect;
    auto a = menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, cx(build), cy(build)));
    CHECK(a.consumed);
    CHECK(st.hover == kBuild);
    CHECK_FALSE(st.is_open());
    CHECK(menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::down, cx(build), cy(build))).consumed);
    CHECK(st.open == kBuild);
    CHECK(st.selected == -1); // the pointer selects, not the open
    L = lay(bar, st, m);
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::down, cx(build), cy(build)));
    CHECK_FALSE(st.is_open());
    // Outside the bar and closed: not ours.
    CHECK_FALSE(menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::down, 10, 1000)).consumed);
    CHECK(st.hover == kBuild);
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, 10, 1000));
    CHECK(st.hover == -1);
}

TEST_CASE("mouse: moving over another title while open switches menus; rows select") {
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild, false);
    auto L = lay(bar, st, m);
    const Rect help = L.items[4].rect;
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, cx(L.rows[3].rect), cy(L.rows[3].rect)));
    CHECK(st.selected == 3);
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, cx(L.rows[4].rect), cy(L.rows[4].rect)));
    CHECK(st.selected == 3); // disabled rows don't take the selection
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, cx(help), cy(help)));
    CHECK(st.open == 4);
}

TEST_CASE("mouse: release over an entry runs it; press outside closes and is swallowed") {
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    auto L = lay(bar, st, m);
    const Rect build = L.items[kBuild].rect;
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::down, cx(build), cy(build)));
    L = lay(bar, st, m);
    // Press-drag-release onto "Clean build".
    const Rect row = L.rows[1].rect;
    menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::move, cx(row), cy(row)));
    auto a = menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::up, cx(row), cy(row)));
    CHECK(a.consumed);
    CHECK(a.command == "BuildGame!");
    CHECK_FALSE(st.is_open());

    menu_bar_open(bar, st, kBuild);
    L = lay(bar, st, m);
    // Release on the disabled row or the separator does nothing.
    CHECK(menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::up, cx(L.rows[4].rect), cy(L.rows[4].rect)))
              .command.empty());
    CHECK(menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::up, cx(L.rows[2].rect), cy(L.rows[2].rect)))
              .command.empty());
    CHECK(st.is_open());
    a = menu_bar_mouse(bar, st, L, mouse(MouseEvent::Kind::down, 10, 1000));
    CHECK(a.consumed);
    CHECK_FALSE(st.is_open());
}

TEST_CASE("menu bar keys: Shift+j / Shift+k step through the open menu") {
    const MenuBar bar = sample();
    MenuBarState st;
    menu_bar_open(bar, st, kBuild);
    REQUIRE(st.selected == 0);
    CHECK(menu_bar_key(bar, st, k(U'J')).consumed); // SDL sends Shift+j as J
    CHECK(st.selected == 1);
    CHECK(menu_bar_key(bar, st, k(U'j', mod_shift)).consumed);
    CHECK(st.selected == 3); // over the separator; the disabled entry is skipped next
    CHECK(menu_bar_key(bar, st, k(U'K')).consumed);
    CHECK(st.selected == 1);
    CHECK(menu_bar_key(bar, st, k(U'k', mod_shift)).consumed);
    CHECK(st.selected == 0);
}
