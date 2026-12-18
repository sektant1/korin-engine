#include "korin/ui/key_notation.h"
#include "korin/ui/settings_view.h"
#include "korin/ui/workspace.h"

#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

using namespace kr::ui;

namespace {

void type(Workspace& ws, std::string_view keys) {
    for (const auto& k : parse_keys(keys, ws.input().options().leader)) {
        ws.key(k, 0);
    }
}

void press(SettingsBuffer& panel, std::string_view keys) {
    for (const auto& k : parse_keys(keys)) {
        panel.key(k);
    }
}

std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

TEST_CASE("settings: add validates, set applies and keeps the old value on failure") {
    Settings s;
    int fov = 0;
    CHECK_FALSE(s.add({.path = "fov", .value = 90}).ok); // no section
    CHECK_FALSE(s.add({.path = "Game.fov", .value = 10, .range = std::pair{60, 120}}).ok);
    CHECK_FALSE(s.add({.path = "Game.mode", .value = std::string("x"), .choices = {"a", "b"}}).ok);
    REQUIRE(s.add({.path = "Game.fov",
                   .value = 90,
                   .range = std::pair{60, 120},
                   .apply =
                       [&](const SettingValue& v) {
                           if (std::get<int>(v) == 77) {
                               return CommandResult{false, "unlucky"};
                           }
                           fov = std::get<int>(v);
                           return CommandResult{};
                       }})
                .ok);
    CHECK_FALSE(s.add({.path = "Game.fov", .value = 90}).ok); // duplicate
    REQUIRE(s.add({.path = "Editor.width", .value = 30}).ok);
    REQUIRE(s.add({.path = "Game.vsync", .value = true}).ok); // joins its section
    CHECK(s.entries()[1].setting.path == "Game.vsync");
    CHECK_FALSE(s.dirty());

    CHECK_FALSE(s.set("Game.fov", 200).ok);  // out of range
    CHECK_FALSE(s.set("Game.fov", true).ok); // wrong type
    CHECK_FALSE(s.set("Game.nothing", 1).ok);
    REQUIRE(s.set("Game.fov", 100).ok);
    CHECK(fov == 100);
    CHECK(s.dirty());
    const auto failed = s.set("Game.fov", 77);
    CHECK_FALSE(failed.ok);
    CHECK(failed.message == "unlucky");
    CHECK(s.value("Game.fov") == SettingValue{100});
    CHECK(s.changed(*s.find("Game.fov")));
    REQUIRE(s.reset("Game.fov").ok);
    CHECK(fov == 90);
    CHECK_FALSE(s.changed(*s.find("Game.fov")));
}

TEST_CASE("settings: a restart setting says so; set_default moves the default") {
    Settings s;
    REQUIRE(s.add({.path = "Game.vsync", .value = true, .restart = true}).ok);
    const auto r = s.set("Game.vsync", false);
    REQUIRE(r.ok);
    CHECK(r.message.find("restart") != std::string::npos);
    REQUIRE(s.add({.path = "Editor.width", .value = 30, .range = std::pair{10, 99}}).ok);
    CHECK(s.set_default("Editor.width", 21));
    CHECK(s.value("Editor.width") == SettingValue{21});
    CHECK_FALSE(s.set_default("Editor.width", 500));
}

TEST_CASE("settings: save writes only changed settings, as Lua") {
    namespace fs = std::filesystem;
    const auto file =
        fs::temp_directory_path() / ("vk-settings-" + std::to_string(getpid())) / "settings.lua";
    Settings s;
    s.file = file;
    REQUIRE(s.add({.path = "Game.fov", .value = 90}).ok);
    REQUIRE(s.add({.path = "Game.name", .value = std::string("x")}).ok);
    REQUIRE(s.add({.path = "Shortcuts.timeoutlen",
                   .value = 1000,
                   .lua = [](const SettingValue& v) { return "vk.o.timeoutlen = " + lua_literal(v); }})
                .ok);
    CHECK(s.lua().find("Game.fov") == std::string::npos);
    REQUIRE(s.set("Game.fov", 100).ok);
    CHECK_FALSE(s.set("Game.name", std::string("two\nlines")).ok);
    REQUIRE(s.set("Game.name", std::string("say \"hi\"\\")).ok);
    REQUIRE(s.set("Shortcuts.timeoutlen", 500).ok);
    REQUIRE(s.save().ok);
    CHECK_FALSE(s.dirty());
    const auto text = slurp(file);
    CHECK(text.find("vk.settings.set(\"Game.fov\", 100)") != std::string::npos);
    CHECK(text.find("vk.settings.set(\"Game.name\", \"say \\\"hi\\\"\\\\\")") != std::string::npos);
    CHECK(text.find("vk.o.timeoutlen = 500") != std::string::npos);
    fs::remove_all(file.parent_path());
}

TEST_CASE("settings panel: keys step, toggle, edit and reset") {
    Settings s;
    bool vsync = true;
    REQUIRE(s.add({.path = "Game.vsync",
                   .value = true,
                   .apply =
                       [&](const SettingValue& v) {
                           vsync = std::get<bool>(v);
                           return CommandResult{};
                       }})
                .ok);
    REQUIRE(s.add({.path = "Game.fov", .value = 90, .range = std::pair{60, 120}}).ok);
    REQUIRE(s.add({.path = "Game.quality", .value = std::string("high"), .choices = {"low", "high"}}).ok);
    REQUIRE(s.add({.path = "Game.title", .value = std::string("demo")}).ok);
    SettingsBuffer panel(s);

    press(panel, "<Space>");
    CHECK_FALSE(vsync);
    CHECK(panel.status().dirty);
    press(panel, "jll");
    CHECK(panel.cursor() == 1);
    CHECK(s.value("Game.fov") == SettingValue{92});
    press(panel, "jl");
    CHECK(s.value("Game.quality") == SettingValue{std::string("low")});
    press(panel, "j<CR>");
    REQUIRE(panel.editing());
    press(panel, "<BS><BS><BS><BS>game<Esc>");
    CHECK_FALSE(panel.editing());
    CHECK(s.value("Game.title") == SettingValue{std::string("demo")}); // Esc drops the edit
    press(panel, "<CR><BS><BS><BS><BS>game<CR>");
    CHECK(s.value("Game.title") == SettingValue{std::string("game")});
    press(panel, "r");
    CHECK(s.value("Game.title") == SettingValue{std::string("demo")});
    press(panel, "k<CR>"); // a choice cycles
    CHECK(s.value("Game.quality") == SettingValue{std::string("high")});
    press(panel, "k<CR><BS><BS>500<CR>"); // out of range
    CHECK(panel.feedback().starts_with("error:"));
    CHECK(s.value("Game.fov") == SettingValue{92});
    press(panel, "G");
    CHECK(panel.cursor() == 3);
    press(panel, "g");
    CHECK(panel.cursor() == 0);
}

TEST_CASE("settings panel: draws a row per setting under its section") {
    Settings s;
    REQUIRE(s.add({.path = "Game.vsync", .label = "vertical sync", .value = true}).ok);
    REQUIRE(s.add({.path = "Editor.width", .value = 30}).ok);
    REQUIRE(s.set("Editor.width", 31).ok);
    SettingsBuffer panel(s);
    Theme theme;
    const auto m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(theme, m, dl);
    panel.draw(c, {0, 0, 900, 400}, true);
    std::string text;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            text += t->utf8 + "|";
        }
    }
    CHECK(text.find("Game") != std::string::npos);
    CHECK(text.find("vertical sync") != std::string::npos);
    CHECK(text.find("[x]") != std::string::npos);
    CHECK(text.find("Editor") != std::string::npos);
    CHECK(text.find("*") != std::string::npos); // width differs from its default
}

TEST_CASE("workspace settings: shortcuts, timeout, leader and :Settings") {
    Workspace ws;
    int builds = 0;
    REQUIRE(ws.register_action({.name = "BuildGame",
                                .keys = "<leader>b",
                                .run =
                                    [&](const CommandArgs&) {
                                        ++builds;
                                        return CommandResult{};
                                    }})
                .ok);
    auto& s = ws.settings();
    REQUIRE(s.find("Shortcuts.BuildGame"));
    CHECK(s.value("Shortcuts.BuildGame") == SettingValue{std::string("<leader>b")});

    REQUIRE(s.set("Shortcuts.timeoutlen", 250).ok);
    CHECK(ws.input().options().timeout_ms == 250);

    REQUIRE(s.set("Shortcuts.leader", std::string(",")).ok);
    CHECK(ws.input().options().leader == U',');
    type(ws, ",b");
    CHECK(builds == 1);
    CHECK_FALSE(s.set("Shortcuts.leader", std::string("ab")).ok);

    REQUIRE(s.set("Shortcuts.BuildGame", std::string("<F7>")).ok);
    type(ws, "<F7>");
    CHECK(builds == 2);
    CHECK(s.lua().find("vk.action.configure(\"BuildGame\", {keys = \"<F7>\"})") != std::string::npos);
    CHECK(s.lua().find("vk.g.mapleader = \",\"") != std::string::npos);

    const auto windows = ws.window_count();
    REQUIRE(ws.input().execute("Settings").ok);
    CHECK(ws.window_count() == windows + 1);
    REQUIRE(ws.buffer(ws.focused_window()));
    CHECK(ws.buffer(ws.focused_window())->type() == "settings");
    REQUIRE(ws.input().execute("Settings").ok); // focuses the open one
    CHECK(ws.window_count() == windows + 1);
}
