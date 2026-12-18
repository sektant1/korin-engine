#include <doctest/doctest.h>
#include <vimkorin/glfw/input_router.hpp>
#include <GLFW/glfw3.h>

using namespace vimkorin;

// GLFW is never initialized here: glfwGetKeyName gives nothing and the router falls
// back to the US characters GLFW_KEY_* codes are made of.

TEST_CASE("GLFW input: named keys, mods and the scale without a window") {
    CHECK(glfw::named_key(GLFW_KEY_ESCAPE) == key::escape);
    CHECK(glfw::named_key(GLFW_KEY_KP_ENTER) == key::enter);
    CHECK(glfw::named_key(GLFW_KEY_F10) == key::f(10));
    CHECK_FALSE(glfw::named_key(GLFW_KEY_A));
    CHECK(glfw::translate_mods(GLFW_MOD_CONTROL | GLFW_MOD_SHIFT) == (mod_ctrl | mod_shift));
    CHECK(glfw::integer_scale(nullptr) == 1);
}

TEST_CASE("GLFW input: a printable key routes on press; its char callback is not routed twice") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    CHECK(input.key(GLFW_KEY_SEMICOLON, 39, GLFW_PRESS, GLFW_MOD_SHIFT, 1) == InputTarget::ignored);
    CHECK(input.character(':', 1) == InputTarget::editor);  // Shift+; typed ':'
    CHECK(editor.input().mode() == Mode::command);
    CHECK(input.key(GLFW_KEY_SEMICOLON, 39, GLFW_RELEASE, GLFW_MOD_SHIFT, 2) == InputTarget::editor);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, 0, 3) == InputTarget::editor);
    CHECK(input.character('w', 3) == InputTarget::ignored);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_RELEASE, 0, 4) == InputTarget::editor);
    CHECK(input.key(GLFW_KEY_Q, 24, GLFW_PRESS, GLFW_MOD_SHIFT, 5) == InputTarget::editor);
    CHECK(input.character('Q', 5) == InputTarget::ignored);
    CHECK(editor.input().command_line().text() == "wQ");
    CHECK(input.key(GLFW_KEY_ESCAPE, 9, GLFW_PRESS, 0, 6) == InputTarget::editor);
    CHECK(editor.input().mode() == Mode::normal);
}

TEST_CASE("GLFW input: play mode hands keys to the game; releases follow the press") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    editor.set_game_texture(1, 800, 600);
    editor.game_view().set_playing(true);
    REQUIRE(editor.show_workspace_tab("GameView").ok);
    editor.draw(960, 600, 0);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, 0, 1) == InputTarget::game);
    CHECK(input.character('w', 1) == InputTarget::ignored);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_REPEAT, 0, 2) == InputTarget::game);
    REQUIRE(editor.show_workspace_tab("Editor").ok);
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_RELEASE, 0, 3) == InputTarget::game);
    REQUIRE(editor.show_workspace_tab("GameView").ok);
    CHECK(input.key(GLFW_KEY_LEFT_SHIFT, 50, GLFW_PRESS, 0, 4) == InputTarget::game);
    input.focus(false);
    CHECK(input.key(GLFW_KEY_LEFT_SHIFT, 50, GLFW_RELEASE, 0, 5) == InputTarget::ignored);
}

TEST_CASE("GLFW input: Ctrl chords keep the unshifted letter") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    // <C-w> starts a window command: the editor takes it and waits for the next key.
    CHECK(input.key(GLFW_KEY_W, 25, GLFW_PRESS, GLFW_MOD_CONTROL, 1) == InputTarget::editor);
    CHECK(input.key(GLFW_KEY_V, 55, GLFW_PRESS, 0, 2) == InputTarget::editor);
    CHECK(input.character('v', 2) == InputTarget::ignored);
}

TEST_CASE("GLFW input: mouse in physical pixels; the release goes where the press went") {
    Editor editor;
    glfw::InputRouter input(editor, nullptr);
    editor.draw(960, 600, 0);
    CHECK(input.cursor(400.7, 300.2, 1) != InputTarget::game);
    const auto down = input.button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0, 2);
    CHECK(input.button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0, 3) == down);
    CHECK(input.button(GLFW_MOUSE_BUTTON_4, GLFW_PRESS, 0, 4) == InputTarget::ignored);
    CHECK(input.scroll(0.0, 0.0, 5) == InputTarget::ignored);
}
