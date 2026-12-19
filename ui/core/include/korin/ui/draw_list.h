// Backend-neutral draw commands in physical pixels. Widgets write these through
// kr::ui::Canvas; the engine's cell renderer consumes them in submission order.
// Three primitives: flat rects, monospace text runs and host images (a game view).
#pragma once

#include "korin/ui/cell_metrics.h"
#include "korin/ui/geometry.h"
#include "korin/ui/theme.h"

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace kr::ui {

struct FillCmd {
    Rect rect;
    Token color;
};

// A run of text placed on the character grid of its font role: glyph i sits at
// x + i * advance. `y` is the top of the line box, `boxH` its height.
struct TextCmd {
    int x = 0, y = 0, boxH = 0;
    FontRole role = FontRole::Grid;
    bool bold = false;
    Token color = Token::Text;
    std::string utf8;
    std::optional<Rect> clip;
    bool cluster = false;
};

// A host image, opaque to the core: the backend gives the id out (for Vulkan,
// kr::ui::vulkan::Renderer::addTexture). 0 is no texture.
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
char32_t nextCodepoint(const std::string& s, std::size_t& i);
// Number of code points (= grid columns for the narrow glyphs we use).
int codepointCount(const std::string& s);
// Appends `cp` to `out` as UTF-8.
void appendUtf8(std::string& out, char32_t cp);
// Keeps the first `n` code points of `s`; if it had to cut, the last one becomes "…".
std::string ellipsize(const std::string& s, int n);

} // namespace kr::ui
