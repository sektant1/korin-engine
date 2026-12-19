#include "korin/ui/font_atlas.h"

#include "korin/ui/error.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cmath>
#include <cstring>

namespace kr::ui {

namespace {
const unsigned char kRegularTtf[] = {
#include "JetBrainsMonoNL-Regular.ttf.inc"
};
const unsigned char kBoldTtf[] = {
#include "JetBrainsMonoNL-Bold.ttf.inc"
};

// Light hinting: vertical-only, keeps stems crisp on the pixel grid without distorting
// shapes horizontally. Glyphs are always placed at whole-pixel pen positions.
constexpr FT_Int32 kLoadFlags = FT_LOAD_TARGET_LIGHT;

std::uint64_t key(int px, bool bold, char32_t cp) {
    return (std::uint64_t(static_cast<std::uint32_t>(px)) << 33) | (std::uint64_t(bold) << 32) |
           std::uint64_t(cp);
}
} // namespace

std::span<const unsigned char> embeddedFontTtf(bool bold) {
    return bold ? std::span<const unsigned char>(kBoldTtf) : std::span<const unsigned char>(kRegularTtf);
}

struct FontAtlas::Impl {
    FT_Library lib = nullptr;
    FT_Face regular = nullptr;
    FT_Face bold = nullptr;

    FT_Face face(bool b) const { return b ? bold : regular; }
};

FontAtlas::FontAtlas() : m_impl(std::make_unique<Impl>()), m_pixels(std::size_t(kSize) * kSize, 0) {
    if (FT_Init_FreeType(&m_impl->lib)) {
        fatal("FT_Init_FreeType failed");
    }
    if (FT_New_Memory_Face(m_impl->lib, kRegularTtf, sizeof kRegularTtf, 0, &m_impl->regular) ||
        FT_New_Memory_Face(m_impl->lib, kBoldTtf, sizeof kBoldTtf, 0, &m_impl->bold)) {
        fatal("cannot load embedded font");
    }
    initCheck();
    m_pixels[0] = 255;
}

FontAtlas::FontAtlas(const std::string& regularTtf, const std::string& boldTtf)
    : m_impl(std::make_unique<Impl>()), m_pixels(std::size_t(kSize) * kSize, 0) {
    if (FT_Init_FreeType(&m_impl->lib)) {
        fatal("FT_Init_FreeType failed");
    }
    if (FT_New_Face(m_impl->lib, regularTtf.c_str(), 0, &m_impl->regular)) {
        fatal("cannot load font: " + regularTtf);
    }
    if (FT_New_Face(m_impl->lib, boldTtf.c_str(), 0, &m_impl->bold)) {
        fatal("cannot load font: " + boldTtf);
    }
    initCheck();
    m_pixels[0] = 255;
}

void FontAtlas::initCheck() {
    if (!FT_IS_FIXED_WIDTH(m_impl->regular) || !FT_IS_FIXED_WIDTH(m_impl->bold)) {
        fatal("UI font must be monospace");
    }
}

FontAtlas::~FontAtlas() {
    if (m_impl->bold) {
        FT_Done_Face(m_impl->bold);
    }
    if (m_impl->regular) {
        FT_Done_Face(m_impl->regular);
    }
    if (m_impl->lib) {
        FT_Done_FreeType(m_impl->lib);
    }
}

FontMetrics FontAtlas::measure(int pxSize, float lineRatio) {
    FT_Face f = m_impl->regular;
    FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(pxSize));
    if (FT_Load_Char(f, 'M', kLoadFlags)) {
        fatal("cannot load 'M'");
    }
    FontMetrics m;
    m.pxSize = pxSize;
    m.advance = static_cast<int>(std::lround(static_cast<double>(f->glyph->advance.x) / 64.0));
    m.lineH = lineHeightPx(pxSize, lineRatio);
    m.ascent = static_cast<int>(std::lround(static_cast<double>(f->size->metrics.ascender) / 64.0));
    m.descent = static_cast<int>(std::lround(static_cast<double>(-f->size->metrics.descender) / 64.0));
    return m;
}

const AtlasGlyph* FontAtlas::glyph(int pxSize, bool bold, char32_t cp) {
    const auto k = key(pxSize, bold, cp);
    if (auto it = m_glyphs.find(k); it != m_glyphs.end()) {
        return it->second.w > 0 ? &it->second : nullptr;
    }

    FT_Face f = m_impl->face(bold);
    FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(pxSize));
    FT_UInt index = FT_Get_Char_Index(f, cp);
    if (index == 0) {
        index = FT_Get_Char_Index(f, U'?'); // missing glyph: visible, not tofu
    }
    AtlasGlyph g;
    if (FT_Load_Glyph(f, index, kLoadFlags | FT_LOAD_RENDER) == 0) {
        const FT_Bitmap& bm = f->glyph->bitmap;
        g.w = static_cast<int>(bm.width);
        g.h = static_cast<int>(bm.rows);
        g.bearingX = f->glyph->bitmap_left;
        g.bearingY = f->glyph->bitmap_top;
        if (g.w > 0 && g.h > 0) {
            if (m_shelfX + g.w + 1 > kSize) {
                m_shelfX = 1;
                m_shelfY += m_shelfH + 1;
                m_shelfH = 0;
            }
            if (m_shelfY + g.h + 1 > kSize) {
                // Full: the glyph is cached blank until reset() clears the atlas.
                m_full = true;
                m_glyphs.emplace(k, AtlasGlyph{});
                return nullptr;
            }
            g.u = m_shelfX;
            g.v = m_shelfY;
            for (int y = 0; y < g.h; ++y) {
                std::memcpy(&m_pixels[std::size_t(g.v + y) * kSize + std::size_t(g.u)],
                            bm.buffer + std::ptrdiff_t(y) * bm.pitch,
                            std::size_t(g.w));
            }
            m_shelfX += g.w + 1;
            m_shelfH = std::max(m_shelfH, g.h);
            markDirty({g.u, g.v, g.w, g.h});
        }
    }
    auto [it, _] = m_glyphs.emplace(k, g);
    return it->second.w > 0 ? &it->second : nullptr;
}

void FontAtlas::reset() {
    m_glyphs.clear();
    std::fill(m_pixels.begin(), m_pixels.end(), std::uint8_t{0});
    m_pixels[0] = 255; // the white texel flat fills sample (draw_data.h)
    m_shelfX = m_shelfY = 1;
    m_shelfH = 0;
    m_full = false;
    m_dirty = {0, 0, kSize, kSize};
}

void FontAtlas::markDirty(Rect r) {
    if (m_dirty.empty()) {
        m_dirty = r;
        return;
    }
    const int x0 = std::min(m_dirty.x, r.x), y0 = std::min(m_dirty.y, r.y);
    const int x1 = std::max(m_dirty.right(), r.right()), y1 = std::max(m_dirty.bottom(), r.bottom());
    m_dirty = {x0, y0, x1 - x0, y1 - y0};
}

CellMetrics measureCellMetrics(FontAtlas& atlas, const Theme& theme, int scale) {
    CellMetrics m;
    m.scale = scale;
    m.grid = atlas.measure(theme.fonts.grid * scale, theme.lineHeights.grid);
    m.small = atlas.measure(theme.fonts.small * scale, theme.lineHeights.small);
    return m;
}

} // namespace kr::ui
