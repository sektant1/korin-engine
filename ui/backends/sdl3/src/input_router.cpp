#include "korin/ui/sdl3/input_router.h"

#include <SDL3/SDL.h>

namespace kr::ui::sdl3 {

InputTarget InputRouter::process_event(const SDL_Event& event, std::int64_t now) {
    const auto matches = [&](SDL_WindowID id) { return !window_ || id == SDL_GetWindowID(window_); };
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && matches(event.window.windowID)) {
        keys_.clear();
        editor_.cancel_pointer_capture();
    }
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        if (!matches(event.key.windowID)) {
            return InputTarget::ignored;
        }
        const auto code = event.key.scancode;
        if (event.type == SDL_EVENT_KEY_UP) {
            auto key = keys_.extract(code);
            return key.empty() ? InputTarget::ignored : key.mapped();
        }
        if (event.key.repeat) {
            const auto it = keys_.find(code);
            if (it == keys_.end()) {
                return InputTarget::ignored;
            }
            if (it->second != InputTarget::editor) {
                return it->second;
            }
        }
        const auto key = translate_key(event);
        const auto target = key ? editor_.process_event(*key, now) : editor_.unmapped_key_target();
        if (!event.key.repeat) {
            keys_[code] = target;
        }
        return event.key.repeat ? InputTarget::editor : target;
    }
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        if (!matches(event.motion.windowID)) {
            return InputTarget::ignored;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (!matches(event.button.windowID)) {
            return InputTarget::ignored;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!matches(event.wheel.windowID)) {
            return InputTarget::ignored;
        }
        break;
    default:
        return InputTarget::ignored;
    }
    const auto mouse = translate_mouse(event, window_);
    return mouse ? editor_.process_event(*mouse, now) : InputTarget::ignored;
}

} // namespace kr::ui::sdl3
