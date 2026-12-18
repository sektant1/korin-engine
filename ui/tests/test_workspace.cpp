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
    explicit FakeText(std::int64_t document) { state_.document = document; }

    const TextState& state() const override { return state_; }

    CommandResult key(const KeyEvent& ev) override {
        if (state_.mode == Mode::insert && ev.key == key::escape) {
            state_.mode = Mode::normal;
        } else if (state_.mode == Mode::normal && ev.key == U'i') {
            state_.mode = Mode::insert;
        } else if (state_.mode == Mode::insert) {
            state_.modified = true;
        }
        return {};
    }

    CommandResult resize(int cols, int rows) override {
        state_.grid.cols = cols;
        state_.grid.rows = rows;
        return {};
    }

    CommandResult edit(std::string_view path, bool) override {
        state_.path = std::string(path);
        return {};
    }

    CommandResult write(std::string_view, bool) override {
        state_.modified = false;
        return {};
    }

    CommandResult command(std::string_view line) override {
        commands.emplace_back(line);
        return {};
    }

    std::vector<std::string> commands;

  private:
    TextState state_;
};

class FakeBackend final : public TextBackend {
  public:
    std::shared_ptr<TextBuffer> create_view() override {
        auto v = std::make_shared<FakeText>(++documents_);
        views.push_back(v);
        return v;
    }

    std::shared_ptr<TextBuffer> split_view(const TextBuffer& source) override {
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

    const TextPrompt& prompt() const override { return prompt_; }

    const TextPopup& popup() const override { return popup_; }

    const CommandResult& message() const override { return message_; }

    bool alive() const override { return true; }

    std::vector<std::shared_ptr<FakeText>> views;
    int closed = 0;

  private:
    std::int64_t documents_ = 0;
    TextPrompt prompt_;
    TextPopup popup_;
    CommandResult message_;
};

// A host panel: records what reaches it.
class GameView final : public Buffer {
  public:
    std::string title() const override { return "game"; }

    void draw(Canvas& c, Rect px, bool focused) override {
        last_px = px;
        was_focused = focused;
        c.fill(px, Token::editor);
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

    Rect last_px;
    bool was_focused = false;
    bool playing = false;
};

struct Frame {
    Theme theme;
    CellMetrics m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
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
    ws.register_sidebar_tab("hierarchy", [](auto) { return std::make_shared<Hierarchy>(); });
    ws.register_buffer("game", [](auto) { return std::make_shared<GameView>(); });
    CHECK_FALSE(ws.configure_layout({{"explorer", "missing"}, "missing", 21, {}}).ok);
    CHECK(ws.files() == nullptr);
    WorkspaceLayout spec{{"hierarchy", "explorer"},
                         "hierarchy",
                         21,
                         {{"Preview", "game", "game", 25}, {"Missing", "game", "unavailable"}}};
    REQUIRE(ws.configure_layout(spec).ok);
    REQUIRE(ws.configure_layout(spec).ok);
    frame.draw(ws);
    REQUIRE(ws.views().size() == 2);
    const auto side = ws.views().front();
    CHECK(side.cells.cols == 21);
    CHECK(ws.buffer(side.id)->type() == "hierarchy");
    ws.mouse({MouseEvent::Kind::down, side.px.right() - 2, side.px.y + 1, MouseButton::left}, 0);
    CHECK(ws.buffer(side.id)->type() != "hierarchy");
    CHECK_FALSE(ws.show_workspace_tab("Missing").ok);
    CHECK(ws.workspace_tab() == "Editor");
    REQUIRE(ws.show_workspace_tab("Preview").ok);
    frame.draw(ws);
    CHECK(ws.views().back().cells.cols == 25);
    spec.pages.front().right_width = 17;
    CHECK_FALSE(ws.configure_layout(spec).ok);
    CHECK(ws.workspace_tab() == "Preview");
    REQUIRE(ws.show_workspace_tab("Editor").ok);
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
    ws.register_buffer("game", [](auto) { return std::make_shared<GameView>(); });
    ws.register_workspace_tab("Cena", "game");
    ws.register_workspace_tab("Broken", "absent");
    fs::path opened;
    ResourceRoute route{".scene", "Cena", [&](const fs::path& path) {
                            if (path.filename() == "bad.scene") {
                                return CommandResult{false, "invalid"};
                            }
                            opened = path;
                            return CommandResult{};
                        }};
    CHECK_FALSE(ws.configure_navigation(root, {route, route}).ok);
    REQUIRE(ws.configure_navigation(root, {route, {".bad", "Broken", route.open}}).ok);
    REQUIRE(ws.commands().run("Open world.SCENE").ok);
    CHECK(opened == root / "world.SCENE");
    CHECK_FALSE(ws.open_resource("bad.scene").ok);
    CHECK_FALSE(ws.open_resource("oops.bad").ok);
    CHECK_FALSE(ws.open_resource("text.cpp").ok);
    CHECK(ws.workspace_tab() == "Cena");
    REQUIRE(ws.commands().run("Back").ok);
    CHECK(ws.workspace_tab() == "Editor");
    REQUIRE(ws.commands().run("Forward").ok);
    CHECK(ws.workspace_tab() == "Cena");
    REQUIRE(ws.open_finder("files").ok);
    ws.tick(1);
    CHECK(ws.finder().count() <= 512); // bounded per tick
    for (std::int64_t t = 2; t < 50; ++t) {
        ws.tick(t);
    }
    CHECK(ws.finder().count() == 701);
    // a second open lists the cached files at once, then refreshes without duplicates
    ws.key({key::escape}, 50);
    std::ofstream(root / "new.txt");
    REQUIRE(ws.open_finder("files").ok);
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
    for (const auto& k : parse_keys(keys)) {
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
    CHECK(ws.window_count() == 1);
    CHECK_FALSE(ws.current_text());
    REQUIRE(ws.input().execute("vsplit").ok);
    CHECK(ws.window_count() == 2);
    const WindowId right = ws.focused_window();
    type(ws, "<C-w>w");
    CHECK(ws.focused_window() != right);
    type(ws, "<C-w>p");
    CHECK(ws.focused_window() == right);
    REQUIRE(ws.input().execute("q").ok);
    CHECK(ws.window_count() == 1);
    CHECK_FALSE(ws.quit());
    REQUIRE(ws.input().execute("q").ok);
    CHECK(ws.quit());
}

TEST_CASE("workspace: text windows come from the backend and guard unsaved changes") {
    Workspace ws;
    auto owned = std::make_unique<FakeBackend>();
    FakeBackend& backend = *owned;
    ws.attach_text(std::move(owned));
    REQUIRE(ws.current_text());
    CHECK(backend.views.size() == 1);

    REQUIRE(ws.input().execute("vsp").ok); // a second view on the same document
    CHECK(backend.views.size() == 2);
    CHECK(backend.views[0]->state().document == backend.views[1]->state().document);
    REQUIRE(ws.input().execute("enew").ok);
    CHECK(backend.views[1]->commands == std::vector<std::string>{"enew"});

    type(ws, "ix<Esc>");
    CHECK(ws.current_text()->state().modified);
    CHECK_FALSE(ws.request_quit().ok);
    CHECK_FALSE(ws.quit());

    Frame f;
    f.draw(ws); // the views get their window's size
    CHECK(backend.views[0]->state().grid.cols > 0);
    CHECK(backend.views[1]->state().grid.rows > 0);
    REQUIRE(ws.input().execute("w").ok);
    CHECK(ws.request_quit().ok);
}

TEST_CASE("workspace: a host buffer draws in its window, takes keys and shows in the popups") {
    Workspace ws;
    auto game = std::make_shared<GameView>();
    REQUIRE(ws.open(game).ok);
    CHECK(ws.window_count() == 2);
    CHECK(ws.buffer(ws.focused_window()) == game.get());
    CHECK_FALSE(ws.current_text());

    Frame f;
    f.draw(ws);
    const auto& views = ws.views();
    const auto it = std::find_if(
        views.begin(), views.end(), [&](const WindowView& v) { return v.id == ws.focused_window(); });
    REQUIRE(it != views.end());
    CHECK(game->last_px == it->px);
    CHECK(game->was_focused);

    CHECK(type(ws, "p"));
    CHECK(game->playing);
    type(ws, "p");

    // Mappings still reach the workspace from the buffer's window.
    type(ws, "<C-w>p");
    CHECK(ws.buffer(ws.focused_window()) == nullptr);
    f.draw(ws);
    CHECK_FALSE(game->was_focused);

    ws.open_key_help();
    bool listed = false;
    for (const auto& e : ws.key_help().entries) {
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
    CHECK_FALSE(ws.key(KeyEvent{key::up}, 0));
    CHECK(ws.key(KeyEvent{U'p'}, 0)); // the buffer's own key
    type(ws, "p");                    // playing again

    const WindowRect* w = ws.layout().find(ws.focused_window());
    REQUIRE(w);
    const auto& views = ws.views();
    const auto it = std::find_if(
        views.begin(), views.end(), [&](const WindowView& v) { return v.id == ws.focused_window(); });
    REQUIRE(it != views.end());
    const int x = it->px.x + it->px.w / 2, y = it->px.y + it->px.h / 2;
    CHECK_FALSE(ws.mouse({MouseEvent::Kind::down, x, y, MouseButton::left, 0, 0}, 0));
    CHECK_FALSE(ws.mouse({MouseEvent::Kind::up, x, y, MouseButton::left, 0, 0}, 0));

    // `:` and window keys still belong to the UI.
    CHECK(ws.key(KeyEvent{U':'}, 0));
    CHECK(ws.input().mode() == Mode::command);
    type(ws, "<Esc>");
    const WindowId game_window = ws.focused_window();
    CHECK(type(ws, "<C-w>p"));
    CHECK(ws.focused_window() != game_window);
}

TEST_CASE("workspace: :ReloadConfig runs the host's loader once the key is done") {
    Workspace ws;
    CHECK_FALSE(ws.input().execute("ReloadConfig").ok); // no loader yet
    int loads = 0;
    ws.set_config_loader([&] {
        ++loads;
        return CommandResult{};
    });
    ws.reload_config();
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
    ws.menu_bar().add("Build", {.label = "Build game", .command = "BuildGame"});
    CHECK(ws.menu_bar().name == "my-engine");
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
        ws.attach_text(std::make_unique<FakeBackend>());
        REQUIRE(ws.current_text()->edit("scripts/player.lua").ok);
        REQUIRE(ws.explore(dir.string(), false).ok);
        auto game = std::make_shared<GameView>();
        game->playing = true;
        REQUIRE(ws.open(game).ok);
        REQUIRE(ws.input().execute("resize 10").ok);
        Frame f;
        f.draw(ws);
        saved = ws.save_layout();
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
    ws.attach_text(std::move(owned));
    std::string restored_state;
    ws.register_buffer("game", [&](std::string_view state) {
        restored_state = std::string(state);
        auto g = std::make_shared<GameView>();
        g->playing = state == "playing";
        return g;
    });
    const auto r = ws.load_layout(saved);
    REQUIRE_MESSAGE(r.ok, r.message);
    CHECK(restored_state == "playing");
    CHECK(ws.window_count() == 3);
    REQUIRE(ws.buffer(ws.focused_window()));
    CHECK(ws.buffer(ws.focused_window())->title() == "game"); // focus comes back too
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
    CHECK(ws.save_layout() == saved);

    // Through the commands and a real file.
    const std::string file = (dir / "my.layout").string();
    REQUIRE(ws.input().execute("SaveLayout " + file).ok);
    REQUIRE(ws.input().execute("only!").ok);
    CHECK(ws.window_count() == 2); // the explorer stays
    REQUIRE(ws.input().execute("LoadLayout " + file).ok);
    CHECK(ws.window_count() == 3);
    fs::remove_all(dir);
}

TEST_CASE("workspace: loading a layout guards unsaved text and reports what it could not restore") {
    Workspace ws;
    ws.attach_text(std::make_unique<FakeBackend>());
    const std::string layout = "korin-ui-layout 1\ntext 1 a.lua\nbuffer 2 inspector selected=4\ntree\nsplit "
                               "v 0.5 0\nwindow 2\nwindow 1\n";
    type(ws, "ix<Esc>");
    const auto refused = ws.load_layout(layout);
    CHECK_FALSE(refused.ok);
    CHECK(refused.message.starts_with("E37"));
    CHECK(ws.window_count() == 1);

    const auto partial = ws.load_layout(layout, /*force=*/true);
    CHECK_FALSE(partial.ok);
    CHECK(partial.message.find("no buffer type \"inspector\"") != std::string::npos);
    CHECK(ws.window_count() == 2);
    CHECK(ws.text(2)); // an empty text window instead

    CHECK_FALSE(ws.load_layout("not a layout").ok);
    CHECK_FALSE(ws.load_layout("korin-ui-layout 1\ntext 1 a\n").ok); // no tree
    CHECK_FALSE(ws.load_layout("korin-ui-layout 1\ntree\nsplit v 0.5 0\nwindow 1\n").ok);
    CHECK(ws.window_count() == 2); // bad files change nothing
}

TEST_CASE("navigation: Ctrl+v / Ctrl+x in Files open the file in a split") {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("vk-split-" + std::to_string(getpid()));
    fs::create_directories(root / "src");
    std::ofstream(root / "src" / "player.cpp");
    Workspace ws;
    ws.attach_text(std::make_unique<FakeBackend>());
    REQUIRE(ws.configure_navigation(root).ok);
    const auto windows = ws.window_count();
    REQUIRE(ws.open_finder("files").ok);
    ws.tick(1);
    REQUIRE(ws.finder().count() == 1);
    ws.key({U'v', mod_ctrl}, 2);
    CHECK_FALSE(ws.finder_open());
    CHECK(ws.window_count() == windows + 1);
    REQUIRE(ws.current_text());
    CHECK(ws.current_text()->state().path == (root / "src" / "player.cpp").string());
    REQUIRE(ws.open_finder("files").ok);
    ws.tick(3);
    ws.key({U'x', mod_ctrl}, 4);
    CHECK(ws.window_count() == windows + 2);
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
    ws.attach_text(std::move(backend));
    REQUIRE(ws.configure_navigation(root).ok);
    REQUIRE(ws.input().execute("vsplit").ok);
    REQUIRE(fake->views.size() >= 2);
    REQUIRE(ws.settings().set("Text.relativenumber", true).ok);
    for (const auto& v : fake->views) {
        CHECK(std::find(v->commands.begin(), v->commands.end(), "set relativenumber") != v->commands.end());
    }

    REQUIRE(ws.settings().set("Finder.skip", std::string("assets")).ok);
    REQUIRE(ws.open_finder("files").ok);
    ws.tick(1);
    CHECK(ws.finder().count() == 1);
    ws.key({key::escape, mod_none}, 2);

    Frame frame;
    REQUIRE(ws.configure_layout({{"explorer"}, "explorer", 21, {}}).ok);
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
    CHECK(ws.input().options().timeout_ms == 250);
    const auto nan = ws.input().execute("set timeoutlen=soon");
    CHECK_FALSE(nan.ok);
    CHECK(nan.message == "E521: Number required");
    CHECK(ws.input().options().timeout_ms == 250);
}

TEST_CASE("workspace: :help lists every command with its help in one column") {
    Workspace ws;
    REQUIRE(ws.input().execute("help").ok);
    CHECK(ws.input().console_open());
    const auto& log = ws.input().console_log();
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
    REQUIRE(ws.configure_navigation(root).ok);
    REQUIRE(ws.configure_layout({{"explorer"}, "explorer", 21, {}}).ok);
    Frame frame;
    frame.draw(ws);
    bool said = false;
    for (const auto& cmd : frame.dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            said |= t->utf8 == "(empty folder)" && t->color == Token::muted;
        }
    }
    CHECK(said);
    fs::remove_all(root);
}
