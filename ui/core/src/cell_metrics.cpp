#include "vimkorin/cell_metrics.hpp"

namespace vimkorin {

namespace {
FontMetrics make_font(int px_size, float line_ratio, float adv, float asc, float desc) {
    FontMetrics f;
    f.px_size = px_size;
    f.advance = static_cast<int>(std::lround(static_cast<float>(px_size) * adv));
    f.line_h  = line_height_px(px_size, line_ratio);
    f.ascent  = static_cast<int>(std::lround(static_cast<float>(px_size) * asc));
    f.descent = static_cast<int>(std::lround(static_cast<float>(px_size) * desc));
    return f;
}
}  // namespace

CellMetrics make_cell_metrics(const Theme& theme, int scale, float advance_per_em,
                              float ascent_per_em, float descent_per_em) {
    CellMetrics m;
    m.scale = scale;
    m.grid  = make_font(theme.fonts.grid * scale, theme.line_heights.grid, advance_per_em,
                        ascent_per_em, descent_per_em);
    m.small = make_font(theme.fonts.small * scale, theme.line_heights.small, advance_per_em,
                        ascent_per_em, descent_per_em);
    return m;
}

}  // namespace vimkorin
