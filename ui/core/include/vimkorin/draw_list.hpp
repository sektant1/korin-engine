// Backend-neutral draw commands in physical pixels. Widgets write these through
// vimkorin::Canvas; the engine's cell renderer consumes them in submission order.
// Three primitives: flat rects, monospace text runs and host images (a game view).
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/geometry.hpp"
#include "vimkorin/theme.hpp"

#include <string>
#include <cstdint>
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

// A host image, opaque to the core: the backend gives the id out (for Vulkan,
// vimkorin::vulkan::Renderer::add_texture). 0 is no texture.
using TextureId = std::uint64_t;
inline constexpr TextureId kNoTexture = 0;

// The part of the texture drawn, in normalized coordinates (0..1, v down).
struct UvRect {
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    friend bool operator==(const UvRect&, const UvRect&) = default;
};

// An opaque image stretched over `rect` (physical px). It ignores alpha: the UI is
// flat (no transparency), so what is under it never shows through.
struct ImageCmd {
    Rect rect;
    TextureId texture = kNoTexture;
    UvRect uv;
};

using DrawCmd = std::variant<FillCmd, TextCmd, ImageCmd>;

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
