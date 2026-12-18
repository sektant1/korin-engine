#include "korin/ui/sdl3/input_router.h"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("SDL input: finder holds the key release after closing over play mode") {
    Editor editor;
    REQUIRE(editor.start().ok);
    editor.set_game_texture(1, 800, 600);
    editor.game_view().set_playing(true);
    REQUIRE(editor.show_workspace_tab("GameView").ok);
    REQUIRE(editor.open_finder().ok);
    sdl3::InputRouter router(editor, nullptr);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_ESCAPE;
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    CHECK(router.process_event(event, 1) == InputTarget::editor);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.process_event(event, 2) == InputTarget::editor);
}

TEST_CASE("SDL input: key release follows the owner of the press across workspace switches") {
    Editor editor;
    sdl3::InputRouter router(editor, nullptr);
    editor.set_game_texture(1, 800, 600);
    editor.game_view().set_playing(true);
    REQUIRE(editor.show_workspace_tab("GameView").ok);
    editor.draw(960, 600, 0);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_W;
    event.key.scancode = SDL_SCANCODE_W;
    CHECK(router.process_event(event, 1) == InputTarget::game);
    REQUIRE(editor.show_workspace_tab("Editor").ok);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.process_event(event, 2) == InputTarget::game);
    event.type = SDL_EVENT_KEY_DOWN;
    CHECK(router.process_event(event, 3) == InputTarget::editor);
    REQUIRE(editor.show_workspace_tab("GameView").ok);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.process_event(event, 4) == InputTarget::editor);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_LSHIFT;
    event.key.scancode = SDL_SCANCODE_LSHIFT;
    CHECK(router.process_event(event, 5) == InputTarget::game);
    event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    CHECK(router.process_event(event, 6) == InputTarget::ignored);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.process_event(event, 7) == InputTarget::ignored);
    event.type = SDL_EVENT_QUIT;
    CHECK(router.process_event(event, 8) == InputTarget::ignored);
}
