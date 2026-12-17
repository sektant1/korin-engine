#include "vimkorin/sdl3/platform.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace vimkorin::sdl3 {

int integer_scale(SDL_Window* window) {
    const float s = SDL_GetWindowDisplayScale(window);
    return std::clamp(static_cast<int>(std::lround(s > 0.0f ? s : 1.0f)), 1, 3);
}

std::optional<KeyEvent> translate_key(const SDL_Event& event) {
    if (event.type != SDL_EVENT_KEY_DOWN) return std::nullopt;
    const SDL_Keycode k = event.key.key;
    KeyEvent ev;
    const SDL_Keymod m = event.key.mod;
    if (m & SDL_KMOD_CTRL)  ev.mods |= mod_ctrl;
    if (m & SDL_KMOD_SHIFT) ev.mods |= mod_shift;
    if (m & SDL_KMOD_ALT)   ev.mods |= mod_alt;
    if (m & SDL_KMOD_GUI)   ev.mods |= mod_super;
    switch (k) {
        case SDLK_ESCAPE:    ev.key = key::escape; return ev;
        case SDLK_RETURN:    ev.key = key::enter; return ev;
        case SDLK_TAB:       ev.key = key::tab; return ev;
        case SDLK_BACKSPACE: ev.key = key::backspace; return ev;
        case SDLK_LEFT:      ev.key = key::left; return ev;
        case SDLK_RIGHT:     ev.key = key::right; return ev;
        case SDLK_UP:        ev.key = key::up; return ev;
        case SDLK_DOWN:      ev.key = key::down; return ev;
        default: break;
    }
    // Printable keys: the code point the key types with Shift applied, from the
    // keyboard layout (':' rather than Shift+';'). Shift is then part of the key, so
    // it is dropped from the mods. Ctrl chords keep the unshifted letter (<C-w>).
    if (k >= 0x20 && k != SDLK_DELETE && !(k & SDLK_SCANCODE_MASK)) {
        SDL_Keycode typed = k;
        if ((m & SDL_KMOD_SHIFT) && !(m & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
            typed = SDL_GetKeyFromScancode(event.key.scancode, SDL_KMOD_SHIFT, false);
            if (typed < 0x20 || typed == SDLK_DELETE || (typed & SDLK_SCANCODE_MASK)) typed = k;
            ev.mods &= static_cast<std::uint8_t>(~mod_shift);
        }
        ev.key = static_cast<char32_t>(typed);
        return ev;
    }
    return std::nullopt;
}

}  // namespace vimkorin::sdl3
