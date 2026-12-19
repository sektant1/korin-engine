#include "korin/ui/sdl3/input_router.h"

#include <SDL3/SDL.h>

namespace kr::ui::sdl3 {

InputTarget InputRouter::processEvent(const SDL_Event& event, std::int64_t now) {
    const auto matches = [&](SDL_WindowID id) { return !m_window || id == SDL_GetWindowID(m_window); };
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && matches(event.window.windowID)) {
        m_keys.clear();
        m_editor.cancelPointerCapture();
    }
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        if (!matches(event.key.windowID)) {
            return InputTarget::Ignored;
        }
        const auto code = event.key.scancode;
        if (event.type == SDL_EVENT_KEY_UP) {
            auto key = m_keys.extract(code);
            return key.empty() ? InputTarget::Ignored : key.mapped();
        }
        if (event.key.repeat) {
            const auto it = m_keys.find(code);
            if (it == m_keys.end()) {
                return InputTarget::Ignored;
            }
            if (it->second != InputTarget::Editor) {
                return it->second;
            }
        }
        const auto key = translateKey(event);
        const auto target = key ? m_editor.processEvent(*key, now) : m_editor.unmappedKeyTarget();
        if (!event.key.repeat) {
            m_keys[code] = target;
        }
        return event.key.repeat ? InputTarget::Editor : target;
    }
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        if (!matches(event.motion.windowID)) {
            return InputTarget::Ignored;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (!matches(event.button.windowID)) {
            return InputTarget::Ignored;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!matches(event.wheel.windowID)) {
            return InputTarget::Ignored;
        }
        break;
    default:
        return InputTarget::Ignored;
    }
    const auto mouse = translateMouse(event, m_window);
    return mouse ? m_editor.processEvent(*mouse, now) : InputTarget::Ignored;
}

} // namespace kr::ui::sdl3
