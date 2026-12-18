#include "korin/ui/key_notation.h"
#include "korin/ui/lua/runtime.h"
#include "korin/ui/workspace.h"

#include <cstdio>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>

using namespace kr::ui;

TEST_CASE("lua workspace layout: validate before replacing declarations") {
    Workspace ws;
    lua::Runtime runtime(ws);
    CHECK_FALSE(runtime.run("vk.workspace.configure{width=-1}").ok);
    CHECK_FALSE(runtime.run("vk.workspace.configure{width=4294967320}").ok);
    CHECK_FALSE(
        runtime.run("vk.workspace.configure{pages={{name='A',center='a',right_width=4294967320}}}").ok);
    CHECK_FALSE(runtime.run("vk.workspace.configure{widht=10}").ok);
    CHECK_FALSE(
        runtime.run("vk.workspace.configure{pages={{name='A',center='a'},{name='A',center='b'}}}").ok);
    CHECK_FALSE(runtime.run("vk.workspace.configure{pages={[2]={name='Gap',center='g'}}}").ok);
    REQUIRE(runtime.run("vk.workspace.configure{width=24, pages={{name='Test',center='late'}}}").ok);
    CHECK_FALSE(runtime.run("vk.workspace.configure{width=0}").ok);
    CHECK(ws.show_workspace_tab("Test").message == "Unavailable buffer: late");
    CHECK(ws.workspace_tab() == "Editor");
}

namespace {
struct Fixture {
    CommandRegistry reg;
    ModalInput in{reg};
    std::vector<std::string> ran;

    Fixture() {
        reg.add("echo",
                [](const CommandArgs& a) { return CommandResult{true, std::string(a.args)}; },
                {.min_abbrev = 2});
        reg.add("BuildGame", [this](const CommandArgs& a) {
            ran.push_back("BuildGame" + std::string(a.bang ? "!" : "") +
                          (a.args.empty() ? "" : " " + std::string(a.args)));
            return CommandResult{true, "ok build started"};
        });
        reg.add("DebugStart", [this](const CommandArgs&) {
            ran.push_back("DebugStart");
            return CommandResult{};
        });
    }

    void type(std::string_view keys, std::int64_t now = 0) {
        for (const auto& k : parse_keys(keys)) {
            in.handle(k, now);
        }
    }
};

std::string temp_file(const std::string& name, const std::string& content) {
    const auto p = std::filesystem::temp_directory_path() / name;
    std::ofstream(p) << content;
    return p.string();
}
} // namespace

TEST_CASE("keymap.set with a key string runs host commands") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(
        vk.g.mapleader = " "
        vk.keymap.set("n", "<leader>b", ":BuildGame<CR>", { desc = "build" })
    )")
                .ok);
    f.type(" b");
    CHECK(f.ran == std::vector<std::string>{"BuildGame"});
    CHECK(f.in.message().message == "ok build started");
}

TEST_CASE("keymap.set with a function gets called with the count") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(
        hits = {}
        vk.keymap.set({ "n" }, "<C-b>", function(count) table.insert(hits, count) end)
    )")
                .ok);
    f.type("<C-b>3<C-b>");
    CHECK(rt.run("assert(#hits == 2 and hits[1] == 0 and hits[2] == 3)").ok);
}

TEST_CASE("keymap.set in insert and command modes; keymap.del removes") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(
        vk.keymap.set("i", "jk", "<Esc>")
        vk.keymap.set("c", "<C-b>", "BuildGame")
        vk.keymap.set("n", "x", ":BuildGame<CR>")
        vk.keymap.del("n", "x")
    )")
                .ok);
    f.type("ijk");
    CHECK(f.in.mode() == Mode::normal);
    f.type(":<C-b><CR>");
    CHECK(f.ran == std::vector<std::string>{"BuildGame"});
    f.type("x");
    CHECK(f.ran.size() == 1);
}

TEST_CASE("keymap.set rejects unknown modes with a Lua error") {
    Fixture f;
    lua::Runtime rt(f.in);
    const auto r = rt.run(R"(vk.keymap.set("q", "x", ":echo<CR>"))");
    CHECK_FALSE(r.ok);
    CHECK(r.message.find("unknown mode") != std::string::npos);
}

TEST_CASE("create_user_command: function gets args, fargs and bang") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(
        vk.api.create_user_command("Rebuild", function(opts)
            last = opts
            vk.cmd("BuildGame! " .. opts.args)
            vk.cmd("DebugStart")
        end, { desc = "build and debug", nargs = "*" })
    )")
                .ok);
    const auto r = f.reg.run("Rebuild! release fast");
    CHECK(r.ok);
    CHECK(f.ran == std::vector<std::string>{"BuildGame! release fast", "DebugStart"});
    CHECK(rt.run(R"(assert(last.bang == true and last.args == "release fast"
                          and #last.fargs == 2 and last.fargs[2] == "fast"))")
              .ok);
    REQUIRE(f.reg.find("Rebuild"));
    CHECK(f.reg.find("Rebuild")->help == "build and debug");
}

TEST_CASE("create_user_command: string command, nargs 0, name rules, delete") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(vk.api.create_user_command("B", "BuildGame", { nargs = 0 }))").ok);
    CHECK(f.reg.run("B").ok);
    CHECK(f.ran.size() == 1);
    const auto bad = f.reg.run("B extra");
    CHECK_FALSE(bad.ok);
    CHECK(bad.message == "E488: Trailing characters: extra");

    const auto r = rt.run(R"(vk.api.create_user_command("lower", "BuildGame", {}))");
    CHECK_FALSE(r.ok);
    CHECK(r.message.find("uppercase") != std::string::npos);

    REQUIRE(rt.run(R"(vk.api.del_user_command("B"))").ok);
    CHECK_FALSE(f.reg.run("B").ok);
}

TEST_CASE("vk.menu adds entries and separators, reads checked and cleans up on destroy") {
    Fixture f;
    MenuBar bar;
    bar.add("Build", {.label = "Host", .command = "BuildGame"});
    {
        lua::Runtime rt(f.in, &bar);
        REQUIRE(rt.run(R"(
            vk.menu.add("Build", { label = "Build game", cmd = "BuildGame", keys = "<leader>b" })
            vk.menu.add("Build", "Clean build", "BuildGame!", { keys = "<leader>B" })
            local on = false
            vk.menu.add("Build", { label = "Toggle", cmd = "BuildGame",
                                   checked = function() return on end })
            vk.menu.rule("Build")
            vk.menu.add("Tools", { label = "Run", cmd = "DebugStart" })
            on = true
        )")
                    .ok);
        REQUIRE(bar.menus.size() == 2);
        const auto& entries = bar.menus[0].entries;
        REQUIRE(entries.size() == 5);
        CHECK(entries[1].label == "Build game");
        CHECK(entries[1].command == "BuildGame");
        CHECK(entries[1].keys == "<leader>b");
        CHECK(entries[1].owner != nullptr);
        CHECK(entries[2].label == "Clean build");
        CHECK(entries[2].command == "BuildGame!");
        REQUIRE(entries[3].checked);
        CHECK(entries[3].checked());
        CHECK(entries[4].separator);
        CHECK(bar.menus[1].entries[0].label == "Run");
        CHECK_FALSE(rt.run(R"(vk.menu.add("Build", { label = "", cmd = "BuildGame" }))").ok);
        CHECK_FALSE(rt.run(R"(vk.menu.add("Build", { label = "Bad", cmd = "x", checked = 1 }))").ok);
        REQUIRE(rt.run(R"(assert(vk.menu.remove("Tools", "Run")))").ok);
        CHECK(bar.menus[1].entries.empty());
        REQUIRE(rt.run(R"(vk.menu.add("Tools", { label = "Run", cmd = "DebugStart" }))").ok);
    }
    CHECK(bar.menus.size() == 1);
    REQUIRE(bar.menus[0].entries.size() == 1);
    CHECK(bar.menus[0].entries[0].label == "Host");
}

TEST_CASE("errors in Lua commands and maps become command results, not crashes") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run(R"(
        vk.api.create_user_command("Boom", function() error("kaboom") end, {})
        vk.keymap.set("n", "z", function() error("map failed") end)
    )")
                .ok);
    const auto r = f.reg.run("Boom");
    CHECK_FALSE(r.ok);
    CHECK(r.message.find("kaboom") != std::string::npos);
    CHECK(r.message.find('\n') == std::string::npos); // one line, no traceback
    f.type("z");
    CHECK_FALSE(f.in.message().ok);
    CHECK(f.in.message().message.find("map failed") != std::string::npos);
}

TEST_CASE("vk.cmd raises on failure; vk.notify and print reach the user") {
    Fixture f;
    lua::Runtime rt(f.in);
    auto r = rt.run(R"(vk.cmd("Nope"))");
    CHECK_FALSE(r.ok);
    CHECK(r.message.find("E492") != std::string::npos);

    REQUIRE(rt.run(R"(vk.notify("saved"))").ok);
    CHECK(f.in.message().message == "saved");
    REQUIRE(rt.run(R"(vk.notify("disk full", "error"))").ok);
    CHECK_FALSE(f.in.message().ok);

    REQUIRE(rt.run(R"(print("a", 1, true))").ok);
    REQUIRE_FALSE(f.in.console_log().empty());
    CHECK(f.in.console_log().back().text == "a\t1\ttrue");
}

TEST_CASE("vk.o.timeoutlen reads and writes the input option") {
    Fixture f;
    lua::Runtime rt(f.in);
    REQUIRE(rt.run("vk.o.timeoutlen = 300").ok);
    CHECK(f.in.options().timeout_ms == 300);
    CHECK(rt.run("assert(vk.o.timeoutlen == 300)").ok);
}

TEST_CASE(":lua and :source run through the command registry") {
    Fixture f;
    lua::Runtime rt(f.in);
    CHECK(f.reg.run("lua vk.cmd('BuildGame')").ok);
    CHECK(f.ran.size() == 1);
    const auto r = f.reg.run("lua =1 + 2");
    CHECK(r.ok);
    CHECK(f.in.console_log().back().text == "3");

    const auto path = temp_file("korin_ui_source_test.lua", "vk.cmd('DebugStart')\n");
    CHECK(f.reg.run("so " + path).ok);
    CHECK(f.ran.back() == "DebugStart");
    CHECK_FALSE(f.reg.run("source /no/such/file.lua").ok);
}

TEST_CASE("load_config: missing file is fine, syntax errors are reported") {
    Fixture f;
    lua::Runtime rt(f.in);
    CHECK(rt.load_config("/no/such/init.lua").ok);
    const auto path = temp_file("korin_ui_bad_init.lua", "vk.keymap.set(\n");
    const auto r = rt.load_config(path);
    CHECK_FALSE(r.ok);
    CHECK(r.message.find("korin_ui_bad_init.lua") != std::string::npos);
}

TEST_CASE("destroying the runtime removes its maps and commands") {
    Fixture f;
    {
        lua::Runtime rt(f.in);
        REQUIRE(rt.run(R"(
            vk.keymap.set("n", "z", function() end)
            vk.keymap.set("n", "y", ":BuildGame<CR>")
            vk.api.create_user_command("Mine", function() end, {})
        )")
                    .ok);
    }
    CHECK(f.in.keymap(Mode::normal)->empty());
    CHECK(f.reg.find("Mine") == nullptr);
    CHECK(f.reg.find("lua") == nullptr);
    CHECK(f.reg.find("BuildGame") != nullptr);
    f.type("z"); // must not touch a closed Lua state
}

TEST_CASE("default_config_path follows XDG") {
    CHECK(lua::default_config_path("engine").ends_with("/engine/init.lua"));
}

namespace {
struct ActionFixture {
    Workspace ws;
    std::vector<std::string> ran;

    ActionFixture() {
        for (auto [name, keys] : {std::pair{"BuildGame", "<F5>"}, std::pair{"RunGame", "<F6>"}}) {
            REQUIRE(ws.register_action({.name = name,
                                        .label = name,
                                        .menu = "Build",
                                        .keys = keys,
                                        .run =
                                            [this, n = std::string(name)](const CommandArgs&) {
                                                ran.push_back(n);
                                                return CommandResult{};
                                            }})
                        .ok);
        }
    }

    void type(std::string_view keys) {
        for (const auto& k : parse_keys(keys, ws.input().options().leader)) {
            ws.key(k, 0);
        }
    }

    std::string last() { return ran.empty() ? "" : ran.back(); }
};
} // namespace

TEST_CASE("vk.action.configure: a config file applies its settings as one batch") {
    ActionFixture f;
    lua::Runtime rt(f.ws);
    const auto swap = temp_file(
        "korin_ui_actions.lua",
        "vk.g.mapleader = ','\n"
        "vk.action.configure('BuildGame', {keys = '<leader>b', menu = 'Projeto', label = 'Compilar'})\n"
        "vk.action.configure('RunGame', {keys = '<F5>'})\n");
    REQUIRE(rt.load_config(swap).ok);
    f.type(",b");
    CHECK(f.last() == "BuildGame");
    f.type("<F5>");
    CHECK(f.last() == "RunGame");

    SUBCASE("a failing reload keeps the active shortcuts") {
        const auto bad = temp_file("korin_ui_actions_bad.lua",
                                   "vk.action.configure('BuildGame', {keys = '<F7>'})\nerror('boom')\n");
        CHECK_FALSE(rt.load_config(bad).ok);
        const auto clash =
            temp_file("korin_ui_actions_clash.lua",
                      "vk.action.configure('BuildGame', {keys = '<F6>'})\n"); // RunGame goes back to <F6>
        CHECK_FALSE(rt.load_config(clash).ok);
        f.ran.clear();
        f.type("<F5>");
        CHECK(f.last() == "RunGame");
    }
    SUBCASE("a reload without settings restores the defaults") {
        REQUIRE(rt.load_config(temp_file("korin_ui_actions_none.lua", "-- nothing\n")).ok);
        f.type("<F5>");
        CHECK(f.last() == "BuildGame");
    }
    SUBCASE("outside a config file it applies at once, on top of the current settings") {
        REQUIRE(rt.run("vk.action.configure('BuildGame', {keys = false})").ok);
        f.ran.clear();
        f.type(",b");
        CHECK(f.ran.empty());
        f.type("<F5>");
        CHECK(f.last() == "RunGame");
    }
    CHECK_FALSE(rt.run("vk.action.configure('Nope', {})").ok);
    CHECK_FALSE(rt.run("vk.action.configure('BuildGame', {key = '<F9>'})").ok);
}

TEST_CASE("vk.action: legacy calls cannot replace an action's command, menu item or shortcut") {
    ActionFixture f;
    lua::Runtime rt(f.ws);
    const auto refused = rt.run("vk.keymap.set('n', '<F5>', ':DebugStart<CR>')");
    CHECK_FALSE(refused.ok);
    CHECK(refused.message.find("vk.action.configure") != std::string::npos);
    CHECK_FALSE(rt.run("vk.keymap.del('n', '<F5>')").ok);
    CHECK_FALSE(rt.run("vk.api.create_user_command('BuildGame', 'echo hi', {})").ok);
    CHECK_FALSE(rt.run("vk.api.del_user_command('BuildGame')").ok);
    CHECK_FALSE(rt.run("vk.menu.remove('Build', 'BuildGame')").ok);
    f.type("<F5>");
    CHECK(f.last() == "BuildGame");
    CHECK(rt.run("vk.keymap.set('n', '<F9>', ':RunGame<CR>')").ok); // free keys still map
}

TEST_CASE("vk.theme.configure: strict colors, known names, restart once locked") {
    Workspace ws;
    lua::Runtime rt(ws);
    CHECK_FALSE(rt.run("vk.theme.configure{accent = 'red'}").ok);
    CHECK_FALSE(rt.run("vk.theme.configure{accent = '#FF887'}").ok);
    CHECK_FALSE(rt.run("vk.theme.configure{acent = '#FF8877'}").ok);
    CHECK(ws.palette(Palette{}).accent == Palette{}.accent);
    REQUIRE(rt.run("vk.theme.configure{accent = '#ff8877'}").ok);
    CHECK(ws.palette(Palette{}).accent == Rgb8{0xFF, 0x88, 0x77});

    ws.lock_palette();
    const auto reload =
        rt.load_config(temp_file("korin_ui_theme.lua", "vk.theme.configure{text = '#FFFFFF'}\n"));
    CHECK(reload.ok);
    CHECK(reload.message.find("restart") != std::string::npos);
    CHECK(ws.palette(Palette{}).accent == Rgb8{0xFF, 0x88, 0x77});
}

TEST_CASE("vk.settings and load_configs: the settings file loads first, init.lua wins") {
    ActionFixture f;
    REQUIRE(f.ws.settings().add({.path = "Game.fov", .value = 90, .range = std::pair{60, 120}}).ok);
    lua::Runtime rt(f.ws);
    REQUIRE(rt.run("vk.settings.set('Game.fov', 100)").ok);
    CHECK(f.ws.settings().value("Game.fov") == SettingValue{100});
    REQUIRE(rt.run("assert(vk.settings.get('Game.fov') == 100)").ok);
    REQUIRE(rt.run("assert(vk.settings.get('Game.nothing') == nil)").ok);
    CHECK_FALSE(rt.run("vk.settings.set('Game.fov', 500)").ok);
    CHECK_FALSE(rt.run("vk.settings.set('Game.fov', 1.5)").ok);
    CHECK_FALSE(rt.run("vk.settings.set('Game.fov', {})").ok);

    // What the settings panel writes, then a hand-written init.lua.
    REQUIRE(f.ws.settings().set("Shortcuts.BuildGame", std::string("<F7>")).ok);
    REQUIRE(f.ws.settings().set("Shortcuts.RunGame", std::string("<F8>")).ok);
    REQUIRE(f.ws.settings().set("Shortcuts.timeoutlen", 300).ok);
    const auto panel = temp_file("korin_ui_settings.lua", f.ws.settings().lua());
    const auto init = temp_file("korin_ui_init.lua", "vk.action.configure('RunGame', {keys = '<F9>'})\n");
    REQUIRE(f.ws.settings().reset("Shortcuts.BuildGame").ok);
    REQUIRE(f.ws.settings().reset("Shortcuts.RunGame").ok);
    REQUIRE(f.ws.settings().reset("Shortcuts.timeoutlen").ok);

    REQUIRE(rt.load_configs({panel, "/no/such/init.lua", init}).ok);
    CHECK(f.ws.input().options().timeout_ms == 300);
    f.type("<F7>");
    CHECK(f.last() == "BuildGame");
    f.type("<F9>");
    CHECK(f.last() == "RunGame");
    CHECK(f.ws.settings().value("Shortcuts.RunGame") == SettingValue{std::string("<F9>")});
}
