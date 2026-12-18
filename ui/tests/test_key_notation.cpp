#include <doctest/doctest.h>

#include "vimkorin/key_notation.hpp"

using namespace vimkorin;

TEST_CASE("key_notation: printable, named and modified keys") {
    CHECK(key_notation({U'a'}) == "a");
    CHECK(key_notation({U':'}) == ":");
    CHECK(key_notation({U'~'}) == "~");
    CHECK(key_notation({U'<'}) == "<lt>");
    CHECK(key_notation({U' '}) == "<Space>");
    CHECK(key_notation({U'é'}) == "é");
    CHECK(key_notation({key::enter}) == "<CR>");
    CHECK(key_notation({key::escape}) == "<Esc>");
    CHECK(key_notation({key::backspace}) == "<BS>");
    CHECK(key_notation({key::tab}) == "<Tab>");
    CHECK(key_notation({key::up}) == "<Up>");
    CHECK(key_notation({U'w', mod_ctrl}) == "<C-w>");
    CHECK(key_notation({U'x', mod_alt}) == "<M-x>");
    CHECK(key_notation({U'w', mod_ctrl | mod_alt}) == "<C-M-w>");
    CHECK(key_notation({key::enter, mod_ctrl}) == "<C-CR>");
    CHECK(key_notation({key::f(1)}) == "<F1>");
    CHECK(key_notation({key::f(10)}) == "<F10>");
    CHECK(key_notation({key::f(12)}) == "<F12>");
}

TEST_CASE("parse_keys: round trip and vim spellings") {
    const auto k = parse_keys(":BuildGame<CR>");
    REQUIRE(k.size() == 11);
    CHECK(k.front() == KeyEvent{U':'});
    CHECK(k.back() == KeyEvent{key::enter});
    CHECK(keys_notation(k) == ":BuildGame<CR>");

    CHECK(parse_keys("<C-w>h") == std::vector<KeyEvent>{{U'w', mod_ctrl}, {U'h'}});
    CHECK(parse_keys("<c-W>") == std::vector<KeyEvent>{{U'w', mod_ctrl}});
    CHECK(parse_keys("<cr><esc><bs><space><lt>") ==
          std::vector<KeyEvent>{{key::enter}, {key::escape}, {key::backspace}, {U' '}, {U'<'}});
    CHECK(parse_keys("<Enter><Return>") == std::vector<KeyEvent>{{key::enter}, {key::enter}});
    CHECK(parse_keys("<leader>b", U' ') == std::vector<KeyEvent>{{U' '}, {U'b'}});
    CHECK(parse_keys("<Leader>b") == std::vector<KeyEvent>{{U'\\'}, {U'b'}});
    CHECK(parse_keys("é") == std::vector<KeyEvent>{{U'é'}});
    CHECK(parse_keys("<f1><F10><F12>") ==
          std::vector<KeyEvent>{{key::f(1)}, {key::f(10)}, {key::f(12)}});
}

TEST_CASE("parse_keys: a '<' that is not a key name is literal") {
    CHECK(parse_keys("a<b") == std::vector<KeyEvent>{{U'a'}, {U'<'}, {U'b'}});
    CHECK(parse_keys("<nope>") == parse_keys("<lt>nope>"));
    CHECK(parse_keys("<") == std::vector<KeyEvent>{{U'<'}});
    CHECK(parse_keys("").empty());
}
