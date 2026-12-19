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
    for (auto key : parseKeys(keys)) {
        editor.key(key, 0);
    }
    editor.tick(0);
}
} // namespace

namespace {
struct Frame {
    Theme theme;
    CellMetrics m = makeCellMetrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;

    void draw(Editor& e) {
        dl.clear();
        Canvas c(theme, m, dl);
        e.frame(c, 1280, 600);
    }
};

void keys(Editor& e, Frame& f, std::string_view k) {
    for (auto key : parseKeys(k)) {
        e.key(key, 0);
        f.draw(e);
    }
    e.tick(0);
}

WindowId explorerOf(const Editor& e) {
    for (const auto& w : e.layout().windows) {
        if (e.isExplorer(w.id)) {
            return w.id;
        }
    }
    return kNoWindow;
}

// The explorer is the full-height leftmost column, 30 cells wide.
void checkExplorer(const Editor& e) {
    const WindowId id = explorerOf(e);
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
    REQUIRE(editor.currentText());
    CHECK(editor.currentText()->state().modified);
    CHECK_FALSE(editor.requestQuit().ok);
    CHECK_FALSE(editor.quit());
    REQUIRE(editor.input().execute("vsp").ok);
    REQUIRE(editor.input().execute("enew").ok);
    CHECK(editor.windowCount() == 2);
    CHECK_FALSE(editor.input().execute("only").ok);
    CHECK(editor.windowCount() == 2);
    REQUIRE(editor.input().execute("only!").ok);
    CHECK(editor.windowCount() == 1);
    CHECK(editor.requestQuit().ok);
}

TEST_CASE("editor: host counts and editing operators reach real backend") {
    Editor editor("");
    type(editor, "ione two three four<Esc>03w");
    REQUIRE(editor.currentText());
    CHECK(editor.currentText()->state().column == 15);
    type(editor, "0d2w");
    auto text = editor.currentText();
    CHECK(text->state().grid.cells[4].text == "t"); // after the 4-cell number gutter
    type(editor, ":vsp<CR>");
    CHECK(editor.windowCount() == 2);
    type(editor, ":close<CR>");
    CHECK(editor.windowCount() == 1);
    type(editor, ":q<CR>");
    CHECK_FALSE(editor.quit());
    type(editor, ":q!<CR>");
    CHECK(editor.quit());
}

TEST_CASE("editor: missing Neovim keeps host console usable") {
    Editor editor("", {}, {.executable = "/no/such/nvim"});
    CHECK_FALSE(editor.input().message().ok);
    type(editor, "~echo alive<CR>");
    CHECK(editor.input().consoleOpen());
    CHECK(editor.input().consoleLog().back().text == "alive");
}

TEST_CASE("editor: resizing to the window keeps text Neovim does not resend") {
    const fs::path dir = fs::temp_directory_path() / "korin_ui_editor_resize";
    fs::create_directories(dir);
    const fs::path file = dir / "player.lua";
    std::ofstream(file) << "function Player:on_update(dt)\n  local speed = 1\nend\n";
    Editor editor("", file.string());
    const Theme th;
    const auto m = makeCellMetrics(th, 1, 0.6f, 1.02f, 0.3f);
    auto frame = [&] {
        DrawList dl;
        Canvas c(th, m, dl);
        editor.frame(c, 1280, 600);
    };
    auto row = [&](int r) {
        const auto& g = editor.currentText()->state().grid;
        std::string out;
        for (int c = 4; c < g.cols; ++c) {
            out += g.cells[static_cast<std::size_t>(r * g.cols + c)].text;
        }
        return out;
    };
    // The first frame resizes the 80x24 view to the window; wait for Neovim's redraw.
    for (int i = 0; i < 50 && editor.currentText()->state().grid.cols == 80; ++i) {
        frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        editor.tick(0);
    }
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        editor.tick(0);
    }
    REQUIRE(editor.currentText()->state().grid.cols > 80);
    CHECK(row(0).starts_with("function Player:on_update(dt)"));
    CHECK(row(1).starts_with("  local speed = 1"));
    const auto& g = editor.currentText()->state().grid;
    CHECK(g.cells[static_cast<std::size_t>(3 * g.cols)].text == "~"); // past the end, no number
    fs::remove_all(dir);
}

TEST_CASE("editor: <leader>? opens which key, ? there the keymap popup, which takes keys until q") {
    Editor editor(""); // no config: the default leader, Space
    type(editor, "<Space>?");
    REQUIRE(editor.whichKey().open);
    CHECK(editor.whichKey().prefixText == "Space");
    bool hasE = false;
    for (const auto& i : editor.whichKey().items) {
        hasE = hasE || (i.key == "e" && !i.group);
    }
    CHECK(hasE);
    type(editor, "?");
    CHECK_FALSE(editor.whichKey().open);
    REQUIRE(editor.keyHelp().open);
    bool hasWindow = false, hasSelf = false;
    for (const auto& e : editor.keyHelp().entries) {
        hasWindow = hasWindow || (e.keys == "<C-h>" && e.desc == "focus the window to the left");
        hasSelf = hasSelf || (e.keys == "<Space>?" && e.desc == "show the keys after the leader");
    }
    CHECK(hasWindow);
    CHECK(hasSelf);
    type(editor, "ix"); // swallowed by the popup: no INSERT, no text
    CHECK(editor.input().mode() == Mode::Normal);
    type(editor, "q");
    CHECK_FALSE(editor.keyHelp().open);
    CHECK_FALSE(editor.currentText()->state().modified);
    REQUIRE(editor.input().execute("Keymaps").ok);
    CHECK(editor.keyHelp().open);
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
        CHECK_FALSE(e.openFinder("entities").ok);
        CHECK_FALSE(e.openFinder("views").ok);
        type(e, "<Space>f");
        CHECK(e.finderOpen());
        type(e, "<Esc><Space><Space>");
        CHECK(e.finderOpen());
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
    e.setGameTexture(1, 640, 480);
    e.registerBuffer("inspector", [](std::string_view) { return std::make_shared<Hierarchy>(); });
    const auto main = e.focusedWindow();
    const auto text = e.currentText();
    REQUIRE(e.explore().ok);
    const auto side = e.focusedWindow();
    REQUIRE(e.commands().run("Hierarchy").ok);
    CHECK(e.focusedWindow() == side);
    CHECK(e.windowCount() == 2);
    type(e, "j<CR>");
    CHECK(e.scene().selected == 2);
    // The sandbox starts with Editor::start: workspaces are reached through the
    // finder (no workspace tab strip); the sidebar keeps its own tabs.
    REQUIRE(e.commands().run("NextSidebar").ok);
    REQUIRE(e.buffer(side));
    CHECK(e.buffer(side)->title() == "explorer");
    frame.draw(e);
    const auto& editorViews = e.views();
    REQUIRE(editorViews.size() == 2);
    CHECK(editorViews[0].px.y == editorViews[1].px.y);
    bool strip = false;
    for (const auto& cmd : frame.dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd); t && t->utf8 == " > Editor") {
            strip = true;
        }
    }
    CHECK_FALSE(strip);
    for (const auto& v : e.views()) {
        if (v.id == side) {
            e.mouse({MouseEvent::Kind::Down, v.px.right() - frame.m.cellW(), v.px.y, MouseButton::Left}, 0);
        }
    }
    CHECK(e.buffer(side)->title() == "hierarchy");
    REQUIRE(e.commands().run("GameView").ok);
    REQUIRE(e.commands().run("GameView").ok);
    CHECK(e.windowCount() == 3);
    CHECK(e.workspaceTab() == "GameView");
    frame.draw(e);
    const auto& gameViews = e.views();
    REQUIRE(gameViews.size() == 3);
    CHECK(gameViews[1].px.w > gameViews[2].px.w);
    CHECK_FALSE(e.currentText());
    REQUIRE(e.buffer(e.focusedWindow()));
    CHECK(e.buffer(e.focusedWindow())->type() == "game");
    REQUIRE(e.focusBuffer("hierarchy").ok);
    CHECK(e.windowCount() == 3);
    CHECK(e.focusedWindow() == gameViews[2].id);
    REQUIRE(e.focusBuffer("game").ok);
    const auto layout = e.saveLayout();
    e.key({key::kTab, ModCtrl}, 0);
    CHECK(e.currentText() == text);
    REQUIRE(e.loadLayout(layout).ok);
    CHECK(e.workspaceTab() == "GameView");
    REQUIRE(e.buffer(e.focusedWindow()));
    CHECK(e.buffer(e.focusedWindow())->type() == "game");
    REQUIRE(e.commands().run("q").ok);
    CHECK(e.workspaceTab() == "Editor");
    CHECK(e.text(main) != nullptr);
    REQUIRE(e.buffer(side));
    CHECK(e.buffer(side)->title() == "hierarchy");
}

TEST_CASE("editor: host workspace tabs keep splits and protect dirty Neovim buffers") {
    Editor e("");
    e.setGameTexture(1, 640, 480);
    e.registerWorkspaceTab("Preview", "game");
    REQUIRE(e.commands().run("vs").ok);
    auto text = e.currentText();
    type(e, "iunsaved<Esc>");
    REQUIRE(text->state().modified);
    REQUIRE(e.showWorkspaceTab("Preview").ok);
    CHECK_FALSE(e.requestQuit().ok);
    CHECK_FALSE(e.loadLayout(e.saveLayout()).ok);
    REQUIRE(e.showWorkspaceTab("Editor").ok);
    CHECK(e.windowCount() == 2);
    CHECK(e.currentText() == text);
    CHECK(e.currentText()->state().modified);
}

TEST_CASE("editor: finder preserves unsaved documents and cursor across resource visits") {
    Editor e("");
    e.setGameTexture(1, 640, 480);
    e.registerWorkspaceTab("Cena", "game");
    e.registerWorkspaceTab("Material", "game");
    REQUIRE(e.configureNavigation(fs::temp_directory_path(),
                                  {{".material", "Material", [](auto&) { return CommandResult{}; }}})
                .ok);
    REQUIRE(e.showWorkspaceTab("Cena").ok);
    REQUIRE(e.openResource("vk-player.cpp").ok);
    auto player = e.currentText();
    type(e, "iunsaved<Esc>");
    const auto col = player->state().column;
    REQUIRE(player->state().modified);
    REQUIRE(e.openResource("metal.material").ok);
    REQUIRE(e.commands().run("Back").ok);
    CHECK(e.currentText() == player);
    CHECK(player->state().column == col);
    REQUIRE(e.commands().run("Back").ok);
    CHECK(e.workspaceTab() == "Cena");
    REQUIRE(e.commands().run("Forward").ok);
    REQUIRE(e.commands().run("Forward").ok);
    CHECK(e.workspaceTab() == "Material");
    REQUIRE(e.openResource("other.cpp").ok);
    CHECK_FALSE(e.requestQuit().ok);
    CHECK_FALSE(e.loadLayout(e.saveLayout()).ok);
    REQUIRE(e.commands().run("vs").ok);
    CHECK_FALSE(e.commands().run("only").ok);
    REQUIRE(e.commands().run("close").ok);
    REQUIRE(e.commands().run("PreviousDocument").ok);
    CHECK(e.currentText() == player);
    CHECK_FALSE(e.commands().run("CloseDocument").ok);
    REQUIRE(e.commands().run("NextDocument").ok);
    REQUIRE(e.openResource("./vk-player.cpp").ok);
    CHECK(e.currentText() == player);
    CHECK(player->state().modified);
}

TEST_CASE("editor: the explorer opens files in the last text window") {
    TempDir d;
    Editor editor("");
    REQUIRE(editor.explore(d.root.string()).ok);
    CHECK(editor.windowCount() == 2);
    CHECK(editor.isExplorer(editor.focusedWindow()));
    // scripts/ then player.lua: j<CR> opens player.lua and focuses the text window.
    type(editor, "j<CR>");
    CHECK_FALSE(editor.isExplorer(editor.focusedWindow()));
    REQUIRE(editor.currentText());
    CHECK(editor.currentText()->state().path.ends_with("player.lua"));
    CHECK(editor.windowCount() == 2);

    // <leader>e from text focuses the explorer; again closes it.
    type(editor, "<Space>e");
    CHECK(editor.isExplorer(editor.focusedWindow()));
    // l opens the folder and steps in: camera.lua is under the cursor.
    type(editor, "gglj");
    const auto& v = editor.files()->view();
    CHECK(editor.files()->path(v.cursor).filename() == "camera.lua");
    type(editor, "<Space>e");
    CHECK(editor.windowCount() == 1);
    CHECK_FALSE(editor.isExplorer(editor.focusedWindow()));
}

TEST_CASE("editor: with every text window closed, the explorer makes one") {
    TempDir d;
    Editor editor("");
    REQUIRE(editor.explore(d.root.string(), false).ok);
    REQUIRE(editor.input().execute("Showcase").ok);
    type(editor, "<C-w>p"); // back to the text window
    REQUIRE(editor.currentText());
    REQUIRE(editor.input().execute("close").ok); // explorer + showcase: no text window
    CHECK(editor.windowCount() == 2);
    REQUIRE(editor.input().execute("Explore").ok);
    type(editor, "G<CR>");
    CHECK(editor.windowCount() == 3);
    REQUIRE(editor.currentText());
    CHECK(editor.currentText()->state().path.ends_with("player.lua"));
    Frame f;
    f.draw(editor);
    checkExplorer(editor);
}

TEST_CASE("editor: menu bar keys, :Menu and mouse run registered commands") {
    Editor editor("");
    CHECK(editor.menuBar().menus.size() == 6);
    editor.key({key::f(10)}, 0);
    REQUIRE(editor.menuState().isOpen());
    CHECK(editor.menuBar().menus[static_cast<std::size_t>(editor.menuState().open)].label == "Edit");
    editor.key({key::kEnter}, 0);
    CHECK(editor.windowCount() == 2);
    CHECK_FALSE(editor.menuState().isOpen());

    editor.key({U'f', ModAlt}, 0);
    REQUIRE(editor.menuState().isOpen());
    CHECK(editor.menuBar().menus[static_cast<std::size_t>(editor.menuState().open)].label == "Files");
    editor.key({key::kEscape}, 0);
    CHECK_FALSE(editor.menuState().isOpen());

    REQUIRE(editor.input().execute("Menu Edit>Split vertically").ok);
    CHECK(editor.windowCount() == 3);
    REQUIRE(editor.input().execute("Menu Files").ok);
    CHECK(editor.menuState().isOpen());
    CHECK(editor.menuBar().menus[static_cast<std::size_t>(editor.menuState().open)].label == "Files");
    editor.key({key::kEscape}, 0);

    const Theme th;
    const auto m = makeCellMetrics(th, 1, 0.6f, 1.02f, 0.3f);
    auto frame = [&] {
        DrawList dl;
        Canvas c(th, m, dl);
        editor.frame(c, 1280, 600);
    };
    frame();
    const int h = menuBarHeight(th, m);
    auto l = layoutMenuBar(editor.menuBar(), editor.menuState(), {0, 0, 1280, h}, {0, 0, 1280, 600}, th, m);
    const Rect edit = l.items[0].rect;
    editor.mouse({MouseEvent::Kind::Down, edit.x + edit.w / 2, edit.y + edit.h / 2, MouseButton::Left, 0, 0},
                 0);
    REQUIRE(editor.menuState().isOpen());
    frame();
    l = layoutMenuBar(editor.menuBar(), editor.menuState(), {0, 0, 1280, h}, {0, 0, 1280, 600}, th, m);
    REQUIRE(!l.rows.empty());
    const Rect row = l.rows[0].rect;
    editor.mouse({MouseEvent::Kind::Up, row.x + row.w / 2, row.y + row.h / 2, MouseButton::Left, 0, 0}, 0);
    CHECK(editor.windowCount() == 4);
    CHECK_FALSE(editor.menuState().isOpen());
}

TEST_CASE("editor: :Showcase opens the component page in a window that scrolls") {
    Editor editor("");
    REQUIRE(editor.input().execute("Showcase").ok);
    CHECK(editor.windowCount() == 2);
    CHECK_FALSE(editor.currentText());
    const Theme th;
    const auto m = makeCellMetrics(th, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(th, m, dl);
    editor.frame(c, 1280, 600);
    type(editor, "jjj"); // scrolls, nothing reaches a text view
    type(editor, ":q<CR>");
    CHECK(editor.windowCount() == 1);
    CHECK(editor.currentText());
}

TEST_CASE("editor: the explorer stays at the left through every window command") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    REQUIRE(editor.explore().ok);
    f.draw(editor);
    checkExplorer(editor);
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
        checkExplorer(editor);
    }
    keys(editor, f, "<C-w>t");
    CHECK(editor.isExplorer(editor.focusedWindow()));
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
    REQUIRE(editor.windowCount() == 3);
    CHECK_FALSE(editor.isExplorer(editor.focusedWindow()));
    CHECK(editor.currentText());
    checkExplorer(editor);
    CHECK(rect(editor, editor.focusedWindow()).rows == rect(editor, text).rows); // side by side
}

TEST_CASE("editor: one window besides the explorer always stays") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    REQUIRE(editor.explore(std::string{}, false).ok);
    f.draw(editor);
    keys(editor, f, "<C-w>c");
    CHECK(editor.windowCount() == 2);
    CHECK(editor.input().message().message.starts_with("E444"));
    keys(editor, f, "<C-w>h<C-w>o"); // from the explorer: keeps it and the text window
    CHECK(editor.windowCount() == 2);
    keys(editor, f, "<C-w>c"); // closing the explorer is fine
    CHECK(editor.windowCount() == 1);
    CHECK(editor.currentText());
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
    CHECK(editor.focusedWindow() == order[0].id);
    keys(editor, f, "<C-w>b");
    CHECK(editor.focusedWindow() == order[2].id);
    keys(editor, f, "<C-w>p");
    CHECK(editor.focusedWindow() == order[0].id);
    keys(editor, f, "<C-w>w");
    CHECK(editor.focusedWindow() == order[1].id);
    keys(editor, f, "3<C-w>w");
    CHECK(editor.focusedWindow() == order[2].id);
    keys(editor, f, "<C-w>W<C-w>t<C-w>b"); // previous is order[0] now... then t, b
    keys(editor, f, "<C-w>t");             // previous = order[2]
    keys(editor, f, "<C-w>c");             // back to the previous window, not a neighbour
    CHECK(editor.focusedWindow() == order[2].id);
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
    CHECK(editor.focusedWindow() == 1);
    CHECK(editor.windowCount() == 2);
}

TEST_CASE("editor: resize with <C-w> < > + - | _ = and :resize / :vertical resize") {
    Editor editor("");
    Frame f;
    f.draw(editor);
    keys(editor, f, "<C-w>v");
    const WindowId w = editor.focusedWindow();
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
    const WindowId top = editor.focusedWindow();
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
    const int cw = f.m.cellW(), ch = f.m.cellH();
    const int top = menuBarHeight(f.theme, f.m);
    const CellRect r = rect(editor, right);
    MouseEvent click{MouseEvent::Kind::Down, (r.col + 2) * cw, top + (r.row + 2) * ch, MouseButton::Left};
    editor.mouse(click, 0);
    CHECK(editor.focusedWindow() == right);
    // Drag the separator 6 columns left: the right window grows by 6.
    const auto sep = editor.layout().separators.at(0).rect; // a copy: mouse events relayout
    const int y = top + 3 * ch;
    editor.mouse({MouseEvent::Kind::Down, sep.col * cw + 1, y, MouseButton::Left}, 0);
    editor.mouse({MouseEvent::Kind::Move, (sep.col - 6) * cw + 1, y}, 0);
    f.draw(editor);
    editor.mouse({MouseEvent::Kind::Up, (sep.col - 6) * cw + 1, y, MouseButton::Left}, 0);
    CHECK(rect(editor, right).cols == r.cols + 6);
    CHECK(editor.focusedWindow() == right); // a drag doesn't change focus
}

TEST_CASE("editor: a leader held past the which-key delay opens the popup; keys run mappings") {
    Editor editor("");
    editor.key(KeyEvent{U' '}, 1000);
    CHECK_FALSE(editor.whichKey().open);
    CHECK(editor.nextDeadline(Theme{}, 1000) <= 1000 + kWhichKeyDelayMs);
    editor.tick(1000 + kWhichKeyDelayMs);
    REQUIRE(editor.whichKey().open);
    CHECK(editor.input().pendingKeys().empty()); // the timeout no longer runs
    editor.tick(5000);
    CHECK(editor.whichKey().open);
    // A quick typist never sees it.
    editor.key(KeyEvent{key::kEscape}, 5000);
    CHECK_FALSE(editor.whichKey().open);
    editor.key(KeyEvent{U' '}, 6000);
    editor.key(KeyEvent{U'e'}, 6100); // <leader>e: the explorer
    CHECK_FALSE(editor.whichKey().open);
    CHECK(editor.files() != nullptr);
    // Running a key from the popup.
    editor.key(KeyEvent{U' '}, 7000);
    editor.tick(7000 + kWhichKeyDelayMs);
    REQUIRE(editor.whichKey().open);
    editor.key(KeyEvent{U'e'}, 7400);
    CHECK_FALSE(editor.whichKey().open);
}

TEST_CASE("editor: which key walks into <C-w> and back up with <BS>") {
    Editor editor("");
    REQUIRE(editor.input().execute("WhichKey <C-w>").ok);
    REQUIRE(editor.whichKey().open);
    bool hasSplit = false;
    for (const auto& i : editor.whichKey().items) {
        hasSplit = hasSplit || i.key == "s";
    }
    CHECK(hasSplit);
    editor.key(KeyEvent{key::kBackspace}, 0);
    CHECK_FALSE(editor.whichKey().open);
}

} // namespace kr::ui::sandbox
