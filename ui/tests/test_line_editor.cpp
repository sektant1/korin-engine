#include "korin/ui/key_notation.h"
#include "korin/ui/line_editor.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
void type(LineEditor& e, std::string_view keys) {
    for (const auto& k : parseKeys(keys)) {
        e.handle(k);
    }
}
} // namespace

TEST_CASE("typing, cursor movement and backspace") {
    LineEditor e;
    type(e, "vsp");
    CHECK(e.text() == "vsp");
    CHECK(e.cursor() == 3);
    type(e, "<Left><Left>X");
    CHECK(e.text() == "vXsp");
    CHECK(e.cursor() == 2);
    type(e, "<BS><BS>");
    CHECK(e.text() == "sp");
    CHECK(e.cursor() == 0);
    type(e, "<BS><Left>"); // at the start: nothing happens
    CHECK(e.text() == "sp");
    type(e, "<Right><Right><Right>");
    CHECK(e.cursor() == 2);
}

TEST_CASE("cursor counts code points, not bytes") {
    LineEditor e;
    type(e, "é~<lt>");
    CHECK(e.text() == "é~<");
    CHECK(e.cursor() == 3);
    type(e, "<Left><Left><BS>");
    CHECK(e.text() == "~<");
}

TEST_CASE("handle reports which keys it consumed") {
    LineEditor e;
    CHECK(e.handle({U'a'}));
    CHECK(e.handle({key::kBackspace}));
    CHECK_FALSE(e.handle({key::kEnter}));
    CHECK_FALSE(e.handle({key::kEscape}));
    CHECK_FALSE(e.handle({U'w', ModCtrl}));
}

TEST_CASE("history: up/down walk entries, the draft comes back") {
    LineEditor e;
    for (auto s : {"echo 1", "echo 2"}) {
        e.set(s);
        e.commit();
    }
    CHECK(e.text().empty());
    type(e, "dra");
    type(e, "<Up>");
    CHECK(e.text() == "echo 2");
    CHECK(e.cursor() == 6);
    type(e, "<Up><Up>"); // stops at the oldest
    CHECK(e.text() == "echo 1");
    type(e, "<Down>");
    CHECK(e.text() == "echo 2");
    type(e, "<Down>");
    CHECK(e.text() == "dra");
}

TEST_CASE("commit skips empty lines and repeats of the last entry") {
    LineEditor e;
    e.set("a");
    e.commit();
    e.set("a");
    e.commit();
    e.commit(); // empty
    type(e, "<Up>");
    CHECK(e.text() == "a");
    type(e, "<Up>");
    CHECK(e.text() == "a");
    type(e, "<Down>");
    CHECK(e.text().empty());
}
