#include "korin/ui/hierarchy.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>
#include <cstdio>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace kr::ui;

namespace {

// In-memory text: every printable key in Insert mode marks the document modified.
class FakeText final : public TextBuffer {
  public:
    explicit FakeText(std::int64_t document) { m_state.document = document; }

    const TextState& state() const override { return m_state; }

    CommandResult key(const KeyEvent& ev) override {
        if (m_state.mode == Mode::Insert && ev.key == key::kEscape) {
            m_state.mode = Mode::Normal;
        } else if (m_state.mode == Mode::Normal && ev.key == U'i') {
            m_state.mode = Mode::Insert;
        } else if (m_state.mode == Mode::Insert) {
            m_state.modified = true;
        }
        return {};
    }

    CommandResult resize(int cols, int rows) override {
        m_state.grid.cols = cols;
        m_state.grid.rows = rows;
        return {};
    }

    CommandResult edit(std::string_view path, bool) override {
        m_state.path = std::string(path);
        return {};
    }

    CommandResult write(std::string_view, bool) override {
        m_state.modified = false;
        return {};
    }

    CommandResult command(std::string_view line) override {
        commands.emplace_back(line);
        return {};
    }

    std::vector<std::string> commands;

  private:
    TextState m_state;
};

class FakeBackend final : public TextBackend {
  public:
    std::shared_ptr<TextBuffer> createView() override {
        auto v = std::make_shared<FakeText>(++m_documents);
        views.push_back(v);
        return v;
    }

    std::shared_ptr<TextBuffer> splitView(const TextBuffer& source) override {
        auto v = std::make_shared<FakeText>(source.state().document);
        views.push_back(v);
        return v;
    }

    CommandResult focus(TextBuffer&) override { return {}; }

    CommandResult close(TextBuffer& view, bool force) override {
        if (!force && view.state().modified) {
            return {false, "E37: No write since last change"};
        }
        ++closed;
        return {};
    }

    bool poll() override { return false; }

    const TextPrompt& prompt() const override { return m_prompt; }

    const TextPopup& popup() const override { return m_popup; }

    const CommandResult& message() const override { return m_message; }

    bool alive() const override { return true; }

    std::vector<std::shared_ptr<FakeText>> views;
    int closed = 0;

  private:
    std::int64_t m_documents = 0;
    TextPrompt m_prompt;
    TextPopup m_popup;
    CommandResult m_message;
};

// A host panel: records what reaches it.
class GameView final : public Buffer {
  public:
    std::string title() const override { return "game"; }

    void draw(Canvas& c, Rect px, bool focused) override {
        lastPx = px;
        wasFocused = focused;
        c.fill(px, Token::Editor);
    }

    bool key(const KeyEvent& ev) override {
        if (ev.key != U'p') {
            return false;
        }
        playing = !playing;
        return true;
    }

    StatusLine status() const override {
        StatusLine s;
        s.name = playing ? "[game] playing" : "[game] paused";
        return s;
    }

    std::vector<HelpKey> help() const override { return {{"p", "play / pause"}}; }

    bool passthrough() const override { return playing; }

    std::string type() const override { return "game"; }

    std::string save() const override { return playing ? "playing" : "paused"; }

    Rect lastPx;
    bool wasFocused = false;
    bool playing = false;
};

struct Frame {
    Theme theme;
    CellMetrics m = makeCellMetrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;

    void draw(Workspace& ws) {
        dl.clear();
        Canvas c(theme, m, dl);
        ws.frame(c, 1280, 600);
    }
};

TEST_CASE("workspace layout: declarations preserve tab order, widths and live pages") {
    Workspace ws;
    Frame frame;
    ws.registerSidebarTab("hierarchy", [](auto) { return std::make_shared<Hierarchy>(); });
    ws.registerBuffer("game", [](auto) { return std::make_shared<GameView>(); });
    CHECK_FALSE(ws.configureLayout({{"explorer", "missing"}, "missing", 21, {}}).ok);
    CHECK(ws.files() == nullptr);
    WorkspaceLayout spec{{"hierarchy", "explorer"},
                         "hierarchy",
                         21,
                         {{"Preview", "game", "game", 25}, {"Missing", "game", "unavailable"}}};
    REQUIRE(ws.configureLayout(spec).ok);
    REQUIRE(ws.configureLayout(spec).ok);
    frame.draw(ws);
    REQUIRE(ws.views().size() == 2);
    const auto side = ws.views().front();
    CHECK(side.cells.cols == 21);
    CHECK(ws.buffer(side.id)->type() == "hierarchy");
    ws.mouse({MouseEvent::Kind::Down, side.px.right() - 2, side.px.y + 1, MouseButton::Left}, 0);
    CHECK(ws.buffer(side.id)->type() != "hierarchy");
    CHECK_FALSE(ws.showWorkspaceTab("Missing").ok);
    CHECK(ws.workspaceTab() == "Editor");
    REQUIRE(ws.showWorkspaceTab("Preview").ok);
    frame.draw(ws);
    CHECK(ws.views().back().cells.cols == 25);
    spec.pages.front().rightWidth = 17;
    CHECK_FALSE(ws.configureLayout(spec).ok);
    CHECK(ws.workspaceTab() == "Preview");
    REQUIRE(ws.showWorkspaceTab("Editor").ok);
    frame.draw(ws);
    CHECK(ws.views().front().cells.cols == 21);
}

TEST_CASE("navigation: routes, rollback and incremental file search") {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("vk-nav-" + std::to_string(getpid()));
    fs::create_directories(root / "build");
    std::ofstream(root / "build" / "ignored");
    std::ofstream(root / "world.SCENE");
    for (int i = 0; i < 700; ++i) {
        std::ofstream(root / std::to_string(i));
    }
    Workspace ws;
    ws.registerBuffer("game", [](auto) { return std::make_shared<GameView>(); });
    ws.registerWorkspaceTab("Cena", "game");
    ws.registerWorkspaceTab("Broken", "absent");
    fs::path opened;
    ResourceRoute route{".scene", "Cena", [&](const fs::path& path) {
                            if (path.filename() == "bad.scene") {
                                return CommandResult{false, "invalid"};
                            }
                            opened = path;
                            return CommandResult{};
                        }};
    CHECK_FALSE(ws.configureNavigation(root, {route, route}).ok);
    REQUIRE(ws.configureNavigation(root, {route, {".bad", "Broken", route.open}}).ok);
    REQUIRE(ws.commands().run("Open world.SCENE").ok);
    CHECK(opened == root / "world.SCENE");
    CHECK_FALSE(ws.openResource("bad.scene").ok);
    CHECK_FALSE(ws.openResource("oops.bad").ok);
    CHECK_FALSE(ws.openResource("text.cpp").ok);
    CHECK(ws.workspaceTab() == "Cena");
    REQUIRE(ws.commands().run("Back").ok);
    CHECK(ws.workspaceTab() == "Editor");
    REQUIRE(ws.commands().run("Forward").ok);
    CHECK(ws.workspaceTab() == "Cena");
    REQUIRE(ws.openFinder("files").ok);
    ws.tick(1);
    CHECK(ws.finder().count() <= 512); // bounded per tick
    for (std::int64_t t = 2; t < 50; ++t) {
        ws.tick(t);
    }
    CHECK(ws.finder().count() == 701);
    // a second open lists the cached files at once, then refreshes without duplicates
    ws.key({key::kEscape}, 50);
    std::ofstream(root / "new.txt");
    REQUIRE(ws.openFinder("files").ok);
    ws.tick(51); // the cached listing arrives on the first tick, before the rescan
    CHECK(ws.finder().count() == 701);
    for (std::int64_t t = 52; t < 100; ++t) {
        ws.tick(t);
    }
    CHECK(ws.finder().count() == 702);
    fs::remove_all(root);
}

bool type(Workspace& ws, std::string_view keys) {
    bool all = true;
    for (const auto& k : parseKeys(keys)) {
        all = ws.key(k, 0) && all;
    }
    ws.tick(0);
    return all;
}

} // namespace

TEST_CASE("workspace: window commands work with no text backend") {
    Workspace ws;
    Frame f;
    f.draw(ws);
    CHECK(ws.windowCount() == 1);
    CHECK_FALSE(ws.currentText());
    REQUIRE(ws.input().execute("vsplit").ok);
    CHECK(ws.windowCount() == 2);
    const WindowId right = ws.focusedWindow();
    type(ws, "<C-w>w");
    CHECK(ws.focusedWindow() != right);
    type(ws, "<C-w>p");
    CHECK(ws.focusedWindow() == right);
    REQUIRE(ws.input().execute("q").ok);
    CHECK(ws.windowCount() == 1);
    CHECK_FALSE(ws.quit());
    REQUIRE(ws.input().execute("q").ok);
    CHECK(ws.quit());
}

TEST_CASE("workspace: text windows come from the backend and guard unsaved changes") {
    Workspace ws;
    auto owned = std::make_unique<FakeBackend>();
    FakeBackend& backend = *owned;
    ws.attachText(std::move(owned));
    REQUIRE(ws.currentText());
    CHECK(backend.views.size() == 1);

    REQUIRE(ws.input().execute("vsp").ok); // a second view on the same document
    CHECK(backend.views.size() == 2);
    CHECK(backend.views[0]->state().document == backend.views[1]->state().document);
    REQUIRE(ws.input().execute("enew").ok);
    CHECK(backend.views[1]->commands == std::vector<std::string>{"enew"});

    type(ws, "ix<Esc>");
    CHECK(ws.currentText()->state().modified);
    CHECK_FALSE(ws.requestQuit().ok);
    CHECK_FALSE(ws.quit());

    Frame f;
    f.draw(ws); // the views get their window's size
    CHECK(backend.views[0]->state().grid.cols > 0);
    CHECK(backend.views[1]->state().grid.rows > 0);
    REQUIRE(ws.input().execute("w").ok);
    CHECK(ws.requestQuit().ok);
}

TEST_CASE("workspace: a host buffer draws in its window, takes keys and shows in the popups") {
    Workspace ws;
    auto game = std::make_shared<GameView>();
    REQUIRE(ws.open(game).ok);
    CHECK(ws.windowCount() == 2);
    CHECK(ws.buffer(ws.focusedWindow()) == game.get());
    CHECK_FALSE(ws.currentText());

    Frame f;
    f.draw(ws);
    const auto& views = ws.views();
    const auto it = std::find_if(
        views.begin(), views.end(), [&](const WindowView& v) { return v.id == ws.focusedWindow(); });
    REQUIRE(it != views.end());
    CHECK(game->lastPx == it->px);
    CHECK(game->wasFocused);

    CHECK(type(ws, "p"));
    CHECK(game->playing);
    type(ws, "p");

    // Mappings still reach the workspace from the buffer's window.
    type(ws, "<C-w>p");
    CHECK(ws.buffer(ws.focusedWindow()) == nullptr);
    f.draw(ws);
    CHECK_FALSE(game->wasFocused);

    ws.openKeyHelp();
    bool listed = false;
    for (const auto& e : ws.keyHelp().entries) {
        listed = listed || (e.keys == "p" && e.desc == "game: play / pause");
    }
    CHECK(listed);
}

TEST_CASE("workspace: a passthrough buffer hands unmapped keys and the mouse back to the host") {
    Workspace ws;
    auto game = std::make_shared<GameView>();
    REQUIRE(ws.open(game).ok);
    Frame f;
    f.draw(ws);
    CHECK(type(ws, "w")); // paused: the workspace keeps every key
    type(ws, "p");
    REQUIRE(game->passthrough());

    CHECK_FALSE(ws.key(KeyEvent{U'w'}, 0)); // a game key
    CHECK_FALSE(ws.key(KeyEvent{key::kUp}, 0));
    CHECK(ws.key(KeyEvent{U'p'}, 0)); // the buffer's own key
    type(ws, "p");                    // playing again

    const WindowRect* w = ws.layout().find(ws.focusedWindow());
    REQUIRE(w);
    const auto& views = ws.views();
    const auto it = std::find_if(
        views.begin(), views.end(), [&](const WindowView& v) { return v.id == ws.focusedWindow(); });
    REQUIRE(it != views.end());
    const int x = it->px.x + it->px.w / 2, y = it->px.y + it->px.h / 2;
    CHECK_FALSE(ws.mouse({MouseEvent::Kind::Down, x, y, MouseButton::Left, 0, 0}, 0));
    CHECK_FALSE(ws.mouse({MouseEvent::Kind::Up, x, y, MouseButton::Left, 0, 0}, 0));

    // `:` and window keys still belong to the UI.
    CHECK(ws.key(KeyEvent{U':'}, 0));
    CHECK(ws.input().mode() == Mode::Command);
    type(ws, "<Esc>");
    const WindowId gameWindow = ws.focusedWindow();
    CHECK(type(ws, "<C-w>p"));
    CHECK(ws.focusedWindow() != gameWindow);
}

TEST_CASE("workspace: :ReloadConfig runs the host's loader once the key is done") {
    Workspace ws;
    CHECK_FALSE(ws.input().execute("ReloadConfig").ok); // no loader yet
    int loads = 0;
    ws.setConfigLoader([&] {
        ++loads;
        return CommandResult{};
    });
    ws.reloadConfig();
    CHECK(loads == 1);
    type(ws, ":ReloadConfig<CR>");
    CHECK(loads == 2);
}

TEST_CASE("workspace: host commands and menus sit next to the built-in ones") {
    Workspace ws({.name = "my-engine", .tagline = "editor"});
    int builds = 0;
    ws.commands().add("BuildGame",
                      [&](const CommandArgs&) {
                          ++builds;
                          return CommandResult{};
                      },
                      {.help = "build"});
    ws.menuBar().add("Build", {.label = "Build game", .command = "BuildGame"});
    CHECK(ws.menuBar().name == "my-engine");
    REQUIRE(ws.input().execute("Menu Build>Build game").ok);
    CHECK(builds == 1);
}

TEST_CASE("workspace: a saved layout brings back windows, sizes, text paths and host buffers") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("korin_ui_layout_" + std::to_string(::getpid()));
    fs::create_directories(dir);

    std::string saved;
    std::vector<CellRect> rects;
    {
        Workspace ws;
        ws.attachText(std::make_unique<FakeBackend>());
        REQUIRE(ws.currentText()->edit("scripts/player.lua").ok);
        REQUIRE(ws.explore(dir.string(), false).ok);
        auto game = std::make_shared<GameView>();
        game->playing = true;
        REQUIRE(ws.open(game).ok);
        REQUIRE(ws.input().execute("resize 10").ok);
        Frame f;
        f.draw(ws);
        saved = ws.saveLayout();
        for (const auto& w : ws.layout().windows) {
            rects.push_back(w.rect);
        }
    }
    CHECK(saved.starts_with("korin-ui-layout 1\n"));
    CHECK(saved.find("text 1 scripts/player.lua") != std::string::npos);
    CHECK(saved.find("buffer") != std::string::npos);
    CHECK(saved.find("game playing") != std::string::npos);

    Workspace ws;
    auto owned = std::make_unique<FakeBackend>();
    FakeBackend& backend = *owned;
    ws.attachText(std::move(owned));
    std::string restoredState;
    ws.registerBuffer("game", [&](std::string_view state) {
        restoredState = std::string(state);
        auto g = std::make_shared<GameView>();
        g->playing = state == "playing";
        return g;
    });
    const auto r = ws.loadLayout(saved);
    REQUIRE_MESSAGE(r.ok, r.message);
    CHECK(restoredState == "playing");
    CHECK(ws.windowCount() == 3);
    REQUIRE(ws.buffer(ws.focusedWindow()));
    CHECK(ws.buffer(ws.focusedWindow())->title() == "game"); // focus comes back too
    REQUIRE(ws.files());
    CHECK(ws.files()->root() == dir.lexically_normal());
    bool player = false;
    for (const auto& v : backend.views) {
        player = player || v->state().path == "scripts/player.lua";
    }
    CHECK(player);
    Frame f;
    f.draw(ws);
    std::vector<CellRect> back;
    for (const auto& w : ws.layout().windows) {
        back.push_back(w.rect);
    }
    CHECK(back == rects);
    CHECK(ws.saveLayout() == saved);

    // Through the commands and a real file.
    const std::string file = (dir / "my.layout").string();
    REQUIRE(ws.input().execute("SaveLayout " + file).ok);
    REQUIRE(ws.input().execute("only!").ok);
    CHECK(ws.windowCount() == 2); // the explorer stays
    REQUIRE(ws.input().execute("LoadLayout " + file).ok);
    CHECK(ws.windowCount() == 3);
    fs::remove_all(dir);
}

TEST_CASE("workspace: loading a layout guards unsaved text and reports what it could not restore") {
    Workspace ws;
    ws.attachText(std::make_unique<FakeBackend>());
    const std::string layout = "korin-ui-layout 1\ntext 1 a.lua\nbuffer 2 inspector selected=4\ntree\nsplit "
                               "v 0.5 0\nwindow 2\nwindow 1\n";
    type(ws, "ix<Esc>");
    const auto refused = ws.loadLayout(layout);
    CHECK_FALSE(refused.ok);
    CHECK(refused.message.starts_with("E37"));
    CHECK(ws.windowCount() == 1);

    const auto partial = ws.loadLayout(layout, /*force=*/true);
    CHECK_FALSE(partial.ok);
    CHECK(partial.message.find("no buffer type \"inspector\"") != std::string::npos);
    CHECK(ws.windowCount() == 2);
    CHECK(ws.text(2)); // an empty text window instead

    CHECK_FALSE(ws.loadLayout("not a layout").ok);
    CHECK_FALSE(ws.loadLayout("korin-ui-layout 1\ntext 1 a\n").ok); // no tree
    CHECK_FALSE(ws.loadLayout("korin-ui-layout 1\ntree\nsplit v 0.5 0\nwindow 1\n").ok);
    CHECK(ws.windowCount() == 2); // bad files change nothing
}

TEST_CASE("navigation: Ctrl+v / Ctrl+x in Files open the file in a split") {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("vk-split-" + std::to_string(getpid()));
    fs::create_directories(root / "src");
    std::ofstream(root / "src" / "player.cpp");
    Workspace ws;
    ws.attachText(std::make_unique<FakeBackend>());
    REQUIRE(ws.configureNavigation(root).ok);
    const auto windows = ws.windowCount();
    REQUIRE(ws.openFinder("files").ok);
    ws.tick(1);
    REQUIRE(ws.finder().count() == 1);
    ws.key({U'v', ModCtrl}, 2);
    CHECK_FALSE(ws.finderOpen());
    CHECK(ws.windowCount() == windows + 1);
    REQUIRE(ws.currentText());
    CHECK(ws.currentText()->state().path == (root / "src" / "player.cpp").string());
    REQUIRE(ws.openFinder("files").ok);
    ws.tick(3);
    ws.key({U'x', ModCtrl}, 4);
    CHECK(ws.windowCount() == windows + 2);
    fs::remove_all(root);
}

TEST_CASE("workspace settings: text options reach every text view; skip and sidebar apply") {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("vk-settings-ws-" + std::to_string(getpid()));
    fs::create_directories(root / "src");
    fs::create_directories(root / "assets");
    std::ofstream(root / "src" / "a.cpp");
    std::ofstream(root / "assets" / "b.png");
    Workspace ws;
    auto backend = std::make_unique<FakeBackend>();
    auto* fake = backend.get();
    ws.attachText(std::move(backend));
    REQUIRE(ws.configureNavigation(root).ok);
    REQUIRE(ws.input().execute("vsplit").ok);
    REQUIRE(fake->views.size() >= 2);
    REQUIRE(ws.settings().set("Text.relativenumber", true).ok);
    for (const auto& v : fake->views) {
        CHECK(std::find(v->commands.begin(), v->commands.end(), "set relativenumber") != v->commands.end());
    }

    REQUIRE(ws.settings().set("Finder.skip", std::string("assets")).ok);
    REQUIRE(ws.openFinder("files").ok);
    ws.tick(1);
    CHECK(ws.finder().count() == 1);
    ws.key({key::kEscape, ModNone}, 2);

    Frame frame;
    REQUIRE(ws.configureLayout({{"explorer"}, "explorer", 21, {}}).ok);
    CHECK(ws.settings().value("Editor.sidebar_width") == SettingValue{21});
    REQUIRE(ws.settings().set("Editor.sidebar_width", 40).ok);
    frame.draw(ws);
    CHECK(ws.views().front().cells.cols == 40);
    fs::remove_all(root);
}

TEST_CASE("workspace: numeric command arguments parse without exceptions") {
    Workspace ws;
    Frame f;
    f.draw(ws);
    REQUIRE(ws.input().execute("vsplit").ok);
    f.draw(ws);
    CHECK(ws.input().execute("vertical resize 20").ok);
    CHECK(ws.input().execute("vertical resize +3").ok);
    CHECK(ws.input().execute("vertical resize -2").ok);
    const auto bad = ws.input().execute("vertical resize 2x");
    CHECK_FALSE(bad.ok);
    CHECK(bad.message == "E475: Invalid argument: 2x");
    CHECK(ws.input().execute("set timeoutlen=250").ok);
    CHECK(ws.input().options().timeoutMs == 250);
    const auto nan = ws.input().execute("set timeoutlen=soon");
    CHECK_FALSE(nan.ok);
    CHECK(nan.message == "E521: Number required");
    CHECK(ws.input().options().timeoutMs == 250);
}

TEST_CASE("workspace: :help lists every command with its help in one column") {
    Workspace ws;
    REQUIRE(ws.input().execute("help").ok);
    CHECK(ws.input().consoleOpen());
    const auto& log = ws.input().consoleLog();
    REQUIRE(log.size() > 2);
    std::size_t column = std::string::npos;
    for (std::size_t i = 0; i + 1 < log.size(); ++i) {
        const auto& text = log[i].text;
        REQUIRE(text.starts_with(":"));
        const auto gap = text.find("  ");
        REQUIRE(gap != std::string::npos);
        const auto help = text.find_first_not_of(' ', gap);
        if (column == std::string::npos) {
            column = help;
        }
        CHECK(help == column); // every help starts in the same column
    }
    CHECK(log.back().text.find("commands") != std::string::npos); // the count, then where to go next
}

TEST_CASE("explorer: an empty folder says so") {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("korin-ui-empty-" + std::to_string(getpid()));
    fs::create_directories(root);
    Workspace ws;
    REQUIRE(ws.configureNavigation(root).ok);
    REQUIRE(ws.configureLayout({{"explorer"}, "explorer", 21, {}}).ok);
    Frame frame;
    frame.draw(ws);
    bool said = false;
    for (const auto& cmd : frame.dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            said |= t->utf8 == "(empty folder)" && t->color == Token::Muted;
        }
    }
    CHECK(said);
    fs::remove_all(root);
}
