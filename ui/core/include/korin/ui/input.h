// Backend-neutral key and mouse events. Platform backends (e.g. kr::ui::sdl3) translate their
// native events into these; the core never sees SDL or OS key codes.
#pragma once

#include <cstdint>

namespace kr::ui {

enum class InputTarget { Editor, Game, Panel, Host, Ignored };

enum Mod : std::uint8_t {
    ModNone = 0,
    ModCtrl = 1 << 0,
    ModShift = 1 << 1,
    ModAlt = 1 << 2,
    ModSuper = 1 << 3,
};

// Printable keys carry the code point they type, with Shift applied (':' not Shift+';',
// 'A' not Shift+'a'), and no mod_shift. Ctrl/Alt chords carry the unshifted letter
// (<C-w>). Named keys live above the Unicode range so they never collide with text.
namespace key {
inline constexpr char32_t kNamed = 0x110000;
inline constexpr char32_t kEscape = kNamed + 1;
inline constexpr char32_t kEnter = kNamed + 2;
inline constexpr char32_t kTab = kNamed + 3;
inline constexpr char32_t kBackspace = kNamed + 4;
inline constexpr char32_t kLeft = kNamed + 5;
inline constexpr char32_t kRight = kNamed + 6;
inline constexpr char32_t kUp = kNamed + 7;
inline constexpr char32_t kDown = kNamed + 8;
inline constexpr char32_t kF1 = kNamed + 9; // f1 .. f12 are consecutive
inline constexpr char32_t kF12 = kF1 + 11;

constexpr char32_t f(int n) {
    return kF1 + static_cast<char32_t>(n - 1);
} // f(10) == F10
} // namespace key

struct KeyEvent {
    char32_t key = 0;
    std::uint8_t mods = ModNone;

    bool ctrlOnly() const { return mods == ModCtrl; }

    friend constexpr bool operator==(const KeyEvent&, const KeyEvent&) = default;
};

enum class MouseButton : std::uint8_t { None, Left, Middle, Right };

// Positions are physical pixels from the window's top-left corner, the same space the
// layouts and the draw list use.
struct MouseEvent {
    enum class Kind : std::uint8_t { Move, Down, Up, Wheel };
    Kind kind = Kind::Move;
    int x = 0, y = 0;
    MouseButton button = MouseButton::None; // down / up
    int wheel = 0;                          // wheel: positive is away from the user
    std::uint8_t mods = ModNone;

    friend constexpr bool operator==(const MouseEvent&, const MouseEvent&) = default;
};

} // namespace kr::ui
