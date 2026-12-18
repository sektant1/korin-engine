#include "korin/ui/file_tree.h"

#include <doctest/doctest.h>
#include <fstream>
#include <random>
#include <string>

using namespace kr::ui;
namespace fs = std::filesystem;

namespace {
// A throwaway project folder:
//   assets/ground.png  scripts/camera.lua  scripts/Player.lua  scripts/sub/x.lua
//   .git/HEAD  project.lua  README.md
struct TempProject {
    fs::path root;

    TempProject() {
        root = fs::temp_directory_path() / ("korin_ui_file_tree_" + std::to_string(std::random_device{}()));
        for (const char* f : {"assets/ground.png",
                              "scripts/camera.lua",
                              "scripts/Player.lua",
                              "scripts/sub/x.lua",
                              ".git/HEAD",
                              "project.lua",
                              "README.md"}) {
            fs::create_directories((root / f).parent_path());
            std::ofstream(root / f) << "x";
        }
    }

    ~TempProject() { fs::remove_all(root); }
};

std::vector<std::string> names(const FileTree& t) {
    std::vector<std::string> out;
    for (const auto& i : t.view().items) {
        out.push_back(std::string(i.depth * 2, ' ') + i.name);
    }
    return out;
}

KeyEvent k(char32_t c) {
    return {c, mod_none};
}
} // namespace

TEST_CASE("file tree: folders first, sorted ignoring case, hidden left out, closed") {
    TempProject p;
    FileTree t(p.root);
    CHECK(names(t) == std::vector<std::string>{"assets/", "scripts/", "project.lua", "README.md"});
    CHECK(t.view().items[0].folder);
    CHECK_FALSE(t.view().items[0].open);
    CHECK(t.path(2) == p.root / "project.lua");
    CHECK(t.find(p.root / "scripts") == 1);

    FileTree all(p.root, {.show_hidden = true});
    CHECK(all.view().items.front().name == ".git/");
}

TEST_CASE("file tree: opening a folder reads it, and the cursor follows its item") {
    TempProject p;
    FileTree t(p.root);
    t.view().cursor = 1; // scripts/
    t.view().active = 3; // README.md
    CHECK(t.key(k(U'l')).handled);
    CHECK(names(t) ==
          std::vector<std::string>{
              "assets/", "scripts/", "  sub/", "  camera.lua", "  Player.lua", "project.lua", "README.md"});
    CHECK(t.view().cursor == 1);
    CHECK(t.view().active == 6); // still README.md
    t.key(k(U'l'));              // step in
    CHECK(t.path(t.view().cursor) == p.root / "scripts" / "sub");
}

TEST_CASE("file tree: <CR> on a file reports its path") {
    TempProject p;
    FileTree t(p.root);
    t.view().cursor = 2;
    const auto r = t.key(k(key::enter));
    REQUIRE(r.opened);
    CHECK(*r.opened == p.root / "project.lua");
    CHECK(t.view().active == 2);
}

TEST_CASE("file tree: refresh sees new files and keeps open folders, cursor, active, dirty") {
    TempProject p;
    FileTree t(p.root);
    t.view().cursor = 1;
    t.key(k(U'l')); // open scripts/
    const int player = t.find(p.root / "scripts" / "Player.lua");
    t.view().cursor = player;
    t.view().active = player;
    t.set_dirty(p.root / "scripts" / "Player.lua", true);

    std::ofstream(p.root / "scripts" / "aaa.lua") << "x";
    fs::remove(p.root / "README.md");
    t.refresh();
    CHECK(names(t) ==
          std::vector<std::string>{
              "assets/", "scripts/", "  sub/", "  aaa.lua", "  camera.lua", "  Player.lua", "project.lua"});
    const int now = t.find(p.root / "scripts" / "Player.lua");
    CHECK(t.view().cursor == now);
    CHECK(t.view().active == now);
    CHECK(t.view().items[static_cast<std::size_t>(now)].dirty);
}

TEST_CASE("file tree: a missing root is an empty tree, not an error") {
    FileTree t("/nonexistent/korin_ui/dir");
    CHECK(t.view().items.empty());
    CHECK_FALSE(t.key(k(U'j')).handled);
}

TEST_CASE("file tree: zR reads every folder, zM closes them, / finds read files") {
    TempProject p;
    FileTree t(p.root);
    t.key(k(U'z'));
    t.key(k(U'R'));
    CHECK(names(t) == std::vector<std::string>{"assets/",
                                               "  ground.png",
                                               "scripts/",
                                               "  sub/",
                                               "    x.lua",
                                               "  camera.lua",
                                               "  Player.lua",
                                               "project.lua",
                                               "README.md"});
    for (const auto& i : t.view().items) {
        CHECK((!i.folder || i.open));
    }
    t.view().cursor = 4; // x.lua
    t.key(k(U'z'));
    t.key(k(U'M'));
    CHECK(t.view().cursor == 2); // scripts/, its top-level folder
    for (const auto& i : t.view().items) {
        CHECK_FALSE(i.open);
    }
    for (char32_t c : std::u32string(U"/x.l")) {
        t.key(k(c));
    }
    CHECK(t.path(t.view().cursor) == p.root / "scripts" / "sub" / "x.lua");
    t.key(k(key::enter));
    CHECK(t.view().items[2].open); // revealed
    CHECK(t.view().items[3].open);
}
