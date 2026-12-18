#pragma once

#include <vimkorin/editor.hpp>
#include <vimkorin/sdl3/platform.hpp>

#include <map>

namespace vimkorin::sdl3 {

class InputRouter {
public:
    InputRouter(Editor& editor, SDL_Window* window) : editor_(editor), window_(window) {}
    InputTarget process_event(const SDL_Event&, std::int64_t now_ms);

private:
    Editor& editor_;
    SDL_Window* window_;
    std::map<int, InputTarget> keys_;
};

}
