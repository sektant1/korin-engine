// Monospace font atlas: one font family, regular + bold, rasterized with FreeType
// into a single R8 coverage texture (CPU side; a renderer backend uploads it, as with Dear ImGui's font
// texture).
//
// No shaper is used: one code point -> one glyph -> one grid cell, so ligatures can't
// form (guide 3.1, 11.3). Glyphs are rendered at integer pen positions only.
#pragma once

#include "korin/ui/cell_metrics.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace kr::ui {

struct AtlasGlyph {
    int u = 0, v = 0, w = 0, h = 0; // texels in the atlas
    int bearingX = 0, bearingY = 0; // from pen position / baseline, physical px
};

class FontAtlas {
  public:
    static constexpr int kSize = 2048;

    // Uses the JetBrains Mono NL faces embedded in the library. Font errors go to
    // kr::ui::fatal (error.h): they throw std::runtime_error by default.
    FontAtlas();
    // Uses font files from disk (must be monospace).
    FontAtlas(const std::string& regularTtf, const std::string& boldTtf);
    ~FontAtlas();
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    // Measures the font at `pxSize` with a line box of px_size x line_ratio.
    FontMetrics measure(int pxSize, float lineRatio);

    // Looks up (and rasterizes on first use) a glyph. Returns nullptr for blank glyphs
    // such as space, and for new glyphs once the atlas is full (see full()).
    const AtlasGlyph* glyph(int pxSize, bool bold, char32_t cp);

    // A glyph did not fit: it draws blank until reset() (as on a scale change).
    bool full() const { return m_full; }

    // R8 coverage, kSize x kSize. Texel (0, 0) is always 255: flat fills sample it
    // (kr::ui::tessellate); glyphs start at (1, 1).
    const std::vector<std::uint8_t>& pixels() const { return m_pixels; }

    // Texels changed since clearDirty(): every glyph rasterized since, or the whole
    // atlas after construction and reset(). A backend uploads just this rect.
    bool dirty() const { return !m_dirty.empty(); }

    Rect dirtyRect() const { return m_dirty; }

    void clearDirty() { m_dirty = {}; }

    // Drops every glyph (used when the UI scale changes).
    void reset();

  private:
    void initCheck();
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::vector<std::uint8_t> m_pixels;
    std::unordered_map<std::uint64_t, AtlasGlyph> m_glyphs; // key: size|bold|cp
    int m_shelfX = 1, m_shelfY = 1, m_shelfH = 0;
    bool m_full = false;
    Rect m_dirty{0, 0, kSize, kSize};
    void markDirty(Rect r);
};

// The embedded JetBrains Mono NL font files, for other renderers that must use the
// same one font (Dear ImGui panels). The bytes live as long as the program.
std::span<const unsigned char> embeddedFontTtf(bool bold);

// Cell metrics for `theme` at integer `scale`, measured from the atlas' real font.
CellMetrics measureCellMetrics(FontAtlas& atlas, const Theme& theme, int scale);

} // namespace kr::ui
