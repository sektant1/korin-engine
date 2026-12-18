#include "korin/ui/finder.h"

#include <doctest/doctest.h>
using namespace kr::ui;

TEST_CASE("finder: stable fuzzy results, append and wrap") {
    Finder finder;
    REQUIRE(finder.reset({{"slow", "path/logo"}, {"player", "Player"}, {"tie", "Player"}}).ok);
    finder.type(U'p');
    finder.type(U'L');
    CHECK(finder.selected_id() == "player");
    finder.move(1);
    CHECK(finder.selected_id() == "tie");
    finder.move(-1);
    REQUIRE(finder.append({{"extra", "PL"}}).ok);
    CHECK(finder.selected_id() == "player");
    CHECK_FALSE(finder.append({{"player", "Another"}}).ok);
    finder.move(-1);
    CHECK(finder.selected_id() == "slow");
    finder.type(U'猫');
    CHECK(finder.selected_id().empty());
    finder.erase();
    CHECK(finder.selected_id() == "player");
}

TEST_CASE("finder: Alt+number picks a visible row; each row shows its number") {
    Finder finder;
    std::vector<FinderItem> items;
    for (int i = 0; i < 14; ++i) {
        items.push_back({"i" + std::to_string(i), "item " + std::to_string(i)});
    }
    REQUIRE(finder.reset(items).ok);
    CHECK(finder.pick(3)); // before any draw: from the top
    CHECK(finder.selected_id() == "i2");
    CHECK_FALSE(finder.pick(15));

    Theme theme;
    const auto m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas canvas(theme, m, dl);
    finder.move(10); // i12: the list scrolls
    finder.draw(canvas, {0, 0, 1280, 600}, {{"all", "All"}}, 0);
    bool numbered = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd); t && t->utf8 == "0" && t->color == Token::accent) {
            numbered = true;
        }
    }
    CHECK(numbered);
    REQUIRE(finder.pick(1)); // the first visible row, not the first item
    CHECK(finder.selected_id() != "i0");
    REQUIRE(finder.pick(10));
    CHECK(finder.selected_id() == "i12");
    CHECK_FALSE(finder.pick(0));
}

TEST_CASE("finder: paths match the file name first and sort shallow first") {
    Finder finder;
    REQUIRE(finder
                .reset({{"deep", "src/game/player/zzz.txt", "", "", true, 3},
                        {"name", "docs/player.cpp", "", "", true, 2},
                        {"root", "README.md", "", "", true, 1},
                        {"open", "core/main.cpp", "+", "", true, -2}})
                .ok);
    CHECK(finder.selected_id() == "open"); // unsaved document first
    finder.move(1);
    CHECK(finder.selected_id() == "root");
    REQUIRE(finder.append({{"top", "a.txt", "", "", true, 1}}).ok);
    CHECK(finder.selected_id() == "root"); // a selection the user moved stays

    for (char32_t c : std::u32string(U"player")) {
        finder.type(c);
    }
    CHECK(finder.selected_id() == "name"); // in the name beats in the folders
    finder.move(1);
    CHECK(finder.selected_id() == "deep");

    Finder fresh;
    REQUIRE(fresh.reset({{"b", "x/y/b.txt", "", "", true, 3}}).ok);
    REQUIRE(fresh.append({{"a", "a.txt", "", "", true, 1}}).ok);
    CHECK(fresh.selected_id() == "a"); // untouched: the best result stays on top
}

TEST_CASE("finder: rows show the file name, then the folder muted; no > markers") {
    Finder finder;
    REQUIRE(finder.reset({{"1", "docs/specs/design.md", "", "", true, 3}}).ok);
    Theme theme;
    const auto m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas canvas(theme, m, dl);
    finder.draw(
        canvas, {0, 0, 1280, 600}, {{"files", "Files", {}, {}, {{{U'v', mod_ctrl}, "vsplit", {}}}}}, 0);
    std::string row, folder, footer;
    bool marker = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            marker |= t->utf8 == ">" || t->utf8.starts_with(" > ");
            if (t->color == Token::text && t->utf8.size() <= 2) {
                row += t->utf8;
            }
            if (t->color == Token::muted && t->utf8.size() <= 2) {
                folder += t->utf8;
            }
            if (t->utf8.starts_with("Enter open")) {
                footer = t->utf8;
            }
        }
    }
    CHECK_FALSE(marker);
    CHECK(row.find("design.md") != std::string::npos);
    CHECK(folder.find("docs/specs") != std::string::npos);
    CHECK(footer.find("<C-v> vsplit") != std::string::npos);
}
