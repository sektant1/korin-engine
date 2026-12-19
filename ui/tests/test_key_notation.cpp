#include "korin/ui/key_notation.h"

#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("key_notation: printable, named and modified keys") {
    CHECK(keyNotation({U'a'}) == "a");
    CHECK(keyNotation({U':'}) == ":");
    CHECK(keyNotation({U'~'}) == "~");
    CHECK(keyNotation({U'<'}) == "<lt>");
    CHECK(keyNotation({U' '}) == "<Space>");
    CHECK(keyNotation({U'é'}) == "é");
    CHECK(keyNotation({key::kEnter}) == "<CR>");
    CHECK(keyNotation({key::kEscape}) == "<Esc>");
    CHECK(keyNotation({key::kBackspace}) == "<BS>");
    CHECK(keyNotation({key::kTab}) == "<Tab>");
    CHECK(keyNotation({key::kUp}) == "<Up>");
    CHECK(keyNotation({U'w', ModCtrl}) == "<C-w>");
    CHECK(keyNotation({U'x', ModAlt}) == "<M-x>");
    CHECK(keyNotation({U'w', ModCtrl | ModAlt}) == "<C-M-w>");
    CHECK(keyNotation({key::kEnter, ModCtrl}) == "<C-CR>");
    CHECK(keyNotation({key::f(1)}) == "<F1>");
    CHECK(keyNotation({key::f(10)}) == "<F10>");
    CHECK(keyNotation({key::f(12)}) == "<F12>");
}

TEST_CASE("parse_keys: round trip and vim spellings") {
    const auto k = parseKeys(":BuildGame<CR>");
    REQUIRE(k.size() == 11);
    CHECK(k.front() == KeyEvent{U':'});
    CHECK(k.back() == KeyEvent{key::kEnter});
    CHECK(keysNotation(k) == ":BuildGame<CR>");

    CHECK(parseKeys("<C-w>h") == std::vector<KeyEvent>{{U'w', ModCtrl}, {U'h'}});
    CHECK(parseKeys("<c-W>") == std::vector<KeyEvent>{{U'w', ModCtrl}});
    CHECK(parseKeys("<cr><esc><bs><space><lt>") ==
          std::vector<KeyEvent>{{key::kEnter}, {key::kEscape}, {key::kBackspace}, {U' '}, {U'<'}});
    CHECK(parseKeys("<Enter><Return>") == std::vector<KeyEvent>{{key::kEnter}, {key::kEnter}});
    CHECK(parseKeys("<leader>b", U' ') == std::vector<KeyEvent>{{U' '}, {U'b'}});
    CHECK(parseKeys("<Leader>b") == std::vector<KeyEvent>{{U'\\'}, {U'b'}});
    CHECK(parseKeys("é") == std::vector<KeyEvent>{{U'é'}});
    CHECK(parseKeys("<f1><F10><F12>") == std::vector<KeyEvent>{{key::f(1)}, {key::f(10)}, {key::f(12)}});
}

TEST_CASE("parse_keys: a '<' that is not a key name is literal") {
    CHECK(parseKeys("a<b") == std::vector<KeyEvent>{{U'a'}, {U'<'}, {U'b'}});
    CHECK(parseKeys("<nope>") == parseKeys("<lt>nope>"));
    CHECK(parseKeys("<") == std::vector<KeyEvent>{{U'<'}});
    CHECK(parseKeys("").empty());
}
