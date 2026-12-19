#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {

void type(Workspace& ws, std::string_view keys) {
    for (const auto& k : parseKeys(keys, ws.input().options().leader)) {
        ws.key(k, 0);
    }
}

const MenuEntry* menuEntry(const Workspace& ws, std::string_view menu, std::string_view command) {
    for (const auto& m : ws.menuBar().menus) {
        if (m.label == menu) {
            for (const auto& e : m.entries) {
                if (e.command == command) {
                    return &e;
                }
            }
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("actions: one registration binds command, menu, help and shortcut") {
    Workspace ws;
    int builds = 0;
    REQUIRE(ws.registerAction({.name = "BuildGame",
                               .label = "Build game",
                               .menu = "Build",
                               .keys = "<F5>",
                               .help = "build the game",
                               .run =
                                   [&](const CommandArgs&) {
                                       ++builds;
                                       return CommandResult{};
                                   }})
                .ok);
    REQUIRE(ws.commands().find("BuildGame"));
    CHECK(ws.commands().find("BuildGame")->help == "build the game");
    const auto* item = menuEntry(ws, "Build", "BuildGame");
    REQUIRE(item);
    CHECK(item->label == "Build game");
    CHECK(item->keys == "<F5>");

    REQUIRE(ws.input().execute("BuildGame").ok);
    type(ws, "<F5>");
    CHECK(builds == 2);

    SUBCASE("duplicates, invalid names, invalid keys and collisions change nothing") {
        auto noop = [](const CommandArgs&) { return CommandResult{}; };
        CHECK_FALSE(ws.registerAction({.name = "BuildGame", .run = noop}).ok);
        CHECK_FALSE(ws.registerAction({.name = "build", .run = noop}).ok);
        CHECK_FALSE(ws.registerAction({.name = "Other"}).ok);
        CHECK_FALSE(ws.registerAction({.name = "Other", .keys = "<Bogus>", .run = noop}).ok);
        const auto taken = ws.registerAction({.name = "Other", .keys = "<F5>", .run = noop});
        CHECK_FALSE(taken.ok);
        CHECK(taken.message.find("<F5>") != std::string::npos);
        ws.input().map(Mode::Normal, "<F6>", "x");
        CHECK_FALSE(ws.registerAction({.name = "Other", .keys = "<F6>", .run = noop}).ok);
        CHECK_FALSE(ws.commands().find("Other"));
    }
}

TEST_CASE("actions: settings move, rename, hide and swap shortcuts as one batch") {
    Workspace ws;
    std::string ran;
    auto run = [&](std::string name) {
        return [&ran, name](const CommandArgs&) {
            ran = name;
            return CommandResult{};
        };
    };
    REQUIRE(
        ws.registerAction(
              {.name = "BuildGame", .label = "Build", .menu = "Build", .keys = "<F5>", .run = run("build")})
            .ok);
    REQUIRE(ws.registerAction(
                  {.name = "RunGame", .label = "Run", .menu = "Build", .keys = "<F6>", .run = run("run")})
                .ok);

    REQUIRE(ws.configureActions({{"BuildGame", {.keys = "<F6>", .menu = "Projeto", .label = "Compilar"}},
                                 {"RunGame", {.keys = "<F5>"}}})
                .ok);
    type(ws, "<F5>");
    CHECK(ran == "run");
    type(ws, "<F6>");
    CHECK(ran == "build");
    CHECK(menuEntry(ws, "Projeto", "BuildGame"));
    CHECK(menuEntry(ws, "Projeto", "BuildGame")->label == "Compilar");
    CHECK_FALSE(menuEntry(ws, "Build", "BuildGame"));

    SUBCASE("invalid batches keep the active bindings") {
        CHECK_FALSE(ws.configureActions({{"Missing", {}}}).ok);
        CHECK_FALSE(ws.configureActions({{"BuildGame", {.keys = "<F5>"}}, {"RunGame", {.keys = "<F5>"}}}).ok);
        ran.clear();
        type(ws, "<F5>");
        CHECK(ran == "run");
    }
    SUBCASE("hiding and clearing; omitted settings restore defaults") {
        REQUIRE(ws.configureActions({{"BuildGame", {.keys = "", .menu = ""}}}).ok);
        CHECK_FALSE(menuEntry(ws, "Build", "BuildGame"));
        CHECK_FALSE(menuEntry(ws, "Projeto", "BuildGame"));
        ran.clear();
        type(ws, "<F5>");
        CHECK(ran.empty());
        REQUIRE(ws.configureActions({}).ok);
        type(ws, "<F5>");
        CHECK(ran == "build");
        CHECK(menuEntry(ws, "Build", "BuildGame"));
    }
    SUBCASE("leader expands when the bindings are applied") {
        ws.input().options().leader = U',';
        REQUIRE(ws.configureActions({{"BuildGame", {.keys = "<leader>b"}}}).ok);
        type(ws, ",b");
        CHECK(ran == "build");
    }
}

TEST_CASE("palette: overrides validate names and need a restart once locked") {
    Workspace ws;
    CHECK_FALSE(ws.configurePalette({{"nope", {1, 2, 3}}}).ok);
    REQUIRE(ws.configurePalette({{"accent", {0xFF, 0x88, 0x77}}}).ok);
    const Palette p = ws.palette(Palette{});
    CHECK(p.accent == Rgb8{0xFF, 0x88, 0x77});
    CHECK(p.text == Palette{}.text);

    ws.lockPalette();
    const auto same = ws.configurePalette({{"accent", {0xFF, 0x88, 0x77}}});
    CHECK(same.ok);
    CHECK(same.message.empty());
    const auto changed = ws.configurePalette({});
    CHECK(changed.ok);
    CHECK(changed.message.find("restart") != std::string::npos);
    CHECK(ws.palette(Palette{}).accent == Rgb8{0xFF, 0x88, 0x77});
}
