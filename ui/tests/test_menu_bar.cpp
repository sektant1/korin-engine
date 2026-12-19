#include "korin/ui/menu_bar.h"

#include <doctest/doctest.h>
#include <variant>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

bool g_gridOn = true;

MenuBar sample() {
    MenuBar b;
    b.name = "engine";
    b.tagline = "sandbox · vulkan · debug";
    for (const char* t : {"Scene", "Assets"}) {
        b.menu(t);
    }
    b.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
    b.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    b.addSeparator("Build");
    b.add("Build", {.label = "Show grid", .command = "ToggleGrid", .checked = [] { return g_gridOn; }});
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
    return layoutMenuBar(b, st, {0, 0, screen(m).w, menuBarHeight(th, m)}, screen(m), th, m);
}

KeyEvent k(char32_t c, std::uint8_t mods = ModNone) {
    return {c, mods};
}

MouseEvent mouse(MouseEvent::Kind kind, int x, int y, MouseButton b = MouseButton::Left) {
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
        CHECK(menuBarHeight(th, m) == m.cellH() + 4 * s + s);
    }
}

TEST_CASE("menu bar: a popup row on its side, on whole physical pixels") {
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const int adv = m.grid.advance;
        const auto l = lay(sample(), {}, m);
        CHECK(l.bottomBorder == Rect{0, l.area.h - s, l.area.w, s});
        CHECK(l.textY == 2 * s);
        CHECK(l.textH == m.cellH());
        CHECK(l.nameX == (4 + 6) * s); // s2 bar padding + s3 name padding
        CHECK(l.markX == l.nameX + 6 * adv);
        REQUIRE(l.items.size() == 5);
        // s3 after the `_`, then s4, then titles padded s3 with no gaps.
        CHECK(l.items[0].rect.x == l.markX + adv + (6 + 8) * s);
        CHECK(l.items[0].textX == l.items[0].rect.x + 6 * s);
        CHECK(l.items[0].rect.w == 12 * s + 5 * adv);
        CHECK(l.items[1].rect.x == l.items[0].rect.right());
        CHECK(l.items[0].rect == Rect{l.items[0].rect.x, s, l.items[0].rect.w, m.cellH() + 2 * s});
        // Key letters: the first letter by default.
        CHECK(l.items[0].before.empty());
        CHECK(l.items[0].key == "S");
        CHECK(l.items[0].after == "cene");
        CHECK(l.items[0].keyX == l.items[0].textX);
        CHECK(l.items[0].current);
        CHECK_FALSE(l.items[0].underline.empty());
        CHECK(l.items[0].underline.w == adv);
        CHECK(l.items[0].underline.h == s);
        CHECK(l.items[0].underline.bottom() <= l.items[0].rect.bottom());
        CHECK_FALSE(l.items[1].current);
        CHECK(l.items[1].underline.empty());
        // The context label in brackets, grid size, s2 + s3 from the right edge.
        CHECK(l.tagline == "[sandbox · vulkan · debug]");
        CHECK(l.taglineX + codepointCount(l.tagline) * adv == l.area.w - 10 * s);
        CHECK(l.popupMenu == -1);
        CHECK(l.rows.empty());
    }
}

TEST_CASE("menu bar: an explicit key letter splits the title and answers Alt+letter") {
    MenuBar bar = sample();
    bar.menus[1].key = U's'; // Assets: the first s
    const auto m = metrics(1);
    const auto l = lay(bar, {}, m);
    CHECK(l.items[1].before == "A");
    CHECK(l.items[1].key == "s");
    CHECK(l.items[1].after == "sets");
    CHECK(l.items[1].keyX == l.items[1].textX + m.grid.advance);
    CHECK(menuBarFindKey(bar, U'S') == 0); // Scene keeps its S
    bar.menus[0].key = U'c';
    CHECK(menuBarFindKey(bar, U'S') == 1);
    MenuBarState st;
    CHECK(menuBarKey(bar, st, k(U'c', ModAlt)).consumed);
    CHECK(st.open == 0);
}

TEST_CASE("menu bar narrow: the context label goes first, then titles from the right") {
    const Theme th;
    const auto m = metrics(1);
    const int h = menuBarHeight(th, m);
    const auto wide = lay(sample(), {}, m);
    const int end = wide.items.back().rect.right();
    auto at = [&](int w) { return layoutMenuBar(sample(), {}, {0, 0, w, h}, {0, 0, w, 900}, th, m); };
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
    const auto l = lay(sample(), st, m);
    drawMenuBar(c, l);
    int raised = 0, line = 0, accentFills = 0, underline = 0;
    std::vector<std::string> accentText;
    for (const auto& cmd : out.cmds) {
        if (const auto* r = std::get_if<FillCmd>(&cmd)) {
            raised += r->color == Token::Raised;
            line += r->color == Token::Line && r->rect == l.items[0].rect;
            accentFills += r->color == Token::Accent;
            underline += r->color == Token::Text && r->rect == l.items[0].underline;
        } else if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            if (t->color == Token::Accent) {
                accentText.push_back(t->utf8);
            }
            if (t->utf8 == "S") {
                CHECK(t->color == Token::Text); // the current key letter
            }
            if (t->utf8 == l.tagline) {
                CHECK(t->color == Token::Muted);
                CHECK(t->role == FontRole::Grid);
            }
        }
    }
    CHECK(raised == 1); // hover only; the current item is on line
    CHECK(line == 1);
    CHECK(underline == 1);
    CHECK(accentFills == 0); // no accent underlines any more
    CHECK(accentText == std::vector<std::string>{"_", "A", "B", "R", "H"});
}

// --- Dropdown layout ---------------------------------------------------------------------

TEST_CASE("dropdown: under its title, sharing the bar border, whole rows, marker and keys") {
    for (int s : {1, 2}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const auto bar = sample();
        MenuBarState st;
        menuBarOpen(bar, st, kBuild);
        CHECK(st.selected == 0);
        const auto l = lay(bar, st, m);
        CHECK(l.items[kBuild].current);  // the open title looks current
        CHECK_FALSE(l.items[0].current); // one accent underline at a time
        CHECK(l.popupMenu == kBuild);
        CHECK(l.popup.x == l.items[kBuild].rect.x);
        CHECK(l.popup.y == l.bottomBorder.y);
        REQUIRE(l.rows.size() == 5);
        CHECK(l.rows[0].rect.h == m.cellH());
        CHECK(l.rows[2].separator);
        CHECK(l.rows[2].rect.h == (4 + 1 + 4) * s);
        CHECK(l.rows[0].selected);
        CHECK(l.rows[0].text == "> "
                                "    "
                                "Build game"); // toggle column for every row
        CHECK(l.rows[1].text == "  "
                                "    "
                                "Clean build");
        CHECK(l.rows[3].text == "  [x] Show grid");
        CHECK(l.rows[0].keys == "<leader>b");
        CHECK_FALSE(l.rows[4].enabled);
        // The content is wider than the 24-cell minimum; keys right-aligned at s3 padding.
        const int cols = (l.popup.w - 2 * 6 * s - 2 * s) / m.grid.advance;
        CHECK(cols == 31);
        CHECK(l.rows[0].keysX + 9 * m.grid.advance == l.rows[0].rect.right() - 6 * s);
        CHECK(l.popup.bottom() == l.rows.back().rect.bottom() + s);
    }
}

TEST_CASE("dropdown stays inside the screen") {
    const Theme th;
    const auto m = metrics(1);
    auto bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild);
    const int titleX = lay(bar, st, m).items[kBuild].rect.x;
    const Rect narrow{0, 0, titleX + 100, 900};
    const auto l = layoutMenuBar(bar, st, {0, 0, narrow.w, menuBarHeight(th, m)}, narrow, th, m);
    CHECK(l.popup.right() == narrow.right());
}

TEST_CASE("dropdown draw: chrome box with a line border, selected row on line, dashed rule") {
    const Theme th;
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild);
    const auto l = lay(bar, st, m);
    DrawList out;
    Canvas c(th, m, out);
    drawMenuPopup(c, l);
    REQUIRE(!out.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&out.cmds.front());
    REQUIRE(bg);
    CHECK(bg->rect == l.popup);
    CHECK(bg->color == Token::Chrome);
    bool selectedBg = false, mutedDisabled = false, selectedKeysText = false;
    for (const auto& cmd : out.cmds) {
        if (const auto* r = std::get_if<FillCmd>(&cmd)) {
            selectedBg = selectedBg || (r->color == Token::Line && r->rect == l.rows[0].rect);
            CHECK(r->color != Token::Accent);
        } else if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            if (t->utf8.ends_with("Start debugger")) {
                mutedDisabled = t->color == Token::Muted;
            }
            if (t->utf8 == l.rows[0].keys) {
                selectedKeysText = t->color == Token::Text;
            }
        }
    }
    CHECK(selectedBg);
    CHECK(mutedDisabled);
    CHECK(selectedKeysText); // muted doesn't read on line
    // Nothing is drawn while closed.
    DrawList none;
    Canvas c2(th, m, none);
    drawMenuPopup(c2, lay(bar, {}, m));
    CHECK(none.cmds.empty());
}

// --- Model -------------------------------------------------------------------------------

TEST_CASE("model: add makes menus, remove_owned_by drops a script's entries and its empty menus") {
    MenuBar b = sample();
    int owner = 0;
    b.add("Build", {.label = "Mine", .command = "Mine", .owner = &owner});
    b.add("Tools", {.label = "Tool", .command = "Tool", .owner = &owner});
    b.addSeparator("Tools", &owner);
    CHECK(b.menus.size() == 6);
    CHECK(b.removeOwnedBy(&owner) == 3);
    CHECK(b.menus.size() == 5); // Tools went away; Build and the empty Run stay
    CHECK(b.menu("Build").entries.size() == 5);
    CHECK(b.remove("Help", "Keymaps"));
    CHECK_FALSE(b.remove("Help", "Keymaps"));
    CHECK(menuBarFind(b, "as") == 1);
    CHECK(menuBarFind(b, "x") == -1);
}

TEST_CASE("sync_menu_bar enables entries whose command is registered") {
    MenuBar b = sample();
    CommandRegistry reg;
    reg.add("BuildGame", [](const CommandArgs&) { return CommandResult{}; });
    syncMenuBar(b, reg);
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
    CHECK_FALSE(menuBarKey(bar, st, k(U'j')).consumed);
    CHECK_FALSE(menuBarKey(bar, st, k(U'z', ModAlt)).consumed);
    CHECK(menuBarKey(bar, st, k(key::f(10))).consumed);
    CHECK(st.open == 0);
    menuBarClose(st);
    CHECK(menuBarKey(bar, st, k(U'b', ModAlt)).consumed);
    CHECK(st.open == kBuild);
    CHECK(st.selected == 0);
}

TEST_CASE("menu keys: F10 and F10 close; Alt+letter is a menu mnemonic") {
    const auto bar = sample();
    MenuBarState st;
    CHECK(menuBarKey(bar, st, k(key::f(10))).consumed);
    CHECK(st.open == 0);
    CHECK(menuBarKey(bar, st, k(key::f(10))).consumed);
    CHECK_FALSE(st.isOpen());
}

TEST_CASE("keys: j/k skip separators and disabled entries and wrap; h/l switch menus") {
    const auto bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild);
    menuBarKey(bar, st, k(U'j'));
    CHECK(st.selected == 1);
    menuBarKey(bar, st, k(U'j'));
    CHECK(st.selected == 3); // past the rule
    menuBarKey(bar, st, k(key::kDown));
    CHECK(st.selected == 0); // past the disabled entry, wrapped
    menuBarKey(bar, st, k(U'k'));
    CHECK(st.selected == 3);
    menuBarKey(bar, st, k(key::kTab, ModShift));
    CHECK(st.selected == 1);
    menuBarKey(bar, st, k(U'l'));
    CHECK(st.open == 3); // Run: no entries
    CHECK(st.selected == -1);
    menuBarKey(bar, st, k(key::kRight));
    CHECK(st.open == 4);
    menuBarKey(bar, st, k(U'l'));
    CHECK(st.open == 0); // wraps
    menuBarKey(bar, st, k(U'h'));
    CHECK(st.open == 4);
    CHECK(menuBarKey(bar, st, k(U'x')).consumed); // modal: every key is the menu's
    CHECK(menuBarKey(bar, st, k(key::kEscape)).consumed);
    CHECK_FALSE(st.isOpen());
}

TEST_CASE("keys: Enter runs the selected entry and closes; a unique letter runs at once") {
    const auto bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild);
    menuBarKey(bar, st, k(U'j'));
    auto a = menuBarKey(bar, st, k(key::kEnter));
    CHECK(a.consumed);
    CHECK(a.command == "BuildGame!");
    CHECK_FALSE(st.isOpen());

    menuBarOpen(bar, st, kBuild);
    a = menuBarKey(bar, st, k(U's')); // Show grid; Start debugger is disabled
    CHECK(a.command == "ToggleGrid");
    CHECK_FALSE(st.isOpen());

    menuBarOpen(bar, st, kBuild);
    a = menuBarKey(bar, st, k(U'b')); // only "Build game" starts with b
    CHECK(a.command == "BuildGame");

    menuBarOpen(bar, st, 3); // empty menu: Enter just stays
    a = menuBarKey(bar, st, k(key::kEnter));
    CHECK(a.command.empty());
}

TEST_CASE("keys: a letter shared by several entries cycles through them") {
    MenuBar bar;
    bar.add("File", {.label = "Save", .command = "w"});
    bar.add("File", {.label = "Open", .command = "e"});
    bar.add("File", {.label = "Save all", .command = "wa"});
    MenuBarState st;
    menuBarOpen(bar, st, 0);
    CHECK(st.selected == 0);
    CHECK(menuBarKey(bar, st, k(U's')).command.empty());
    CHECK(st.selected == 2);
    menuBarKey(bar, st, k(U'S'));
    CHECK(st.selected == 0);
}

// --- Mouse -------------------------------------------------------------------------------

TEST_CASE("mouse: hover, click a title to open and again to close") {
    const auto m = metrics(2);
    const auto bar = sample();
    MenuBarState st;
    auto l = lay(bar, st, m);
    const Rect build = l.items[kBuild].rect;
    auto a = menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, cx(build), cy(build)));
    CHECK(a.consumed);
    CHECK(st.hover == kBuild);
    CHECK_FALSE(st.isOpen());
    CHECK(menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Down, cx(build), cy(build))).consumed);
    CHECK(st.open == kBuild);
    CHECK(st.selected == -1); // the pointer selects, not the open
    l = lay(bar, st, m);
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Down, cx(build), cy(build)));
    CHECK_FALSE(st.isOpen());
    // Outside the bar and closed: not ours.
    CHECK_FALSE(menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Down, 10, 1000)).consumed);
    CHECK(st.hover == kBuild);
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, 10, 1000));
    CHECK(st.hover == -1);
}

TEST_CASE("mouse: moving over another title while open switches menus; rows select") {
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild, false);
    auto l = lay(bar, st, m);
    const Rect help = l.items[4].rect;
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, cx(l.rows[3].rect), cy(l.rows[3].rect)));
    CHECK(st.selected == 3);
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, cx(l.rows[4].rect), cy(l.rows[4].rect)));
    CHECK(st.selected == 3); // disabled rows don't take the selection
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, cx(help), cy(help)));
    CHECK(st.open == 4);
}

TEST_CASE("mouse: release over an entry runs it; press outside closes and is swallowed") {
    const auto m = metrics(1);
    const auto bar = sample();
    MenuBarState st;
    auto l = lay(bar, st, m);
    const Rect build = l.items[kBuild].rect;
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Down, cx(build), cy(build)));
    l = lay(bar, st, m);
    // Press-drag-release onto "Clean build".
    const Rect row = l.rows[1].rect;
    menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Move, cx(row), cy(row)));
    auto a = menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Up, cx(row), cy(row)));
    CHECK(a.consumed);
    CHECK(a.command == "BuildGame!");
    CHECK_FALSE(st.isOpen());

    menuBarOpen(bar, st, kBuild);
    l = lay(bar, st, m);
    // Release on the disabled row or the separator does nothing.
    CHECK(menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Up, cx(l.rows[4].rect), cy(l.rows[4].rect)))
              .command.empty());
    CHECK(menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Up, cx(l.rows[2].rect), cy(l.rows[2].rect)))
              .command.empty());
    CHECK(st.isOpen());
    a = menuBarMouse(bar, st, l, mouse(MouseEvent::Kind::Down, 10, 1000));
    CHECK(a.consumed);
    CHECK_FALSE(st.isOpen());
}

TEST_CASE("menu bar keys: Shift+j / Shift+k step through the open menu") {
    const MenuBar bar = sample();
    MenuBarState st;
    menuBarOpen(bar, st, kBuild);
    REQUIRE(st.selected == 0);
    CHECK(menuBarKey(bar, st, k(U'J')).consumed); // SDL sends Shift+j as J
    CHECK(st.selected == 1);
    CHECK(menuBarKey(bar, st, k(U'j', ModShift)).consumed);
    CHECK(st.selected == 3); // over the separator; the disabled entry is skipped next
    CHECK(menuBarKey(bar, st, k(U'K')).consumed);
    CHECK(st.selected == 1);
    CHECK(menuBarKey(bar, st, k(U'k', ModShift)).consumed);
    CHECK(st.selected == 0);
}
