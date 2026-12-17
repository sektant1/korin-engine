// Backend-neutral draw commands in physical pixels. Widgets write these through
// vimkorin::Canvas; the engine's cell renderer consumes them in submission order.
// Only two primitives exist: flat rects and monospace text runs.
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/geometry.hpp"
#include "vimkorin/theme.hpp"

#include <string>
#include <optional>
#include <variant>
#include <vector>

namespace vimkorin {

struct FillCmd {
    Rect  rect;
    Token color;
};

// A run of text placed on the character grid of its font role: glyph i sits at
// x + i * advance. `y` is the top of the line box, `box_h` its height.
struct TextCmd {
    int         x = 0, y = 0, box_h = 0;
    FontRole    role = FontRole::grid;
    bool        bold = false;
    Token       color = Token::text;
    std::string utf8;
    std::optional<Rect> clip;
    bool cluster = false;
};

using DrawCmd = std::variant<FillCmd, TextCmd>;

struct DrawList {
    std::vector<DrawCmd> cmds;
    void clear() { cmds.clear(); }
};

// Decodes one UTF-8 code point at `i`, advancing `i`. Invalid bytes yield U+FFFD.
char32_t next_codepoint(const std::string& s, std::size_t& i);
// Number of code points (= grid columns for the narrow glyphs we use).
int codepoint_count(const std::string& s);
// Appends `cp` to `out` as UTF-8.
void append_utf8(std::string& out, char32_t cp);
// Keeps the first `n` code points of `s`; if it had to cut, the last one becomes "…".
std::string ellipsize(const std::string& s, int n);

}  // namespace vimkorin
