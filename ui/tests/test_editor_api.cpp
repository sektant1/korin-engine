#include "korin/ui/editor.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("finder: startup, late texture, renamed workspace and recent toggle") {
    Editor ed;
    EditorConfig cfg;
    cfg.layout.pages = {{"Cena", "game", {}}};
    cfg.initial_workspace = "Cena";
    ed.input().options().leader = U',';
    auto r = ed.start(cfg);
    REQUIRE(r.ok);
    CHECK_FALSE(r.message.empty());
    CHECK_FALSE(ed.start(cfg).ok);
    ed.set_game_texture(1, 800, 600);
    REQUIRE(ed.commands().run("GameView").ok);
    CHECK(ed.workspace_tab() == "Cena");
    ed.game_view().set_playing(true);
    ed.key({U','}, 1);
    ed.key({U','}, 2);
    REQUIRE(ed.finder_open());
    CHECK_FALSE(ed.draw(960, 600, 3).overlays.cmds.empty());
    CHECK(ed.process_event(KeyEvent{U'w'}, 4) == InputTarget::editor);
    ed.key({key::escape}, 5);
    CHECK(ed.workspace_tab() == "Cena");
    ed.key({U','}, 6);
    ed.key({U','}, 7);
    ed.key({key::enter}, 8);
    CHECK(ed.workspace_tab() == "Editor");
    ed.key({U','}, 10);
    ed.tick(2000);
    ed.key({key::escape}, 2001);
    CHECK_FALSE(ed.finder_open());
}

TEST_CASE("finder: removed entities cannot activate and clicks cancel") {
    Editor ed;
    int calls = 0;
    std::vector<FinderItem> items{{"1", "Player"}};
    REQUIRE(ed.register_finder({"entities",
                                "Entities",
                                [&] { return items; },
                                [&](auto) {
                                    ++calls;
                                    return CommandResult{};
                                }})
                .ok);
    REQUIRE(ed.start().ok);
    REQUIRE(ed.commands().run("Find entities").ok);
    items.clear();
    ed.key({key::enter}, 1);
    CHECK(calls == 0);
    items.push_back({"2", "World"});
    REQUIRE(ed.open_finder("entities").ok);
    ed.draw(960, 600, 2);
    ed.mouse({MouseEvent::Kind::down, 1, 1, MouseButton::left}, 3);
    CHECK_FALSE(ed.finder_open());
    REQUIRE(ed.open_finder("entities").ok);
    ed.key({key::enter}, 4);
    CHECK(calls == 1);
}

TEST_CASE("editor API: letterboxing excludes bars and live texture replacement updates the next frame") {
    Editor ed;
    ed.set_game_texture(7, 1600, 900);
    REQUIRE(ed.commands().run("GameView").ok);
    const auto& frame = ed.draw(1280, 900, 0);
    auto& game = ed.game_view();
    const auto r = game.image_rect();
    REQUIRE_FALSE(r.empty());
    CHECK(r.h == r.w * 900 / 1600);
    CHECK_FALSE(game.to_texture(r.x, r.y - 1));
    REQUIRE(game.to_texture(r.x, r.y));
    CHECK(game.to_texture(r.x, r.y)->x == 0);
    CHECK_FALSE(game.to_texture(r.right(), r.y));
    game.set_playing(true);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::move, r.x, r.y - 1}, 0) == InputTarget::editor);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::down, r.x, r.y, MouseButton::left}, 0) ==
          InputTarget::game);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::up, 0, 0, MouseButton::left}, 0) ==
          InputTarget::game);
    CHECK(ed.process_event(KeyEvent{U'w'}, 0) == InputTarget::game);
    CHECK(ed.process_event(KeyEvent{U':'}, 0) == InputTarget::editor);
    CHECK(ed.process_event(KeyEvent{U'w'}, 0) == InputTarget::editor);
    ed.process_event(KeyEvent{key::escape}, 0);
    ed.set_game_texture(9, 512, 512);
    ed.draw(1280, 900, 1);
    int images = 0;
    for (const auto& cmd : frame.windows.cmds) {
        if (auto* image = std::get_if<ImageCmd>(&cmd)) {
            ++images;
            CHECK(image->texture == 9);
            CHECK(image->rect.w == image->rect.h);
        }
    }
    CHECK(images == 1);
    ed.set_scale(2);
    CHECK(ed.metrics().scale == 2);
    REQUIRE(ed.commands().run("Editor").ok);
    ed.draw(1280, 900, 2);
    CHECK(game.image_rect().empty());
}

TEST_CASE(
    "editor API: engine selection follows the hierarchy in both directions without rebuilding each frame") {
    Editor ed;
    std::uint64_t selected = 1;
    std::vector<SceneNode> nodes{{1, "World"}, {2, "Player"}};
    int snapshots = 0;
    ed.set_scene({[&] {
                      ++snapshots;
                      return nodes;
                  },
                  [&] { return selected; },
                  [&](std::uint64_t id) { selected = id; }});
    REQUIRE(ed.commands().run("Hierarchy").ok);
    ed.draw(900, 600, 0);
    ed.process_event(KeyEvent{U'j'}, 1);
    ed.process_event(KeyEvent{key::enter}, 2);
    CHECK(selected == 2);
    selected = 1;
    ed.draw(900, 600, 3);
    CHECK(ed.hierarchy().active() == 1);
    CHECK(snapshots == 1);
    nodes[0].name = "Changed";
    ed.scene_changed();
    CHECK(ed.hierarchy().view().items.front().name == "Changed");
    nodes.erase(nodes.begin());
    ed.scene_changed();
    CHECK(selected == 0);
    CHECK(ed.hierarchy().active() == 0);
}

TEST_CASE("editor start: actions first, then user settings, then palette, text and layout") {
    Editor ed;
    EditorConfig cfg;
    int builds = 0;
    cfg.actions = {{.name = "BuildGame",
                    .label = "Build game",
                    .menu = "Build",
                    .keys = "<F5>",
                    .run = [&](const CommandArgs&) {
                        ++builds;
                        return CommandResult{};
                    }}};
    cfg.layout.pages = {{"Cena", "game", {}}};
    Palette seen{};
    cfg.setup = [&](Editor& e) {
        // what a settings script does: it sees the actions and may replace the layout
        REQUIRE(e.configure_actions({{"BuildGame", {.keys = "<F6>"}}}).ok);
        REQUIRE(e.configure_palette({{"accent", {0xFF, 0x88, 0x77}}}).ok);
        WorkspaceLayout user;
        user.pages = {{"Mundo", "game", {}}};
        return e.configure_layout(user);
    };
    cfg.text = [&](const Palette& p) -> std::unique_ptr<TextBackend> {
        seen = p;
        return nullptr;
    };
    REQUIRE(ed.start(cfg).ok);
    CHECK(seen.accent == Rgb8{0xFF, 0x88, 0x77});
    CHECK(ed.theme().palette.accent == Rgb8{0xFF, 0x88, 0x77});
    ed.key({key::f(6)}, 1);
    CHECK(builds == 1);
    CHECK(ed.show_workspace_tab("Cena").message.find("Cena") != std::string::npos);
    CHECK(ed.configure_palette({}).message.find("restart") != std::string::npos);

    SUBCASE("a bad action fails start before anything is published") {
        Editor other;
        EditorConfig bad;
        bad.actions = {{.name = "lower", .run = [](const CommandArgs&) { return CommandResult{}; }}};
        CHECK_FALSE(other.start(bad).ok);
        CHECK(other.start().ok);
    }
}

TEST_CASE("finder: Alt+number confirms that row once") {
    Editor ed;
    std::vector<std::string> picked;
    REQUIRE(ed.register_finder({"entities",
                                "Entities",
                                [] { return std::vector<FinderItem>{{"1", "Player"}, {"2", "World"}}; },
                                [&](std::string_view id) {
                                    picked.emplace_back(id);
                                    return CommandResult{};
                                }})
                .ok);
    REQUIRE(ed.start().ok);
    REQUIRE(ed.open_finder("entities").ok);
    ed.draw(960, 600, 1);
    ed.key({U'7', mod_alt}, 2); // no seventh row: stays open
    CHECK(ed.finder_open());
    ed.key({U'2', mod_alt}, 3);
    CHECK_FALSE(ed.finder_open());
    CHECK(picked == std::vector<std::string>{"2"});
    REQUIRE(ed.open_finder("entities").ok);
    ed.key({U'2'}, 4); // a plain digit still types into the query
    CHECK(ed.finder_open());
    CHECK(ed.finder().count() == 0);
}

TEST_CASE("finder: Shift+j / Shift+k move the selection") {
    Editor ed;
    REQUIRE(ed.register_finder(
                  {"entities",
                   "Entities",
                   [] { return std::vector<FinderItem>{{"1", "Player"}, {"2", "World"}, {"3", "Sun"}}; },
                   [](std::string_view) { return CommandResult{}; }})
                .ok);
    REQUIRE(ed.start().ok);
    REQUIRE(ed.open_finder("entities").ok);
    ed.key({U'J'}, 1);
    CHECK(ed.finder().selected_id() == "2");
    ed.key({U'j', mod_shift}, 2);
    CHECK(ed.finder().selected_id() == "3");
    ed.key({U'K'}, 3);
    CHECK(ed.finder().selected_id() == "2");
    ed.key({U'k', mod_shift}, 4);
    CHECK(ed.finder().selected_id() == "1");
    CHECK(ed.finder().count() == 3); // nothing was typed into the query
}

TEST_CASE("editor: pointer motion with no visible change asks for no frame") {
    Editor ed;
    REQUIRE(ed.start().ok);
    ed.menu_bar().add("Build", {.label = "Build", .command = "Editor"});
    ed.draw(960, 600, 0);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::move, 400, 300}, 1) == InputTarget::ignored);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::move, 401, 301}, 2) == InputTarget::ignored);
    // over a menu title: the hover changes, so the UI needs a frame
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::move, 140, 4}, 3) == InputTarget::editor);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::move, 400, 300}, 4) == InputTarget::editor);
    CHECK(ed.process_event(MouseEvent{MouseEvent::Kind::down, 400, 300, MouseButton::left}, 5) ==
          InputTarget::editor);
}

TEST_CASE("editor: two instances in one process keep separate state") {
    kr::ui::Editor a({.name = "a"}), b({.name = "b"}, {}, 2);
    REQUIRE(a.start().ok);
    REQUIRE(b.start().ok);
    CHECK(&a.atlas() != &b.atlas());
    CHECK(a.metrics().scale == 1);
    CHECK(b.metrics().scale == 2);
    a.process_event(kr::ui::KeyEvent{U':'}, 1);
    CHECK(a.input().mode() == kr::ui::Mode::command);
    CHECK(b.input().mode() == kr::ui::Mode::normal);
    a.process_event(kr::ui::KeyEvent{U'q'}, 2);
    a.process_event(kr::ui::KeyEvent{kr::ui::key::enter}, 3);
    CHECK(a.quit());
    CHECK_FALSE(b.quit());
    const auto& fa = a.draw(800, 600, 4);
    const auto& fb = b.draw(800, 600, 4);
    CHECK(&fa != &fb);
    CHECK_FALSE(fb.windows.cmds.empty());
}
