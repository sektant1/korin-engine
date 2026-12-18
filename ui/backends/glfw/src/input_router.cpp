#include "korin/ui/glfw/input_router.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace kr::ui::glfw {

namespace {

// The first code point of a UTF-8 string, or 0.
char32_t first_codepoint(const char* s) {
    if (!s || !*s) {
        return 0;
    }
    const std::string str(s);
    std::size_t i = 0;
    return next_codepoint(str, i);
}

bool printable(int key) {
    return (key >= GLFW_KEY_SPACE && key <= GLFW_KEY_WORLD_2) ||
           (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_EQUAL && key != GLFW_KEY_KP_ENTER);
}

// The unshifted character a printable key types in the current layout.
char32_t layout_char(int key, int scancode) {
    if (key == GLFW_KEY_SPACE) {
        return U' ';
    }
    if (const char32_t cp = first_codepoint(glfwGetKeyName(key, scancode))) {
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

int integer_scale(GLFWwindow* window) {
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

std::uint8_t translate_mods(int m) {
    std::uint8_t out = mod_none;
    if (m & GLFW_MOD_CONTROL) {
        out |= mod_ctrl;
    }
    if (m & GLFW_MOD_SHIFT) {
        out |= mod_shift;
    }
    if (m & GLFW_MOD_ALT) {
        out |= mod_alt;
    }
    if (m & GLFW_MOD_SUPER) {
        out |= mod_super;
    }
    return out;
}

std::optional<char32_t> named_key(int k) {
    switch (k) {
    case GLFW_KEY_ESCAPE:
        return key::escape;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_KP_ENTER:
        return key::enter;
    case GLFW_KEY_TAB:
        return key::tab;
    case GLFW_KEY_BACKSPACE:
        return key::backspace;
    case GLFW_KEY_LEFT:
        return key::left;
    case GLFW_KEY_RIGHT:
        return key::right;
    case GLFW_KEY_UP:
        return key::up;
    case GLFW_KEY_DOWN:
        return key::down;
    default:
        break;
    }
    if (k >= GLFW_KEY_F1 && k <= GLFW_KEY_F12) {
        return key::f(k - GLFW_KEY_F1 + 1);
    }
    return std::nullopt;
}

float InputRouter::density() const {
    if (!window_) {
        return 1.0f;
    }
    int ww = 0, wh = 0, fw = 0, fh = 0;
    glfwGetWindowSize(window_, &ww, &wh);
    glfwGetFramebufferSize(window_, &fw, &fh);
    return ww > 0 && fw > 0 ? float(fw) / float(ww) : 1.0f;
}

// One press, as sdl3::InputRouter routes it: a repeat goes where its press went unless
// the editor owns it; the release follows the press (key()).
InputTarget InputRouter::press(const KeyEvent& event, int scancode, bool repeat, std::int64_t now) {
    if (repeat) {
        const auto it = keys_.find(scancode);
        if (it == keys_.end()) {
            return InputTarget::ignored;
        }
        if (it->second != InputTarget::editor) {
            return it->second;
        }
    }
    const InputTarget target = event.key ? editor_.process_event(event, now) : editor_.unmapped_key_target();
    if (!repeat) {
        keys_[scancode] = target;
    }
    return repeat ? InputTarget::editor : target;
}

InputTarget InputRouter::key(int k, int scancode, int action, int glfw_mods, std::int64_t now) {
    mods_ = translate_mods(glfw_mods);
    swallow_char_ = false;
    if (action == GLFW_RELEASE) {
        if (deferred_ == scancode) {
            deferred_.reset();
        }
        auto owner = keys_.extract(scancode);
        return owner.empty() ? InputTarget::ignored : owner.mapped();
    }
    const bool repeat = action == GLFW_REPEAT;
    if (const auto named = named_key(k)) {
        return press({*named, mods_}, scancode, repeat, now);
    }
    if (!printable(k)) {
        return press({}, scancode, repeat, now); // Shift, Ctrl...
    }

    const char32_t cp = layout_char(k, scancode);
    if (!cp) {
        return press({}, scancode, repeat, now);
    }
    // Ctrl / Alt / Super chords keep the unshifted character (<C-w>) and Shift in the
    // mods. GLFW sends no char callback for them.
    if (mods_ & (mod_ctrl | mod_alt | mod_super)) {
        return press({cp, mods_}, scancode, repeat, now);
    }
    const auto plain = static_cast<std::uint8_t>(mods_ & ~mod_shift);
    if (!(mods_ & mod_shift)) {
        swallow_char_ = true;
        return press({cp, plain}, scancode, repeat, now);
    }
    if (cp >= U'a' && cp <= U'z') {
        swallow_char_ = true;
        return press({cp - U'a' + U'A', plain}, scancode, repeat, now);
    }
    // Shift + a symbol: what it types depends on the layout; the char callback says.
    deferred_ = scancode;
    deferred_repeat_ = repeat;
    return InputTarget::ignored;
}

InputTarget InputRouter::character(unsigned int codepoint, std::int64_t now) {
    if (swallow_char_) {
        swallow_char_ = false;
        return InputTarget::ignored; // its key was routed by key()
    }
    if (codepoint < 0x20 || codepoint > 0x10FFFF) {
        return InputTarget::ignored;
    }
    const KeyEvent event{char32_t(codepoint), static_cast<std::uint8_t>(mods_ & ~mod_shift)};
    if (deferred_) {
        const int scancode = *deferred_;
        deferred_.reset();
        return press(event, scancode, deferred_repeat_, now);
    }
    // Text with no key behind it (an input method).
    return editor_.process_event(event, now);
}

InputTarget InputRouter::cursor(double x, double y, std::int64_t now) {
    const float d = density();
    x_ = static_cast<int>(std::floor(x * d));
    y_ = static_cast<int>(std::floor(y * d));
    MouseEvent ev;
    ev.kind = MouseEvent::Kind::move;
    ev.x = x_;
    ev.y = y_;
    ev.mods = mods_;
    return editor_.process_event(ev, now);
}

InputTarget InputRouter::button(int b, int action, int glfw_mods, std::int64_t now) {
    mods_ = translate_mods(glfw_mods);
    MouseEvent ev;
    switch (b) {
    case GLFW_MOUSE_BUTTON_LEFT:
        ev.button = MouseButton::left;
        break;
    case GLFW_MOUSE_BUTTON_MIDDLE:
        ev.button = MouseButton::middle;
        break;
    case GLFW_MOUSE_BUTTON_RIGHT:
        ev.button = MouseButton::right;
        break;
    default:
        return InputTarget::ignored;
    }
    ev.kind = action == GLFW_PRESS ? MouseEvent::Kind::down : MouseEvent::Kind::up;
    ev.x = x_;
    ev.y = y_;
    ev.mods = mods_;
    return editor_.process_event(ev, now);
}

InputTarget InputRouter::scroll(double, double dy, std::int64_t now) {
    MouseEvent ev;
    ev.kind = MouseEvent::Kind::wheel;
    ev.x = x_;
    ev.y = y_;
    ev.wheel = dy > 0 ? 1 : dy < 0 ? -1 : 0; // positive: away from the user
    ev.mods = mods_;
    if (ev.wheel == 0) {
        return InputTarget::ignored;
    }
    return editor_.process_event(ev, now);
}

void InputRouter::focus(bool focused) {
    if (focused) {
        return;
    }
    keys_.clear();
    deferred_.reset();
    swallow_char_ = false;
    editor_.cancel_pointer_capture();
}

} // namespace kr::ui::glfw
