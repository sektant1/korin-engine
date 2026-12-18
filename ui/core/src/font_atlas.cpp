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

std::span<const unsigned char> embedded_font_ttf(bool bold) {
    return bold ? std::span<const unsigned char>(kBoldTtf) : std::span<const unsigned char>(kRegularTtf);
}

struct FontAtlas::Impl {
    FT_Library lib = nullptr;
    FT_Face regular = nullptr;
    FT_Face bold = nullptr;

    FT_Face face(bool b) const { return b ? bold : regular; }
};

FontAtlas::FontAtlas() : impl_(std::make_unique<Impl>()), pixels_(std::size_t(kSize) * kSize, 0) {
    if (FT_Init_FreeType(&impl_->lib)) {
        fatal("FT_Init_FreeType failed");
    }
    if (FT_New_Memory_Face(impl_->lib, kRegularTtf, sizeof kRegularTtf, 0, &impl_->regular) ||
        FT_New_Memory_Face(impl_->lib, kBoldTtf, sizeof kBoldTtf, 0, &impl_->bold)) {
        fatal("cannot load embedded font");
    }
    init_check();
    pixels_[0] = 255;
}

FontAtlas::FontAtlas(const std::string& regular_ttf, const std::string& bold_ttf)
    : impl_(std::make_unique<Impl>()), pixels_(std::size_t(kSize) * kSize, 0) {
    if (FT_Init_FreeType(&impl_->lib)) {
        fatal("FT_Init_FreeType failed");
    }
    if (FT_New_Face(impl_->lib, regular_ttf.c_str(), 0, &impl_->regular)) {
        fatal("cannot load font: " + regular_ttf);
    }
    if (FT_New_Face(impl_->lib, bold_ttf.c_str(), 0, &impl_->bold)) {
        fatal("cannot load font: " + bold_ttf);
    }
    init_check();
    pixels_[0] = 255;
}

void FontAtlas::init_check() {
    if (!FT_IS_FIXED_WIDTH(impl_->regular) || !FT_IS_FIXED_WIDTH(impl_->bold)) {
        fatal("UI font must be monospace");
    }
}

FontAtlas::~FontAtlas() {
    if (impl_->bold) {
        FT_Done_Face(impl_->bold);
    }
    if (impl_->regular) {
        FT_Done_Face(impl_->regular);
    }
    if (impl_->lib) {
        FT_Done_FreeType(impl_->lib);
    }
}

FontMetrics FontAtlas::measure(int px_size, float line_ratio) {
    FT_Face f = impl_->regular;
    FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(px_size));
    if (FT_Load_Char(f, 'M', kLoadFlags)) {
        fatal("cannot load 'M'");
    }
    FontMetrics m;
    m.px_size = px_size;
    m.advance = static_cast<int>(std::lround(static_cast<double>(f->glyph->advance.x) / 64.0));
    m.line_h = line_height_px(px_size, line_ratio);
    m.ascent = static_cast<int>(std::lround(static_cast<double>(f->size->metrics.ascender) / 64.0));
    m.descent = static_cast<int>(std::lround(static_cast<double>(-f->size->metrics.descender) / 64.0));
    return m;
}

const AtlasGlyph* FontAtlas::glyph(int px_size, bool bold, char32_t cp) {
    const auto k = key(px_size, bold, cp);
    if (auto it = glyphs_.find(k); it != glyphs_.end()) {
        return it->second.w > 0 ? &it->second : nullptr;
    }

    FT_Face f = impl_->face(bold);
    FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(px_size));
    FT_UInt index = FT_Get_Char_Index(f, cp);
    if (index == 0) {
        index = FT_Get_Char_Index(f, U'?'); // missing glyph: visible, not tofu
    }
    AtlasGlyph g;
    if (FT_Load_Glyph(f, index, kLoadFlags | FT_LOAD_RENDER) == 0) {
        const FT_Bitmap& bm = f->glyph->bitmap;
        g.w = static_cast<int>(bm.width);
        g.h = static_cast<int>(bm.rows);
        g.bearing_x = f->glyph->bitmap_left;
        g.bearing_y = f->glyph->bitmap_top;
        if (g.w > 0 && g.h > 0) {
            if (shelf_x_ + g.w + 1 > kSize) {
                shelf_x_ = 1;
                shelf_y_ += shelf_h_ + 1;
                shelf_h_ = 0;
            }
            if (shelf_y_ + g.h + 1 > kSize) {
                // Full: the glyph is cached blank until reset() clears the atlas.
                full_ = true;
                glyphs_.emplace(k, AtlasGlyph{});
                return nullptr;
            }
            g.u = shelf_x_;
            g.v = shelf_y_;
            for (int y = 0; y < g.h; ++y) {
                std::memcpy(&pixels_[std::size_t(g.v + y) * kSize + std::size_t(g.u)],
                            bm.buffer + std::ptrdiff_t(y) * bm.pitch,
                            std::size_t(g.w));
            }
            shelf_x_ += g.w + 1;
            shelf_h_ = std::max(shelf_h_, g.h);
            mark_dirty({g.u, g.v, g.w, g.h});
        }
    }
    auto [it, _] = glyphs_.emplace(k, g);
    return it->second.w > 0 ? &it->second : nullptr;
}

void FontAtlas::reset() {
    glyphs_.clear();
    std::fill(pixels_.begin(), pixels_.end(), std::uint8_t{0});
    pixels_[0] = 255; // the white texel flat fills sample (draw_data.h)
    shelf_x_ = shelf_y_ = 1;
    shelf_h_ = 0;
    full_ = false;
    dirty_ = {0, 0, kSize, kSize};
}

void FontAtlas::mark_dirty(Rect r) {
    if (dirty_.empty()) {
        dirty_ = r;
        return;
    }
    const int x0 = std::min(dirty_.x, r.x), y0 = std::min(dirty_.y, r.y);
    const int x1 = std::max(dirty_.right(), r.right()), y1 = std::max(dirty_.bottom(), r.bottom());
    dirty_ = {x0, y0, x1 - x0, y1 - y0};
}

CellMetrics measure_cell_metrics(FontAtlas& atlas, const Theme& theme, int scale) {
    CellMetrics m;
    m.scale = scale;
    m.grid = atlas.measure(theme.fonts.grid * scale, theme.line_heights.grid);
    m.small = atlas.measure(theme.fonts.small * scale, theme.line_heights.small);
    return m;
}

} // namespace kr::ui
