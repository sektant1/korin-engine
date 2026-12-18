// Cell metrics: every size in the UI derives from these (guide 4.1, 11.3).
//
// A font role (grid text or small chrome text) has an advance and a line height in
// whole physical pixels. The grid cell is the grid role: advance x (1.2 x font size).
// The engine measures the real font (FreeType); tests use fixed numbers.
#pragma once

#include "vimkorin/geometry.hpp"
#include "vimkorin/theme.hpp"

#include <cmath>

namespace vimkorin {

enum class FontRole : unsigned char { grid, small };

struct FontMetrics {
    int px_size = 0;   // font size in physical px
    int advance = 0;   // monospace advance, physical px
    int line_h  = 0;   // line box height, physical px
    int ascent  = 0;   // physical px above the baseline
    int descent = 0;   // physical px below the baseline (positive)

    // Baseline offset from the top of a line box of height `box_h`, vertically centred.
    int baseline_in(int box_h) const { return (box_h - (ascent + descent)) / 2 + ascent; }
};

struct CellMetrics {
    int scale = 1;      // integer UI scale (1x, 2x, 3x)
    FontMetrics grid;   // editor / grid text, defines the cell
    FontMetrics small;  // status bar, panel titles

    int cell_w() const { return grid.advance; }
    int cell_h() const { return grid.line_h; }
    // Logical px -> physical px. Integer scale, so lines stay whole pixels.
    int px(int logical) const { return logical * scale; }
    const FontMetrics& font(FontRole r) const { return r == FontRole::grid ? grid : small; }

    Rect to_px(CellRect c) const {
        return {c.col * cell_w(), c.row * cell_h(), c.cols * cell_w(), c.rows * cell_h()};
    }
};

// Line height in whole physical px for a font size and ratio (e.g. 16 px x 1.2).
inline int line_height_px(int px_size, float ratio) {
    return static_cast<int>(std::lround(static_cast<float>(px_size) * ratio));
}

// Builds metrics from an advance-per-em ratio. Used by tests and as a fallback; the
// engine fills FontMetrics from the actual font instead.
CellMetrics make_cell_metrics(const Theme& theme, int scale, float advance_per_em,
                              float ascent_per_em, float descent_per_em);

}  // namespace vimkorin
