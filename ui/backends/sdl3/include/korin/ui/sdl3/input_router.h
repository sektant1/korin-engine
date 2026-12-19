#pragma once

#include "korin/ui/editor.h"
#include "korin/ui/sdl3/platform.h"

#include <map>

namespace kr::ui::sdl3 {

class InputRouter {
  public:
    InputRouter(Editor& editor, SDL_Window* window) : m_editor(editor), m_window(window) {}

    InputTarget processEvent(const SDL_Event&, std::int64_t nowMs);

  private:
    Editor& m_editor;
    SDL_Window* m_window;
    std::map<int, InputTarget> m_keys;
};

} // namespace kr::ui::sdl3
