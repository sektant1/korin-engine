#include "korin/ui/canvas.h"
#include "korin/ui/line_editor.h"
#include "korin/ui/workspace.h"

#include <doctest/doctest.h>
#include <string>

using namespace kr::ui;

namespace {

void draw(Workspace& ws) {
    const Theme theme;
    const CellMetrics m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(theme, m, dl);
    ws.frame(c, 1280, 600);
}

struct Fixture {
    Workspace ws;
    std::string system = "set timeoutlen=42\n";
    int gets = 0;
    std::int64_t t = 0;

    Fixture() {
        ws.set_clipboard({[this] {
                              ++gets;
                              return system;
                          },
                          [this](std::string_view s) { system = std::string(s); }});
        draw(ws);
    }

    void press(char32_t k, std::uint8_t mods = mod_none) { ws.key({k, mods}, ++t); }
};

} // namespace

TEST_CASE("line editor: insert pastes at the cursor") {
    LineEditor e;
    e.set("ab");
    e.handle({key::left});
    e.insert("XY\xC3\xA9");
    CHECK(e.text() == "aXY\xC3\xA9"
                      "b");
    CHECK(e.cursor() == 4);
}

TEST_CASE("clipboard: <C-r>+ pastes the first line into the : command line") {
    Fixture f;
    f.press(U':');
    REQUIRE(f.ws.input().mode() == Mode::command);
    f.press(U'r', mod_ctrl);
    CHECK(f.gets == 0); // waits for the register
    f.press(U'+');
    CHECK(f.ws.input().command_line().text() == "set timeoutlen=42");
    f.press(key::enter);
    CHECK(f.ws.input().options().timeout_ms == 42);
}

TEST_CASE("clipboard: other registers insert nothing; <C-S-v> pastes; newlines become spaces") {
    Fixture f;
    f.system = "a\tb\nc\r\n";
    f.press(U':');
    f.press(U'r', mod_ctrl);
    f.press(U'a'); // register a: nothing, and the key is not typed
    CHECK(f.ws.input().command_line().text().empty());
    f.press(U'v', mod_ctrl | mod_shift);
    CHECK(f.ws.input().command_line().text() == "a b c");
}

TEST_CASE("clipboard: the console prompt takes pastes") {
    Fixture f;
    f.ws.input().set_console_open(true);
    f.press(U'v', mod_ctrl | mod_shift);
    CHECK(f.ws.input().console_input().text() == "set timeoutlen=42");
}

TEST_CASE("clipboard: Normal mode leaves <C-r> and <C-S-v> alone") {
    Fixture f;
    f.press(U'r', mod_ctrl);
    f.press(U'+');
    f.press(U'v', mod_ctrl | mod_shift);
    CHECK(f.gets == 0);
    CHECK(f.ws.input().mode() == Mode::normal);
}

TEST_CASE("clipboard: the finder query takes pastes; <C-y> copies the selected item") {
    Fixture f;
    REQUIRE(f.ws.register_finder({"things",
                                  "Things",
                                  [] { return std::vector<FinderItem>{{"e", "Editor"}, {"p", "Player"}}; },
                                  [](std::string_view) { return CommandResult{}; }})
                .ok);
    REQUIRE(f.ws.open_finder("things").ok);
    f.system = "Edit";
    f.press(U'v', mod_ctrl | mod_shift);
    REQUIRE(f.ws.finder().selected());
    const std::string label = f.ws.finder().selected()->label;
    CHECK(label == "Editor");
    f.system.clear();
    f.press(U'y', mod_ctrl);
    CHECK(f.system == "Editor");
    CHECK(f.ws.finder_open());
}

TEST_CASE("clipboard: without one set, the keys change nothing") {
    Workspace ws;
    draw(ws);
    ws.key({U':'}, 1);
    ws.key({U'v', mod_ctrl | mod_shift}, 2);
    ws.key({U'r', mod_ctrl}, 3);
    ws.key({U'+'}, 4);
    CHECK(ws.input().command_line().text().empty());
    CHECK_FALSE(ws.paste("x") == false); // the : line still takes text by hand
    CHECK(ws.input().command_line().text() == "x");
}
