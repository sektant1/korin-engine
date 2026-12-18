// vim-korin GLFW platform backend: display scale and input routing, like
// vimkorin::sdl3 for hosts built on GLFW 3.3+.
//
// The host keeps its own GLFW callbacks and forwards each event; every call returns
// where the event belongs (InputTarget), as sdl3::InputRouter does:
//
//   vimkorin::glfw::InputRouter input(editor, window);
//   // in the key callback:
//   if (input.key(key, scancode, action, mods, now_ms) == vimkorin::InputTarget::game)
//       game.on_key(key, action);
//   // char, cursor, mouse button, scroll and focus callbacks likewise:
//   input.character(codepoint, now_ms);  input.cursor(x, y, now_ms);
//   input.button(button, action, mods, now_ms);  input.scroll(dx, dy, now_ms);
//   input.focus(focused);
//
// Printable keys carry the character the keyboard layout types (glfwGetKeyName), so
// vim keys follow the layout. Shift + a non-letter (':' on most layouts) needs the
// shifted character, which only GLFW's char callback knows: key() returns `ignored`
// for that press and character() routes it. A game that needs those presses reads
// them with glfwGetKey. Key releases go where their press went.
#pragma once

#include <vimkorin/editor.hpp>

#include <map>
#include <optional>

struct GLFWwindow;

namespace vimkorin::glfw {

// Integer UI scale (1x, 2x, 3x) from the window's content scale (guide 4.4).
int integer_scale(GLFWwindow* window);

// The system clipboard through GLFW (for Workspace::set_clipboard). GLFW needs a
// window for it; it must outlive the editor's use of the clipboard.
Clipboard clipboard(GLFWwindow* window);

// GLFW_MOD_* bits -> vimkorin::Mod bits.
std::uint8_t translate_mods(int glfw_mods);

// A GLFW_KEY_* for a named key (Escape, Enter, arrows, F1-F12...) -> its key::
// constant; nullopt for printable and unknown keys.
std::optional<char32_t> named_key(int glfw_key);

class InputRouter {
public:
    // `window` may be null (tests): pixel density 1.
    InputRouter(Editor& editor, GLFWwindow* window) : editor_(editor), window_(window) {}

    InputTarget key(int key, int scancode, int action, int mods, std::int64_t now_ms);
    InputTarget character(unsigned int codepoint, std::int64_t now_ms);
    // Window coordinates as GLFW gives them; scaled to physical pixels here.
    InputTarget cursor(double x, double y, std::int64_t now_ms);
    InputTarget button(int button, int action, int mods, std::int64_t now_ms);
    InputTarget scroll(double dx, double dy, std::int64_t now_ms);
    // Focus lost: held keys and pointer capture are dropped.
    void focus(bool focused);

private:
    InputTarget press(const KeyEvent& event, int scancode, bool repeat, std::int64_t now_ms);
    float density() const;

    Editor& editor_;
    GLFWwindow* window_;
    std::map<int, InputTarget> keys_;  // scancode -> owner of the press
    std::optional<int> deferred_;      // scancode waiting for its char callback
    bool deferred_repeat_ = false;
    bool swallow_char_ = false;        // the char callback for a key already routed
    int x_ = 0, y_ = 0;                // last cursor position, physical px
    std::uint8_t mods_ = mod_none;
};

}  // namespace vimkorin::glfw
