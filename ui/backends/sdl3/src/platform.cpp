#include "vimkorin/sdl3/platform.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace vimkorin::sdl3 {

int integer_scale(SDL_Window* window) {
    const float s = SDL_GetWindowDisplayScale(window);
    return std::clamp(static_cast<int>(std::lround(s > 0.0f ? s : 1.0f)), 1, 3);
}

}  // namespace vimkorin::sdl3
