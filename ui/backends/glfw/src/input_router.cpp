#include "korin/ui/glfw/input_router.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace kr::ui::glfw {

namespace {

// The first code point of a UTF-8 string, or 0.
char32_t firstCodepoint(const char* s) {
    if (!s || !*s) {
        return 0;
    }
    const std::string str(s);
    std::size_t i = 0;
    return nextCodepoint(str, i);
}

bool printable(int key) {
    return (key >= GLFW_KEY_SPACE && key <= GLFW_KEY_WORLD_2) ||
           (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_EQUAL && key != GLFW_KEY_KP_ENTER);
}

// The unshifted character a printable key types in the current layout.
char32_t layoutChar(int key, int scancode) {
    if (key == GLFW_KEY_SPACE) {
        return U' ';
    }
    if (const char32_t cp = firstCodepoint(glfwGetKeyName(key, scancode))) {
        return cp;
    }
    // No name (GLFW not initialized, or an unnamed key): the US character GLFW_KEY_*
    // codes are made of.
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        return char32_t(key - GLFW_KEY_A + 'a');
    }
    if (key < 128) {
        return char32_t(key);
    }
    if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9) {
        return char32_t('0' + key - GLFW_KEY_KP_0);
    }
    return 0;
}

} // namespace

int integerScale(GLFWwindow* window) {
    float sx = 1.0f, sy = 1.0f;
    if (window) {
        glfwGetWindowContentScale(window, &sx, &sy);
    }
    return std::clamp(static_cast<int>(std::lround(sx > 0.0f ? sx : 1.0f)), 1, 3);
}

Clipboard clipboard(GLFWwindow* window) {
    return {[window] {
                const char* s = glfwGetClipboardString(window);
                return std::string(s ? s : "");
            },
            [window](std::string_view text) { glfwSetClipboardString(window, std::string(text).c_str()); }};
}

std::uint8_t translateMods(int m) {
    std::uint8_t out = ModNone;
    if (m & GLFW_MOD_CONTROL) {
        out |= ModCtrl;
    }
    if (m & GLFW_MOD_SHIFT) {
        out |= ModShift;
    }
    if (m & GLFW_MOD_ALT) {
        out |= ModAlt;
    }
    if (m & GLFW_MOD_SUPER) {
        out |= ModSuper;
    }
    return out;
}

std::optional<char32_t> namedKey(int k) {
    switch (k) {
    case GLFW_KEY_ESCAPE:
        return key::kEscape;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER:
        return key::kEnter;
    case GLFW_KEY_TAB:
        return key::kTab;
    case GLFW_KEY_BACKSPACE:
        return key::kBackspace;
    case GLFW_KEY_LEFT:
        return key::kLeft;
    case GLFW_KEY_RIGHT:
        return key::kRight;
    case GLFW_KEY_UP:
        return key::kUp;
    case GLFW_KEY_DOWN:
        return key::kDown;
    default:
        break;
    }
    if (k >= GLFW_KEY_F1 && k <= GLFW_KEY_F12) {
        return key::f(k - GLFW_KEY_F1 + 1);
    }
    return std::nullopt;
}

float InputRouter::density() const {
    if (!m_window) {
        return 1.0f;
    }
    int ww = 0, wh = 0, fw = 0, fh = 0;
    glfwGetWindowSize(m_window, &ww, &wh);
    glfwGetFramebufferSize(m_window, &fw, &fh);
    return ww > 0 && fw > 0 ? float(fw) / float(ww) : 1.0f;
}

// One press, as sdl3::InputRouter routes it: a repeat goes where its press went unless
// the editor owns it; the release follows the press (key()).
InputTarget InputRouter::press(const KeyEvent& event, int scancode, bool repeat, std::int64_t now) {
    if (repeat) {
        const auto it = m_keys.find(scancode);
        if (it == m_keys.end()) {
            return InputTarget::Ignored;
        }
        if (it->second != InputTarget::Editor) {
            return it->second;
        }
    }
    const InputTarget target = event.key ? m_editor.processEvent(event, now) : m_editor.unmappedKeyTarget();
    if (!repeat) {
        m_keys[scancode] = target;
    }
    return repeat ? InputTarget::Editor : target;
}

InputTarget InputRouter::key(int k, int scancode, int action, int glfwMods, std::int64_t now) {
    m_mods = translateMods(glfwMods);
    m_swallowChar = false;
    if (action == GLFW_RELEASE) {
        if (m_deferred == scancode) {
            m_deferred.reset();
        }
        auto owner = m_keys.extract(scancode);
        return owner.empty() ? InputTarget::Ignored : owner.mapped();
    }
    const bool repeat = action == GLFW_REPEAT;
    if (const auto named = namedKey(k)) {
        return press({*named, m_mods}, scancode, repeat, now);
    }
    if (!printable(k)) {
        return press({}, scancode, repeat, now); // Shift, Ctrl...
    }

    const char32_t cp = layoutChar(k, scancode);
    if (!cp) {
        return press({}, scancode, repeat, now);
    }
    // Ctrl / Alt / Super chords keep the unshifted character (<C-w>) and Shift in the
    // mods. GLFW sends no char callback for them.
    if (m_mods & (ModCtrl | ModAlt | ModSuper)) {
        return press({cp, m_mods}, scancode, repeat, now);
    }
    const auto plain = static_cast<std::uint8_t>(m_mods & ~ModShift);
    if (!(m_mods & ModShift)) {
        m_swallowChar = true;
        return press({cp, plain}, scancode, repeat, now);
    }
    if (cp >= U'a' && cp <= U'z') {
        m_swallowChar = true;
        return press({cp - U'a' + U'A', plain}, scancode, repeat, now);
    }
    // Shift + a symbol: what it types depends on the layout; the char callback says.
    m_deferred = scancode;
    m_deferredRepeat = repeat;
    return InputTarget::Ignored;
}

InputTarget InputRouter::character(unsigned int codepoint, std::int64_t now) {
    if (m_swallowChar) {
        m_swallowChar = false;
        return InputTarget::Ignored; // its key was routed by key()
    }
    if (codepoint < 0x20 || codepoint > 0x10FFFF) {
        return InputTarget::Ignored;
    }
    const KeyEvent event{char32_t(codepoint), static_cast<std::uint8_t>(m_mods & ~ModShift)};
    if (m_deferred) {
        const int scancode = *m_deferred;
        m_deferred.reset();
        return press(event, scancode, m_deferredRepeat, now);
    }
    // Text with no key behind it (an input method).
    return m_editor.processEvent(event, now);
}

InputTarget InputRouter::cursor(double x, double y, std::int64_t now) {
    const float d = density();
    m_x = static_cast<int>(std::floor(x * d));
    m_y = static_cast<int>(std::floor(y * d));
    MouseEvent ev;
    ev.kind = MouseEvent::Kind::Move;
    ev.x = m_x;
    ev.y = m_y;
    ev.mods = m_mods;
    return m_editor.processEvent(ev, now);
}

InputTarget InputRouter::button(int b, int action, int glfwMods, std::int64_t now) {
    m_mods = translateMods(glfwMods);
    MouseEvent ev;
    switch (b) {
    case GLFW_MOUSE_BUTTON_LEFT:
        ev.button = MouseButton::Left;
        break;
    case GLFW_MOUSE_BUTTON_MIDDLE:
        ev.button = MouseButton::Middle;
        break;
    case GLFW_MOUSE_BUTTON_RIGHT:
        ev.button = MouseButton::Right;
        break;
    default:
        return InputTarget::Ignored;
    }
    ev.kind = action == GLFW_PRESS ? MouseEvent::Kind::Down : MouseEvent::Kind::Up;
    ev.x = m_x;
    ev.y = m_y;
    ev.mods = m_mods;
    return m_editor.processEvent(ev, now);
}

InputTarget InputRouter::scroll(double, double dy, std::int64_t now) {
    MouseEvent ev;
    ev.kind = MouseEvent::Kind::Wheel;
    ev.x = m_x;
    ev.y = m_y;
    ev.wheel = dy > 0 ? 1 : dy < 0 ? -1 : 0; // positive: away from the user
    ev.mods = m_mods;
    if (ev.wheel == 0) {
        return InputTarget::Ignored;
    }
    return m_editor.processEvent(ev, now);
}

void InputRouter::focus(bool focused) {
    if (focused) {
        return;
    }
    m_keys.clear();
    m_deferred.reset();
    m_swallowChar = false;
    m_editor.cancelPointerCapture();
}

} // namespace kr::ui::glfw
