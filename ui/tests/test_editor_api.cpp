#include "korin/ui/editor.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("finder: startup, late texture, renamed workspace and recent toggle") {
    Editor ed;
    EditorConfig cfg;
    cfg.layout.pages = {{"Cena", "game", {}}};
    cfg.initialWorkspace = "Cena";
    ed.input().options().leader = U',';
    auto r = ed.start(cfg);
    REQUIRE(r.ok);
    CHECK_FALSE(r.message.empty());
    CHECK_FALSE(ed.start(cfg).ok);
    ed.setGameTexture(1, 800, 600);
    REQUIRE(ed.commands().run("GameView").ok);
    CHECK(ed.workspaceTab() == "Cena");
    ed.gameView().setPlaying(true);
    ed.key({U','}, 1);
    ed.key({U','}, 2);
    REQUIRE(ed.finderOpen());
    CHECK_FALSE(ed.draw(960, 600, 3).overlays.cmds.empty());
    CHECK(ed.processEvent(KeyEvent{U'w'}, 4) == InputTarget::Editor);
    ed.key({key::kEscape}, 5);
    CHECK(ed.workspaceTab() == "Cena");
    ed.key({U','}, 6);
    ed.key({U','}, 7);
    ed.key({key::kEnter}, 8);
    CHECK(ed.workspaceTab() == "Editor");
    ed.key({U','}, 10);
    ed.tick(2000);
    ed.key({key::kEscape}, 2001);
    CHECK_FALSE(ed.finderOpen());
}

TEST_CASE("finder: removed entities cannot activate and clicks cancel") {
    Editor ed;
    int calls = 0;
    std::vector<FinderItem> items{{"1", "Player"}};
    REQUIRE(ed.registerFinder({"entities",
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
    ed.key({key::kEnter}, 1);
    CHECK(calls == 0);
    items.push_back({"2", "World"});
    REQUIRE(ed.openFinder("entities").ok);
    ed.draw(960, 600, 2);
    ed.mouse({MouseEvent::Kind::Down, 1, 1, MouseButton::Left}, 3);
    CHECK_FALSE(ed.finderOpen());
    REQUIRE(ed.openFinder("entities").ok);
    ed.key({key::kEnter}, 4);
    CHECK(calls == 1);
}

TEST_CASE("editor API: letterboxing excludes bars and live texture replacement updates the next frame") {
    Editor ed;
    ed.setGameTexture(7, 1600, 900);
    REQUIRE(ed.commands().run("GameView").ok);
    const auto& frame = ed.draw(1280, 900, 0);
    auto& game = ed.gameView();
    const auto r = game.imageRect();
    REQUIRE_FALSE(r.empty());
    CHECK(r.h == r.w * 900 / 1600);
    CHECK_FALSE(game.toTexture(r.x, r.y - 1));
    REQUIRE(game.toTexture(r.x, r.y));
    CHECK(game.toTexture(r.x, r.y)->x == 0);
    CHECK_FALSE(game.toTexture(r.right(), r.y));
    game.setPlaying(true);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Move, r.x, r.y - 1}, 0) == InputTarget::Editor);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Down, r.x, r.y, MouseButton::Left}, 0) ==
          InputTarget::Game);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Up, 0, 0, MouseButton::Left}, 0) == InputTarget::Game);
    CHECK(ed.processEvent(KeyEvent{U'w'}, 0) == InputTarget::Game);
    CHECK(ed.processEvent(KeyEvent{U':'}, 0) == InputTarget::Editor);
    CHECK(ed.processEvent(KeyEvent{U'w'}, 0) == InputTarget::Editor);
    ed.processEvent(KeyEvent{key::kEscape}, 0);
    ed.setGameTexture(9, 512, 512);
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
    ed.setScale(2);
    CHECK(ed.metrics().scale == 2);
    REQUIRE(ed.commands().run("Editor").ok);
    ed.draw(1280, 900, 2);
    CHECK(game.imageRect().empty());
}

TEST_CASE(
    "editor API: engine selection follows the hierarchy in both directions without rebuilding each frame") {
    Editor ed;
    std::uint64_t selected = 1;
    std::vector<SceneNode> nodes{{1, "World"}, {2, "Player"}};
    int snapshots = 0;
    ed.setScene({[&] {
                     ++snapshots;
                     return nodes;
                 },
                 [&] { return selected; },
                 [&](std::uint64_t id) { selected = id; }});
    REQUIRE(ed.commands().run("Hierarchy").ok);
    ed.draw(900, 600, 0);
    ed.processEvent(KeyEvent{U'j'}, 1);
    ed.processEvent(KeyEvent{key::kEnter}, 2);
    CHECK(selected == 2);
    selected = 1;
    ed.draw(900, 600, 3);
    CHECK(ed.hierarchy().active() == 1);
    CHECK(snapshots == 1);
    nodes[0].name = "Changed";
    ed.sceneChanged();
    CHECK(ed.hierarchy().view().items.front().name == "Changed");
    nodes.erase(nodes.begin());
    ed.sceneChanged();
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
        REQUIRE(e.configureActions({{"BuildGame", {.keys = "<F6>"}}}).ok);
        REQUIRE(e.configurePalette({{"accent", {0xFF, 0x88, 0x77}}}).ok);
        WorkspaceLayout user;
        user.pages = {{"Mundo", "game", {}}};
        return e.configureLayout(user);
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
    CHECK(ed.showWorkspaceTab("Cena").message.find("Cena") != std::string::npos);
    CHECK(ed.configurePalette({}).message.find("restart") != std::string::npos);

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
    REQUIRE(ed.registerFinder({"entities",
                               "Entities",
                               [] { return std::vector<FinderItem>{{"1", "Player"}, {"2", "World"}}; },
                               [&](std::string_view id) {
                                   picked.emplace_back(id);
                                   return CommandResult{};
                               }})
                .ok);
    REQUIRE(ed.start().ok);
    REQUIRE(ed.openFinder("entities").ok);
    ed.draw(960, 600, 1);
    ed.key({U'7', ModAlt}, 2); // no seventh row: stays open
    CHECK(ed.finderOpen());
    ed.key({U'2', ModAlt}, 3);
    CHECK_FALSE(ed.finderOpen());
    CHECK(picked == std::vector<std::string>{"2"});
    REQUIRE(ed.openFinder("entities").ok);
    ed.key({U'2'}, 4); // a plain digit still types into the query
    CHECK(ed.finderOpen());
    CHECK(ed.finder().count() == 0);
}

TEST_CASE("finder: Shift+j / Shift+k move the selection") {
    Editor ed;
    REQUIRE(ed.registerFinder(
                  {"entities",
                   "Entities",
                   [] { return std::vector<FinderItem>{{"1", "Player"}, {"2", "World"}, {"3", "Sun"}}; },
                   [](std::string_view) { return CommandResult{}; }})
                .ok);
    REQUIRE(ed.start().ok);
    REQUIRE(ed.openFinder("entities").ok);
    ed.key({U'J'}, 1);
    CHECK(ed.finder().selectedId() == "2");
    ed.key({U'j', ModShift}, 2);
    CHECK(ed.finder().selectedId() == "3");
    ed.key({U'K'}, 3);
    CHECK(ed.finder().selectedId() == "2");
    ed.key({U'k', ModShift}, 4);
    CHECK(ed.finder().selectedId() == "1");
    CHECK(ed.finder().count() == 3); // nothing was typed into the query
}

TEST_CASE("editor: pointer motion with no visible change asks for no frame") {
    Editor ed;
    REQUIRE(ed.start().ok);
    ed.menuBar().add("Build", {.label = "Build", .command = "Editor"});
    ed.draw(960, 600, 0);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Move, 400, 300}, 1) == InputTarget::Ignored);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Move, 401, 301}, 2) == InputTarget::Ignored);
    // over a menu title: the hover changes, so the UI needs a frame
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Move, 140, 4}, 3) == InputTarget::Editor);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Move, 400, 300}, 4) == InputTarget::Editor);
    CHECK(ed.processEvent(MouseEvent{MouseEvent::Kind::Down, 400, 300, MouseButton::Left}, 5) ==
          InputTarget::Editor);
}

TEST_CASE("editor: two instances in one process keep separate state") {
    kr::ui::Editor a({.name = "a"}), b({.name = "b"}, {}, 2);
    REQUIRE(a.start().ok);
    REQUIRE(b.start().ok);
    CHECK(&a.atlas() != &b.atlas());
    CHECK(a.metrics().scale == 1);
    CHECK(b.metrics().scale == 2);
    a.processEvent(kr::ui::KeyEvent{U':'}, 1);
    CHECK(a.input().mode() == kr::ui::Mode::Command);
    CHECK(b.input().mode() == kr::ui::Mode::Normal);
    a.processEvent(kr::ui::KeyEvent{U'q'}, 2);
    a.processEvent(kr::ui::KeyEvent{kr::ui::key::kEnter}, 3);
    CHECK(a.quit());
    CHECK_FALSE(b.quit());
    const auto& fa = a.draw(800, 600, 4);
    const auto& fb = b.draw(800, 600, 4);
    CHECK(&fa != &fb);
    CHECK_FALSE(fb.windows.cmds.empty());
}
