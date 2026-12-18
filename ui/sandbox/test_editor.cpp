#include "korin/ui/key_notation.h"

#include <chrono>
#include <cstdlib>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unistd.h>

#include "editor.h"

namespace fs = std::filesystem;

namespace kr::ui::sandbox {

namespace {
void type(Editor& editor, std::string_view keys) {
    for (auto key : parse_keys(keys)) {
        editor.key(key, 0);
    }
    editor.tick(0);
}
} // namespace

namespace {
struct Frame {
    Theme theme;
    CellMetrics m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;

    void draw(Editor& e) {
        dl.clear();
        Canvas c(theme, m, dl);
        e.frame(c, 1280, 600);
    }
};

void keys(Editor& e, Frame& f, std::string_view k) {
    for (auto key : parse_keys(k)) {
        e.key(key, 0);
        f.draw(e);
    }
    e.tick(0);
}

WindowId explorer_of(const Editor& e) {
    for (const auto& w : e.layout().windows) {
        if (e.is_explorer(w.id)) {
            return w.id;
        }
    }
    return kNoWindow;
}

// The explorer is the full-height leftmost column, 30 cells wide.
void check_explorer(const Editor& e) {
    const WindowId id = explorer_of(e);
    REQUIRE(id != kNoWindow);
    const WindowRect* w = e.layout().find(id);
    REQUIRE(w);
    CHECK(w->rect.col == 0);
    CHECK(w->rect.row == 0);
    CHECK(w->rect.cols == 30);
    int bottom = 0;
    for (const auto& o : e.layout().windows) {
        bottom = std::max(bottom, o.rect.bottom());
    }
    CHECK(w->rect.bottom() == bottom);
}

CellRect rect(const Editor& e, WindowId id) {
    const WindowRect* w = e.layout().find(id);
    REQUIRE(w);
    return w->rect;
}
} // namespace

TEST_CASE("editor: dirty quit and only preflight leave layout intact") {
    Editor editor("");
    type(editor, "iunsaved<Esc>");
    REQUIRE(editor.current_text());
    CHECK(editor.current_text()->state().modified);
    CHECK_FALSE(editor.request_quit().ok);
    CHECK_FALSE(editor.quit());
    REQUIRE(editor.input().execute("vsp").ok);
    REQUIRE(editor.input().execute("enew").ok);
    CHECK(editor.window_count() == 2);
    CHECK_FALSE(editor.input().execute("only").ok);
    CHECK(editor.window_count() == 2);
    REQUIRE(editor.input().execute("only!").ok);
    CHECK(editor.window_count() == 1);
    CHECK(editor.request_quit().ok);
}

TEST_CASE("editor: host counts and editing operators reach real backend") {
    Editor editor("");
    type(editor, "ione two three four<Esc>03w");
    REQUIRE(editor.current_text());
    CHECK(editor.current_text()->state().column == 15);
    type(editor, "0d2w");
    auto text = editor.current_text();
    CHECK(text->state().grid.cells[4].text == "t"); // after the 4-cell number gutter
    type(editor, ":vsp<CR>");
    CHECK(editor.window_count() == 2);
    type(editor, ":close<CR>");
    CHECK(editor.window_count() == 1);
    type(editor, ":q<CR>");
    CHECK_FALSE(editor.quit());
    type(editor, ":q!<CR>");
    CHECK(editor.quit());
}

TEST_CASE("editor: missing Neovim keeps host console usable") {
    Editor editor("", {}, {.executable = "/no/such/nvim"});
    CHECK_FALSE(editor.input().message().ok);
    type(editor, "~echo alive<CR>");
    CHECK(editor.input().console_open());
    CHECK(editor.input().console_log().back().text == "alive");
}

TEST_CASE("editor: resizing to the window keeps text Neovim does not resend") {
    const fs::path dir = fs::temp_directory_path() / "korin_ui_editor_resize";
    fs::create_directories(dir);
    const fs::path file = dir / "player.lua";
    std::ofstream(file) << "function Player:on_update(dt)\n  local speed = 1\nend\n";
    Editor editor("", file.string());
    const Theme th;
    const auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    auto frame = [&] {
        DrawList dl;
        Canvas c(th, m, dl);
        editor.frame(c, 1280, 600);
    };
    auto row = [&](int r) {
        const auto& g = editor.current_text()->state().grid;
        std::string out;
        for (int c = 4; c < g.cols; ++c) {
            out += g.cells[static_cast<std::size_t>(r * g.cols + c)].text;
        }
        return out;
    };
    // The first frame resizes the 80x24 view to the window; wait for Neovim's redraw.
    for (int i = 0; i < 50 && editor.current_text()->state().grid.cols == 80; ++i) {
        frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        editor.tick(0);
    }
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        editor.tick(0);
    }
    REQUIRE(editor.current_text()->state().grid.cols > 80);
    CHECK(row(0).starts_with("function Player:on_update(dt)"));
    CHECK(row(1).starts_with("  local speed = 1"));
    const auto& g = editor.current_text()->state().grid;
    CHECK(g.cells[static_cast<std::size_t>(3 * g.cols)].text == "~"); // past the end, no number
    fs::remove_all(dir);
}

TEST_CASE("editor: <leader>? opens which key, ? there the keymap popup, which takes keys until q") {
    Editor editor(""); // no config: the default leader, Space
    type(editor, "<Space>?");
    REQUIRE(editor.which_key().open);
    CHECK(editor.which_key().prefix_text == "Space");
    bool has_e = false;
    for (const auto& i : editor.which_key().items) {
        has_e = has_e || (i.key == "e" && !i.group);
    }
    CHECK(has_e);
    type(editor, "?");
    CHECK_FALSE(editor.which_key().open);
    REQUIRE(editor.key_help().open);
    bool has_window = false, has_self = false;
    for (const auto& e : editor.key_help().entries) {
        has_window = has_window || (e.keys == "<C-h>" && e.desc == "focus the window to the left");
        has_self = has_self || (e.keys == "<Space>?" && e.desc == "show the keys after the leader");
    }
    CHECK(has_window);
    CHECK(has_self);
    type(editor, "ix"); // swallowed by the popup: no INSERT, no text
    CHECK(editor.input().mode() == Mode::normal);
    type(editor, "q");
    CHECK_FALSE(editor.key_help().open);
    CHECK_FALSE(editor.current_text()->state().modified);
    REQUIRE(editor.input().execute("Keymaps").ok);
    CHECK(editor.key_help().open);
}

namespace {
struct TempDir {
    fs::path root;

    TempDir() {
        root = fs::temp_directory_path() / ("korin_ui_explorer_" + std::to_string(::getpid()));
        fs::create_directories(root / "scripts");
        std::ofstream(root / "scripts" / "camera.lua") << "-- camera\n";
        std::ofstream(root / "player.lua") << "-- player\n";
    }

    ~TempDir() { fs::remove_all(root); }
};
} // namespace

TEST_CASE("editor: init.lua moves host actions; the finder has workspaces, files and actions") {
    const auto dir = fs::temp_directory_path() / ("vk-sandbox-" + std::to_string(getpid()));
    fs::create_directories(dir);
    const auto init = dir / "init.lua";
    std::ofstream(init) << "vk.action.configure('BuildGame', {keys = '<F5>', label = 'Compilar'})\n"
                           "vk.theme.configure{accent = '#FF8877'}\n";
    {
        Editor e(init.string());
        CHECK(e.theme().palette.accent == Rgb8{0xFF, 0x88, 0x77});
        type(e, "<F5>");
        CHECK(e.input().message().message.starts_with("ok build started"));
        CHECK_FALSE(e.input().execute("lua vk.keymap.set('n', '<F5>', ':q<CR>')").ok);
        CHECK_FALSE(e.open_finder("entities").ok);
        CHECK_FALSE(e.open_finder("views").ok);
        type(e, "<Space>f");
        CHECK(e.finder_open());
        type(e, "<Esc><Space><Space>");
        CHECK(e.finder_open());
        type(e, "<Esc>");
    }
    std::ofstream(init) << "vk.keymap.set('n', '<leader>b', ':q<CR>')\n"; // refused: an action's key
    {
        Editor e(init.string());
        CHECK_FALSE(e.input().message().ok);
        type(e, " b");
        CHECK(e.input().message().message.starts_with("ok build started"));
    }
    fs::remove_all(dir);
}

TEST_CASE("editor: scene tabs preserve the text view and hierarchy across switches") {
    Editor e("");
    Frame frame;
    e.set_game_texture(1, 640, 480);
    e.register_buffer("inspector", [](std::string_view) { return std::make_shared<Hierarchy>(); });
    const auto main = e.focused_window();
    const auto text = e.current_text();
    REQUIRE(e.explore().ok);
    const auto side = e.focused_window();
    REQUIRE(e.commands().run("Hierarchy").ok);
    CHECK(e.focused_window() == side);
    CHECK(e.window_count() == 2);
    type(e, "j<CR>");
    CHECK(e.scene().selected == 2);
    // The sandbox starts with Editor::start: workspaces are reached through the
    // finder (no workspace tab strip); the sidebar keeps its own tabs.
    REQUIRE(e.commands().run("NextSidebar").ok);
    REQUIRE(e.buffer(side));
    CHECK(e.buffer(side)->title() == "explorer");
    frame.draw(e);
    const auto& editor_views = e.views();
    REQUIRE(editor_views.size() == 2);
    CHECK(editor_views[0].px.y == editor_views[1].px.y);
    bool strip = false;
    for (const auto& cmd : frame.dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd); t && t->utf8 == " > Editor") {
            strip = true;
        }
    }
    CHECK_FALSE(strip);
    for (const auto& v : e.views()) {
        if (v.id == side) {
            e.mouse({MouseEvent::Kind::down, v.px.right() - frame.m.cell_w(), v.px.y, MouseButton::left}, 0);
        }
    }
    CHECK(e.buffer(side)->title() == "hierarchy");
    REQUIRE(e.commands().run("GameView").ok);
    REQUIRE(e.commands().run("GameView").ok);
    CHECK(e.window_count() == 3);
    CHECK(e.workspace_tab() == "GameView");
    frame.draw(e);
    const auto& game_views = e.views();
    REQUIRE(game_views.size() == 3);
    CHECK(game_views[1].px.w > game_views[2].px.w);
    CHECK_FALSE(e.current_text());
    REQUIRE(e.buffer(e.focused_window()));
    CHECK(e.buffer(e.focused_window())->type() == "game");
    REQUIRE(e.focus_buffer("hierarchy").ok);
    CHECK(e.window_count() == 3);
    CHECK(e.focused_window() == game_views[2].id);
    REQUIRE(e.focus_buffer("game").ok);
    const auto layout = e.save_layout();
    e.key({key::tab, mod_ctrl}, 0);
    CHECK(e.current_text() == text);
    REQUIRE(e.load_layout(layout).ok);
    CHECK(e.workspace_tab() == "GameView");
    REQUIRE(e.buffer(e.focused_window()));
    CHECK(e.buffer(e.focused_window())->type() == "game");
    REQUIRE(e.commands().run("q").ok);
    CHECK(e.workspace_tab() == "Editor");
    CHECK(e.text(main) != nullptr);
    REQUIRE(e.buffer(side));
    CHECK(e.buffer(side)->title() == "hierarchy");
}

TEST_CASE("editor: host workspace tabs keep splits and protect dirty Neovim buffers") {
    Editor e("");
    e.set_game_texture(1, 640, 480);
    e.register_workspace_tab("Preview", "game");
    REQUIRE(e.commands().run("vs").ok);
    auto text = e.current_text();
    type(e, "iunsaved<Esc>");
    REQUIRE(text->state().modified);
    REQUIRE(e.show_workspace_tab("Preview").ok);
    CHECK_FALSE(e.request_quit().ok);
    CHECK_FALSE(e.load_layout(e.save_layout()).ok);
    REQUIRE(e.show_workspace_tab("Editor").ok);
    CHECK(e.window_count() == 2);
    CHECK(e.current_text() == text);
    CHECK(e.current_text()->state().modified);
}

TEST_CASE("editor: finder preserves unsaved documents and cursor across resource visits") {
    Editor e("");
    e.set_game_texture(1, 640, 480);
    e.register_workspace_tab("Cena", "game");
    e.register_workspace_tab("Material", "game");
    REQUIRE(e.configure_navigation(fs::temp_directory_path(),
                                   {{".material", "Material", [](auto&) { return CommandResult{}; }}})
                .ok);
    REQUIRE(e.show_workspace_tab("Cena").ok);
    REQUIRE(e.open_resource("vk-player.cpp").ok);
    auto player = e.current_text();
    type(e, "iunsaved<Esc>");
    const auto col = player->state().column;
    REQUIRE(player->state().modified);
    REQUIRE(e.open_resource("metal.material").ok);
    REQUIRE(e.commands().run("Back").ok);
    CHECK(e.current_text() == player);
    CHECK(player->state().column == col);
    REQUIRE(e.commands().run("Back").ok);
    CHECK(e.workspace_tab() == "Cena");
    REQUIRE(e.commands().run("Forward").ok);
    REQUIRE(e.commands().run("Forward").ok);
    CHECK(e.workspace_tab() == "Material");
    REQUIRE(e.open_resource("other.cpp").ok);
    CHECK_FALSE(e.request_quit().ok);
    CHECK_FALSE(e.load_layout(e.save_layout()).ok);
    REQUIRE(e.commands().run("vs").ok);
    CHECK_FALSE(e.commands().run("only").ok);
    REQUIRE(e.commands().run("close").ok);
    REQUIRE(e.commands().run("PreviousDocument").ok);
    CHECK(e.current_text() == player);
    CHECK_FALSE(e.commands().run("CloseDocument").ok);
    REQUIRE(e.commands().run("NextDocument").ok);
    REQUIRE(e.open_resource("./vk-player.cpp").ok);
    CHECK(e.current_text() == player);
    CHECK(player->state().modified);
}

TEST_CASE("editor: the explorer opens files in the last text window") {
    TempDir d;
    Editor editor("");
    REQUIRE(editor.explore(d.root.string()).ok);
    CHECK(editor.window_count() == 2);
    CHECK(editor.is_explorer(editor.focused_window()));
    // scripts/ then player.lua: j<CR> opens player.lua and focuses the text window.
    type(editor, "j<CR>");
    CHECK_FALSE(editor.is_explorer(editor.focused_window()));
    REQUIRE(editor.current_text());
    CHECK(editor.current_text()->state().path.ends_with("player.lua"));
    CHECK(editor.window_count() == 2);

    // <leader>e from text focuses the explorer; again closes it.
    type(editor, "<Space>e");
    CHECK(editor.is_explorer(editor.focused_window()));
    // l opens the folder and steps in: camera.lua is under the cursor.
    type(editor, "gglj");
    const auto& v = editor.files()->view();
    CHECK(editor.files()->path(v.cursor).filename() == "camera.lua");
    type(editor, "<Space>e");
    CHECK(editor.window_count() == 1);
    CHECK_FALSE(editor.is_explorer(editor.focused_window()));
}

TEST_CASE("editor: with every text window closed, the explorer makes one") {
    TempDir d;
    Editor editor("");
    REQUIRE(editor.explore(d.root.string(), false).ok);
    REQUIRE(editor.input().execute("Showcase").ok);
    type(editor, "<C-w>p"); // back to the text window
    REQUIRE(editor.current_text());
    REQUIRE(editor.input().execute("close").ok); // explorer + showcase: no text window
    CHECK(editor.window_count() == 2);
    REQUIRE(editor.input().execute("Explore").ok);
    type(editor, "G<CR>");
    CHECK(editor.window_count() == 3);
    REQUIRE(editor.current_text());
    CHECK(editor.current_text()->state().path.ends_with("player.lua"));
    Frame f;
    f.draw(editor);
    check_explorer(editor);
}

TEST_CASE("editor: menu bar keys, :Menu and mouse run registered commands") {
    Editor editor("");
    CHECK(editor.menu_bar().menus.size() == 6);
    editor.key({key::f(10)}, 0);
    REQUIRE(editor.menu_state().is_open());
    CHECK(editor.menu_bar().menus[static_cast<std::size_t>(editor.menu_state().open)].label == "Edit");
    editor.key({key::enter}, 0);
    CHECK(editor.window_count() == 2);
    CHECK_FALSE(editor.menu_state().is_open());

    editor.key({U'f', mod_alt}, 0);
    REQUIRE(editor.menu_state().is_open());
    CHECK(editor.menu_bar().menus[static_cast<std::size_t>(editor.menu_state().open)].label == "Files");
    editor.key({key::escape}, 0);
    CHECK_FALSE(editor.menu_state().is_open());

    REQUIRE(editor.input().execute("Menu Edit>Split vertically").ok);
    CHECK(editor.window_count() == 3);
    REQUIRE(editor.input().execute("Menu Files").ok);
    CHECK(editor.menu_state().is_open());
    CHECK(editor.menu_bar().menus[static_cast<std::size_t>(editor.menu_state().open)].label == "Files");
    editor.key({key::escape}, 0);

    const Theme th;
    const auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    auto frame = [&] {
        DrawList dl;
        Canvas c(th, m, dl);
        editor.frame(c, 1280, 600);
    };
    frame();
    const int h = menu_bar_height(th, m);
    auto L =
        layout_menu_bar(editor.menu_bar(), editor.menu_state(), {0, 0, 1280, h}, {0, 0, 1280, 600}, th, m);
    const Rect edit = L.items[0].rect;
    editor.mouse({MouseEvent::Kind::down, edit.x + edit.w / 2, edit.y + edit.h / 2, MouseButton::left, 0, 0},
                 0);
    REQUIRE(editor.menu_state().is_open());
    frame();
    L = layout_menu_bar(editor.menu_bar(), editor.menu_state(), {0, 0, 1280, h}, {0, 0, 1280, 600}, th, m);
    REQUIRE(!L.rows.empty());
    const Rect row = L.rows[0].rect;
    editor.mouse({MouseEvent::Kind::up, row.x + row.w / 2, row.y + row.h / 2, MouseButton::left, 0, 0}, 0);
    CHECK(editor.window_count() == 4);
    CHECK_FALSE(editor.menu_state().is_open());
}

TEST_CASE("editor: :Showcase opens the component page in a window that scrolls") {
    Editor editor("");
    REQUIRE(editor.input().execute("Showcase").ok);
    CHECK(editor.window_count() == 2);
    CHECK_FALSE(editor.current_text());
    const Theme th;
    const auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(th, m, dl);
    editor.frame(c, 1280, 600);
    type(editor, "jjj"); // scrolls, nothing reaches a text view
    type(editor, ":q<CR>");
    CHECK(editor.window_count() == 1);
    CHECK(editor.current_text());
}

TEST_CASE("editor: the explorer stays at the left through every window command") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    REQUIRE(editor.explore().ok);
    f.draw(editor);
    check_explorer(editor);
    for (const char* k : {"<C-w>l",
                          "<C-w>v",
                          "<C-w>s",
                          "<C-w>H",
                          "<C-w>J",
                          "<C-w>K",
                          "<C-w>L",
                          "<C-w>x",
                          "<C-w>=",
                          "<C-w>|",
                          "<C-w>_",
                          "<C-w>o",
                          "<C-w>n",
                          ":Showcase<CR>",
                          "<C-w>t<C-w>v",
                          "<C-w>t<C-w>s",
                          "<C-w>t<C-w>L",
                          "<C-w>t<C-w>x"}) {
        CAPTURE(std::string(k));
        keys(editor, f, k);
        check_explorer(editor);
    }
    keys(editor, f, "<C-w>t");
    CHECK(editor.is_explorer(editor.focused_window()));
    keys(editor, f, "<C-w>H");
    CHECK(editor.input().message().message.starts_with("E443"));
}

TEST_CASE("editor: a split from the explorer splits the last text window") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    REQUIRE(editor.explore().ok); // takes focus
    f.draw(editor);
    const WindowId text = 1;
    keys(editor, f, "<C-w>v");
    REQUIRE(editor.window_count() == 3);
    CHECK_FALSE(editor.is_explorer(editor.focused_window()));
    CHECK(editor.current_text());
    check_explorer(editor);
    CHECK(rect(editor, editor.focused_window()).rows == rect(editor, text).rows); // side by side
}

TEST_CASE("editor: one window besides the explorer always stays") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    REQUIRE(editor.explore(std::string{}, false).ok);
    f.draw(editor);
    keys(editor, f, "<C-w>c");
    CHECK(editor.window_count() == 2);
    CHECK(editor.input().message().message.starts_with("E444"));
    keys(editor, f, "<C-w>h<C-w>o"); // from the explorer: keeps it and the text window
    CHECK(editor.window_count() == 2);
    keys(editor, f, "<C-w>c"); // closing the explorer is fine
    CHECK(editor.window_count() == 1);
    CHECK(editor.current_text());
    REQUIRE(editor.explore(std::string{}, false).ok);
    f.draw(editor);
    keys(editor, f, "<C-w>q"); // the last text window quits, like Vim
    CHECK(editor.quit());
}

TEST_CASE("editor: closing goes back to the previous window; <C-w>w p t b") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    keys(editor, f, "<C-w>v<C-w>v"); // [3 | 2 | 1], focus 3
    const auto order = editor.layout().windows;
    REQUIRE(order.size() == 3);
    CHECK(editor.focused_window() == order[0].id);
    keys(editor, f, "<C-w>b");
    CHECK(editor.focused_window() == order[2].id);
    keys(editor, f, "<C-w>p");
    CHECK(editor.focused_window() == order[0].id);
    keys(editor, f, "<C-w>w");
    CHECK(editor.focused_window() == order[1].id);
    keys(editor, f, "3<C-w>w");
    CHECK(editor.focused_window() == order[2].id);
    keys(editor, f, "<C-w>W<C-w>t<C-w>b"); // previous is order[0] now... then t, b
    keys(editor, f, "<C-w>t");             // previous = order[2]
    keys(editor, f, "<C-w>c");             // back to the previous window, not a neighbour
    CHECK(editor.focused_window() == order[2].id);
}

TEST_CASE("editor: unknown <C-w> keys are errors and never reach Neovim") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    keys(editor, f, "itext<Esc>");
    keys(editor, f, "<C-w>z");
    CHECK(editor.input().message().message == "E474: Invalid argument: <C-w>z");
    CHECK_FALSE(editor.input().message().ok);
    keys(editor, f, "<C-w>v<C-w><C-l>"); // <C-w><C-l> is <C-w>l
    CHECK(editor.focused_window() == 1);
    CHECK(editor.window_count() == 2);
}

TEST_CASE("editor: resize with <C-w> < > + - | _ = and :resize / :vertical resize") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    keys(editor, f, "<C-w>v");
    const WindowId w = editor.focused_window();
    const int cols = rect(editor, w).cols;
    keys(editor, f, "5<C-w>>");
    CHECK(rect(editor, w).cols == cols + 5);
    keys(editor, f, "<C-w><");
    CHECK(rect(editor, w).cols == cols + 4);
    keys(editor, f, ":vertical resize 20<CR>");
    CHECK(rect(editor, w).cols == 20);
    keys(editor, f, "<C-w>=");
    CHECK(std::abs(rect(editor, w).cols - cols) <= 1);
    keys(editor, f, "<C-w>s");
    const WindowId top = editor.focused_window();
    const int rows = rect(editor, top).rows;
    keys(editor, f, ":resize +2<CR>");
    CHECK(rect(editor, top).rows == rows + 2);
    keys(editor, f, "3<C-w>_");
    CHECK(rect(editor, top).rows == 3);
}

TEST_CASE("editor: the mouse focuses windows and drags separators") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    keys(editor, f, "<C-w>v"); // [new | 1], focus on the new one
    const WindowId right = 1;
    const int cw = f.m.cell_w(), ch = f.m.cell_h();
    const int top = menu_bar_height(f.theme, f.m);
    const CellRect r = rect(editor, right);
    MouseEvent click{MouseEvent::Kind::down, (r.col + 2) * cw, top + (r.row + 2) * ch, MouseButton::left};
    editor.mouse(click, 0);
    CHECK(editor.focused_window() == right);
    // Drag the separator 6 columns left: the right window grows by 6.
    const auto sep = editor.layout().separators.at(0).rect; // a copy: mouse events relayout
    const int y = top + 3 * ch;
    editor.mouse({MouseEvent::Kind::down, sep.col * cw + 1, y, MouseButton::left}, 0);
    editor.mouse({MouseEvent::Kind::move, (sep.col - 6) * cw + 1, y}, 0);
    f.draw(editor);
    editor.mouse({MouseEvent::Kind::up, (sep.col - 6) * cw + 1, y, MouseButton::left}, 0);
    CHECK(rect(editor, right).cols == r.cols + 6);
    CHECK(editor.focused_window() == right); // a drag doesn't change focus
}

TEST_CASE("editor: a leader held past the which-key delay opens the popup; keys run mappings") {
    Editor editor("");
    editor.key(KeyEvent{U' '}, 1000);
    CHECK_FALSE(editor.which_key().open);
    CHECK(editor.next_deadline(Theme{}, 1000) <= 1000 + kWhichKeyDelayMs);
    editor.tick(1000 + kWhichKeyDelayMs);
    REQUIRE(editor.which_key().open);
    CHECK(editor.input().pending_keys().empty()); // the timeout no longer runs
    editor.tick(5000);
    CHECK(editor.which_key().open);
    // A quick typist never sees it.
    editor.key(KeyEvent{key::escape}, 5000);
    CHECK_FALSE(editor.which_key().open);
    editor.key(KeyEvent{U' '}, 6000);
    editor.key(KeyEvent{U'e'}, 6100); // <leader>e: the explorer
    CHECK_FALSE(editor.which_key().open);
    CHECK(editor.files() != nullptr);
    // Running a key from the popup.
    editor.key(KeyEvent{U' '}, 7000);
    editor.tick(7000 + kWhichKeyDelayMs);
    REQUIRE(editor.which_key().open);
    editor.key(KeyEvent{U'e'}, 7400);
    CHECK_FALSE(editor.which_key().open);
}

TEST_CASE("editor: which key walks into <C-w> and back up with <BS>") {
    Editor editor("");
    REQUIRE(editor.input().execute("WhichKey <C-w>").ok);
    REQUIRE(editor.which_key().open);
    bool has_split = false;
    for (const auto& i : editor.which_key().items) {
        has_split = has_split || i.key == "s";
    }
    CHECK(has_split);
    editor.key(KeyEvent{key::backspace}, 0);
    CHECK_FALSE(editor.which_key().open);
}

} // namespace kr::ui::sandbox
