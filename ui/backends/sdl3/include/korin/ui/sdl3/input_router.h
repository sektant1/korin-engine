#pragma once

#include "korin/ui/editor.h"
#include "korin/ui/sdl3/platform.h"

#include <map>

namespace kr::ui::sdl3 {

class InputRouter {
  public:
    InputRouter(Editor& editor, SDL_Window* window) : editor_(editor), window_(window) {}

    InputTarget process_event(const SDL_Event&, std::int64_t now_ms);

  private:
    Editor& editor_;
    SDL_Window* window_;
    std::map<int, InputTarget> keys_;
};

} // namespace kr::ui::sdl3
