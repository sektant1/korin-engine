// vim-korin SDL3 platform backend: display scale and input translation.
// The host owns the SDL window and event loop; these functions only read from it.
#pragma once

#include "vimkorin/clipboard.hpp"
#include "vimkorin/input.hpp"

#include <optional>

struct SDL_Window;
union SDL_Event;

namespace vimkorin::sdl3 {

// Integer UI scale (1x, 2x, 3x) from the window's display content scale (guide 4.4).
int integer_scale(SDL_Window* window);

// SDL_EVENT_KEY_DOWN -> KeyEvent. Other events, and keys vim-korin doesn't know yet,
// give nullopt. Letters are reported lowercase; Shift is in `mods`.
std::optional<KeyEvent> translate_key(const SDL_Event& event);

// Mouse motion, button and wheel events -> MouseEvent, in physical pixels (the window
// position times its pixel density). Other events give nullopt.
std::optional<MouseEvent> translate_mouse(const SDL_Event& event, SDL_Window* window);

// The system clipboard through SDL (for Workspace::set_clipboard).
Clipboard clipboard();

}  // namespace vimkorin::sdl3
