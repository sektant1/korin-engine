#include "korin/ui/sdl3/platform.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace kr::ui::sdl3 {

int integerScale(SDL_Window* window) {
    const float s = SDL_GetWindowDisplayScale(window);
    return std::clamp(static_cast<int>(std::lround(s > 0.0f ? s : 1.0f)), 1, 3);
}

Clipboard clipboard() {
    return {[] {
                std::string text;
                if (char* s = SDL_GetClipboardText()) {
                    text = s;
                    SDL_free(s);
                }
                return text;
            },
            [](std::string_view text) { SDL_SetClipboardText(std::string(text).c_str()); }};
}

std::optional<KeyEvent> translateKey(const SDL_Event& event) {
    if (event.type != SDL_EVENT_KEY_DOWN) {
        return std::nullopt;
    }
    const SDL_Keycode k = event.key.key;
    KeyEvent ev;
    const SDL_Keymod m = event.key.mod;
    if (m & SDL_KMOD_CTRL) {
        ev.mods |= ModCtrl;
    }
    if (m & SDL_KMOD_SHIFT) {
        ev.mods |= ModShift;
    }
    if (m & SDL_KMOD_ALT) {
        ev.mods |= ModAlt;
    }
    if (m & SDL_KMOD_GUI) {
        ev.mods |= ModSuper;
    }
    switch (k) {
    case SDLK_ESCAPE:
        ev.key = key::kEscape;
        return ev;
    case SDLK_RETURN:
        ev.key = key::kEnter;
        return ev;
    case SDLK_TAB:
        ev.key = key::kTab;
        return ev;
    case SDLK_BACKSPACE:
        ev.key = key::kBackspace;
        return ev;
    case SDLK_LEFT:
        ev.key = key::kLeft;
        return ev;
    case SDLK_RIGHT:
        ev.key = key::kRight;
        return ev;
    case SDLK_UP:
        ev.key = key::kUp;
        return ev;
    case SDLK_DOWN:
        ev.key = key::kDown;
        return ev;
    case SDLK_F1:
    case SDLK_F2:
    case SDLK_F3:
    case SDLK_F4:
    case SDLK_F5:
    case SDLK_F6:
    case SDLK_F7:
    case SDLK_F8:
    case SDLK_F9:
    case SDLK_F10:
    case SDLK_F11:
    case SDLK_F12:
        ev.key = key::f(static_cast<int>(k - SDLK_F1) + 1);
        return ev;
    default:
        break;
    }
    // Printable keys: the code point the key types with Shift applied, from the
    // keyboard layout (':' rather than Shift+';'). Shift is then part of the key, so
    // it is dropped from the mods. Ctrl chords keep the unshifted letter (<C-w>).
    if (k >= 0x20 && k != SDLK_DELETE && !(k & SDLK_SCANCODE_MASK)) {
        SDL_Keycode typed = k;
        if ((m & SDL_KMOD_SHIFT) && !(m & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
            typed = SDL_GetKeyFromScancode(event.key.scancode, SDL_KMOD_SHIFT, false);
            if (typed < 0x20 || typed == SDLK_DELETE || (typed & SDLK_SCANCODE_MASK)) {
                typed = k;
            }
            ev.mods &= static_cast<std::uint8_t>(~ModShift);
        }
        ev.key = static_cast<char32_t>(typed);
        return ev;
    }
    return std::nullopt;
}

std::optional<MouseEvent> translateMouse(const SDL_Event& event, SDL_Window* window) {
    const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
    auto px = [&](float v) { return static_cast<int>(std::floor(v * (density > 0.0f ? density : 1.0f))); };
    auto button = [](Uint8 b) {
        switch (b) {
        case SDL_BUTTON_LEFT:
            return MouseButton::Left;
        case SDL_BUTTON_MIDDLE:
            return MouseButton::Middle;
        case SDL_BUTTON_RIGHT:
            return MouseButton::Right;
        default:
            return MouseButton::None;
        }
    };
    MouseEvent ev;
    const SDL_Keymod m = SDL_GetModState();
    if (m & SDL_KMOD_CTRL) {
        ev.mods |= ModCtrl;
    }
    if (m & SDL_KMOD_SHIFT) {
        ev.mods |= ModShift;
    }
    if (m & SDL_KMOD_ALT) {
        ev.mods |= ModAlt;
    }
    if (m & SDL_KMOD_GUI) {
        ev.mods |= ModSuper;
    }
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        ev.kind = MouseEvent::Kind::Move;
        ev.x = px(event.motion.x);
        ev.y = px(event.motion.y);
        return ev;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        ev.kind = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? MouseEvent::Kind::Down : MouseEvent::Kind::Up;
        ev.x = px(event.button.x);
        ev.y = px(event.button.y);
        ev.button = button(event.button.button);
        if (ev.button == MouseButton::None) {
            return std::nullopt;
        }
        return ev;
    case SDL_EVENT_MOUSE_WHEEL: {
        ev.kind = MouseEvent::Kind::Wheel;
        ev.x = px(event.wheel.mouse_x);
        ev.y = px(event.wheel.mouse_y);
        const float dy = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
        ev.wheel = dy > 0 ? 1 : dy < 0 ? -1 : 0;
        if (ev.wheel == 0) {
            return std::nullopt;
        }
        return ev;
    }
    default:
        return std::nullopt;
    }
}

} // namespace kr::ui::sdl3
