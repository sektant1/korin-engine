#include "korin/ui/glfw/input_router.h"

#include <GLFW/glfw3.h>
#include <doctest/doctest.h>

using namespace kr::ui;

// GLFW is never initialized here: glfwGetKeyName gives nothing and the router falls
// back to the US characters GLFW_KEY_* codes are made of.

TEST_CASE("GLFW input: named keys, mods and the scale without a window") {
    CHECK(glfw::namedKey(GLFW_KEY_ESCAPE) == key::kEscape);
    CHECK(glfw::namedKey(GLFW_KEY_KP_ENTER) == key::kEnter);
    CHECK(glfw::namedKey(GLFW_KEY_F10) == key::f(10));
    CHECK_FALSE(glfw::namedKey(GLFW_KEY_A));
    CHECK(glfw::translateMods(GLFW_MOD_CONTROL | GLFW_MOD_SHIFT) == (ModCtrl | ModShift));
    CHECK(glfw::integerScale(nullptr) == 1);
}

TEST_CASE("GLFW input: a printable key routes on press; its char callback is not routed twice") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    CHECK(input.key(GLFW_KEY_SEMICOLON, 39, GLFW_PRESS, GLFW_MOD_SHIFT, 1) == InputTarget::Ignored);
    CHECK(input.character(':', 1) == InputTarget::Editor); // Shift+; typed ':'
    CHECK(editor.input().mode() == Mode::Command);
    CHECK(input.key(GLFW_KEY_SEMICOLON, 39, GLFW_RELEASE, GLFW_MOD_SHIFT, 2) == InputTarget::Editor);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, 0, 3) == InputTarget::Editor);
    CHECK(input.character('w', 3) == InputTarget::Ignored);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_RELEASE, 0, 4) == InputTarget::Editor);
    CHECK(input.key(GLFW_KEY_Q, 24, GLFW_PRESS, GLFW_MOD_SHIFT, 5) == InputTarget::Editor);
    CHECK(input.character('Q', 5) == InputTarget::Ignored);
    CHECK(editor.input().commandLine().text() == "wQ");
    CHECK(input.key(GLFW_KEY_ESCAPE, 9, GLFW_PRESS, 0, 6) == InputTarget::Editor);
    CHECK(editor.input().mode() == Mode::Normal);
}

TEST_CASE("GLFW input: play mode hands keys to the game; releases follow the press") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    editor.setGameTexture(1, 800, 600);
    editor.gameView().setPlaying(true);
    REQUIRE(editor.showWorkspaceTab("GameView").ok);
    editor.draw(960, 600, 0);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, 0, 1) == InputTarget::Game);
    CHECK(input.character('w', 1) == InputTarget::Ignored);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_REPEAT, 0, 2) == InputTarget::Game);
    REQUIRE(editor.showWorkspaceTab("Editor").ok);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_RELEASE, 0, 3) == InputTarget::Game);
    REQUIRE(editor.showWorkspaceTab("GameView").ok);
    CHECK(input.key(GLFW_KEY_LEFT_SHIFT, 50, GLFW_PRESS, 0, 4) == InputTarget::Game);
    input.focus(false);
    CHECK(input.key(GLFW_KEY_LEFT_SHIFT, 50, GLFW_RELEASE, 0, 5) == InputTarget::Ignored);
}

TEST_CASE("GLFW input: Ctrl chords keep the unshifted letter") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    // <C-w> starts a window command: the editor takes it and waits for the next key.
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, GLFW_MOD_CONTROL, 1) == InputTarget::Editor);
    CHECK(input.key(GLFW_KEY_V, 55, GLFW_PRESS, 0, 2) == InputTarget::Editor);
    CHECK(input.character('v', 2) == InputTarget::Ignored);
}

TEST_CASE("GLFW input: mouse in physical pixels; the release goes where the press went") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    editor.draw(960, 600, 0);
    CHECK(input.cursor(400.7, 300.2, 1) != InputTarget::Game);
    const auto down = input.button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 2);
    CHECK(input.button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0, 3) == down);
    CHECK(input.button(GLFW_MOUSE_BUTTON_4, GLFW_PRESS, 0, 4) == InputTarget::Ignored);
    CHECK(input.scroll(0.0, 0.0, 5) == InputTarget::Ignored);
}
