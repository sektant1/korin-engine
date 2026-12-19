#include "korin/ui/sdl3/input_router.h"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

using namespace kr::ui;

TEST_CASE("SDL input: finder holds the key release after closing over play mode") {
    Editor editor;
    REQUIRE(editor.start().ok);
    editor.setGameTexture(1, 800, 600);
    editor.gameView().setPlaying(true);
    REQUIRE(editor.showWorkspaceTab("GameView").ok);
    REQUIRE(editor.openFinder().ok);
    sdl3::InputRouter router(editor, nullptr);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_ESCAPE;
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    CHECK(router.processEvent(event, 1) == InputTarget::Editor);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.processEvent(event, 2) == InputTarget::Editor);
}

TEST_CASE("SDL input: key release follows the owner of the press across workspace switches") {
    Editor editor;
    sdl3::InputRouter router(editor, nullptr);
    editor.setGameTexture(1, 800, 600);
    editor.gameView().setPlaying(true);
    REQUIRE(editor.showWorkspaceTab("GameView").ok);
    editor.draw(960, 600, 0);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_W;
    event.key.scancode = SDL_SCANCODE_W;
    CHECK(router.processEvent(event, 1) == InputTarget::Game);
    REQUIRE(editor.showWorkspaceTab("Editor").ok);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.processEvent(event, 2) == InputTarget::Game);
    event.type = SDL_EVENT_KEY_DOWN;
    CHECK(router.processEvent(event, 3) == InputTarget::Editor);
    REQUIRE(editor.showWorkspaceTab("GameView").ok);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.processEvent(event, 4) == InputTarget::Editor);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_LSHIFT;
    event.key.scancode = SDL_SCANCODE_LSHIFT;
    CHECK(router.processEvent(event, 5) == InputTarget::Game);
    event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    CHECK(router.processEvent(event, 6) == InputTarget::Ignored);
    event.type = SDL_EVENT_KEY_UP;
    CHECK(router.processEvent(event, 7) == InputTarget::Ignored);
    event.type = SDL_EVENT_QUIT;
    CHECK(router.processEvent(event, 8) == InputTarget::Ignored);
}
