// Backend-neutral key and mouse events. Platform backends (e.g. vimkorin::sdl3) translate their
// native events into these; the core never sees SDL or OS key codes.
#pragma once

#include <cstdint>

namespace vimkorin {

enum class InputTarget { editor, game, panel, host, ignored };

enum Mod : std::uint8_t {
    mod_none  = 0,
    mod_ctrl  = 1 << 0,
    mod_shift = 1 << 1,
    mod_alt   = 1 << 2,
    mod_super = 1 << 3,
};

// Printable keys carry the code point they type, with Shift applied (':' not Shift+';',
// 'A' not Shift+'a'), and no mod_shift. Ctrl/Alt chords carry the unshifted letter
// (<C-w>). Named keys live above the Unicode range so they never collide with text.
namespace key {
inline constexpr char32_t named = 0x110000;
inline constexpr char32_t escape    = named + 1;
inline constexpr char32_t enter     = named + 2;
inline constexpr char32_t tab       = named + 3;
inline constexpr char32_t backspace = named + 4;
inline constexpr char32_t left      = named + 5;
inline constexpr char32_t right     = named + 6;
inline constexpr char32_t up        = named + 7;
inline constexpr char32_t down      = named + 8;
inline constexpr char32_t f1        = named + 9;  // f1 .. f12 are consecutive
inline constexpr char32_t f12       = f1 + 11;
constexpr char32_t f(int n) { return f1 + static_cast<char32_t>(n - 1); }  // f(10) == F10
}  // namespace key

struct KeyEvent {
    char32_t key = 0;
    std::uint8_t mods = mod_none;

    bool ctrl_only() const { return mods == mod_ctrl; }
    friend constexpr bool operator==(const KeyEvent&, const KeyEvent&) = default;
};

enum class MouseButton : std::uint8_t { none, left, middle, right };

// Positions are physical pixels from the window's top-left corner, the same space the
// layouts and the draw list use.
struct MouseEvent {
    enum class Kind : std::uint8_t { move, down, up, wheel };
    Kind kind = Kind::move;
    int x = 0, y = 0;
    MouseButton button = MouseButton::none;  // down / up
    int wheel = 0;                           // wheel: positive is away from the user
    std::uint8_t mods = mod_none;

    friend constexpr bool operator==(const MouseEvent&, const MouseEvent&) = default;
};

}  // namespace vimkorin
