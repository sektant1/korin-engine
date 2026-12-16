// Monospace font atlas: one font family, regular + bold, rasterized with FreeType
// into a single R8 coverage texture (CPU side; a renderer backend uploads it, as with Dear ImGui's font texture).
//
// No shaper is used: one code point -> one glyph -> one grid cell, so ligatures can't
// form (guide 3.1, 11.3). Glyphs are rendered at integer pen positions only.
#pragma once

#include "vimkorin/cell_metrics.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace vimkorin {

struct AtlasGlyph {
    int u = 0, v = 0, w = 0, h = 0;      // texels in the atlas
    int bearing_x = 0, bearing_y = 0;    // from pen position / baseline, physical px
};

class FontAtlas {
public:
    static constexpr int kSize = 2048;

    // Uses the JetBrains Mono NL faces embedded in the library.
    FontAtlas();
    // Uses font files from disk (must be monospace).
    FontAtlas(const std::string& regular_ttf, const std::string& bold_ttf);
    ~FontAtlas();
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    // Measures the font at `px_size` with a line box of px_size x line_ratio.
    FontMetrics measure(int px_size, float line_ratio);

    // Looks up (and rasterizes on first use) a glyph. Returns nullptr for blank glyphs
    // such as space.
    const AtlasGlyph* glyph(int px_size, bool bold, char32_t cp);

    const std::vector<std::uint8_t>& pixels() const { return pixels_; }
    bool dirty() const { return dirty_; }
    void clear_dirty() { dirty_ = false; }
    // Drops every glyph (used when the UI scale changes).
    void reset();

private:
    void init_check();
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::vector<std::uint8_t> pixels_;
    std::unordered_map<std::uint64_t, AtlasGlyph> glyphs_;  // key: size|bold|cp
    int shelf_x_ = 1, shelf_y_ = 1, shelf_h_ = 0;
    bool dirty_ = true;
};

// Cell metrics for `theme` at integer `scale`, measured from the atlas' real font.
CellMetrics measure_cell_metrics(FontAtlas& atlas, const Theme& theme, int scale);

}  // namespace vimkorin
