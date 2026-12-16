// vim-korin SDL3 platform backend: display scale and (later) input translation.
// The host owns the SDL window and event loop; these functions only read from it.
#pragma once

struct SDL_Window;

namespace vimkorin::sdl3 {

// Integer UI scale (1x, 2x, 3x) from the window's display content scale (guide 4.4).
int integer_scale(SDL_Window* window);

}  // namespace vimkorin::sdl3
