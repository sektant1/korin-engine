#include <doctest/doctest.h>
#include "editor.hpp"
#include "vimkorin/key_notation.hpp"
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

using namespace vimkorin;

namespace {
void type(Editor& editor, std::string_view keys) {
    for (auto key : parse_keys(keys)) editor.key(key, 0);
    editor.tick(0);
}
}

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
    CHECK(text->state().grid.cells[4].text == "t");  // after the 4-cell number gutter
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

#include <chrono>
#include <thread>

TEST_CASE("editor: resizing to the window keeps text Neovim does not resend") {
    const fs::path dir = fs::temp_directory_path() / "vimkorin_editor_resize";
    fs::create_directories(dir);
    const fs::path file = dir / "player.lua";
    std::ofstream(file) << "function Player:on_update(dt)\n  local speed = 1\nend\n";
    Editor editor("", file.string());
    const Theme th;
    const auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    auto frame = [&] {
        DrawList dl;
        Canvas c(th, m, dl);
        editor.build_frame(c, 1280, 600);
    };
    auto row = [&](int r) {
        const auto& g = editor.current_text()->state().grid;
        std::string out;
        for (int c = 4; c < g.cols; ++c) out += g.cells[static_cast<std::size_t>(r * g.cols + c)].text;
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
    CHECK(g.cells[static_cast<std::size_t>(3 * g.cols)].text == "~");  // past the end, no number
    fs::remove_all(dir);
}

TEST_CASE("editor: <leader>? opens the keymap popup, which takes keys until q") {
    Editor editor("");  // no config: the default leader, Space
    type(editor, "<Space>?");
    REQUIRE(editor.key_help().open);
    bool has_window = false, has_self = false;
    for (const auto& e : editor.key_help().entries) {
        has_window = has_window || (e.keys == "<C-h>" && e.desc == "focus window");
        has_self = has_self || (e.keys == "<Space>?" && e.desc == "show all keymaps");
    }
    CHECK(has_window);
    CHECK(has_self);
    type(editor, "ix");  // swallowed by the popup: no INSERT, no text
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
        root = fs::temp_directory_path() / ("vimkorin_explorer_" + std::to_string(::getpid()));
        fs::create_directories(root / "scripts");
        std::ofstream(root / "scripts" / "camera.lua") << "-- camera\n";
        std::ofstream(root / "player.lua") << "-- player\n";
    }
    ~TempDir() { fs::remove_all(root); }
};
}  // namespace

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
    REQUIRE(editor.explore(d.root.string()).ok);
    REQUIRE(editor.input().execute("only!").ok);  // from the explorer: the text window goes
    CHECK(editor.window_count() == 1);
    type(editor, "G<CR>");
    CHECK(editor.window_count() == 2);
    REQUIRE(editor.current_text());
    CHECK(editor.current_text()->state().path.ends_with("player.lua"));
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
    editor.build_frame(c, 1280, 600);
    type(editor, "jjj");          // scrolls, nothing reaches a text view
    type(editor, ":q<CR>");
    CHECK(editor.window_count() == 1);
    CHECK(editor.current_text());
}
