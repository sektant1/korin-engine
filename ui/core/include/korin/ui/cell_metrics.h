// Cell metrics: every size in the UI derives from these (guide 4.1, 11.3).
//
// A font role (grid text or small chrome text) has an advance and a line height in
// whole physical pixels. The grid cell is the grid role: advance x (1.2 x font size).
// The engine measures the real font (FreeType); tests use fixed numbers.
#pragma once

#include "korin/ui/geometry.h"
#include "korin/ui/theme.h"

#include <cmath>

namespace kr::ui {

enum class FontRole : unsigned char { Grid, Small };

struct FontMetrics {
    int pxSize = 0;  // font size in physical px
    int advance = 0; // monospace advance, physical px
    int lineH = 0;   // line box height, physical px
    int ascent = 0;  // physical px above the baseline
    int descent = 0; // physical px below the baseline (positive)

    // Baseline offset from the top of a line box of height `boxH`, vertically centred.
    int baselineIn(int boxH) const { return (boxH - (ascent + descent)) / 2 + ascent; }
};

struct CellMetrics {
    int scale = 1;     // integer UI scale (1x, 2x, 3x)
    FontMetrics grid;  // editor / grid text, defines the cell
    FontMetrics small; // status bar, panel titles

    int cellW() const { return grid.advance; }

    int cellH() const { return grid.lineH; }

    // Logical px -> physical px. Integer scale, so lines stay whole pixels.
    int px(int logical) const { return logical * scale; }

    const FontMetrics& font(FontRole r) const { return r == FontRole::Grid ? grid : small; }

    Rect toPx(CellRect c) const {
        return {c.col * cellW(), c.row * cellH(), c.cols * cellW(), c.rows * cellH()};
    }
};

// Line height in whole physical px for a font size and ratio (e.g. 16 px x 1.2).
inline int lineHeightPx(int pxSize, float ratio) {
    return static_cast<int>(std::lround(static_cast<float>(pxSize) * ratio));
}

// Builds metrics from an advance-per-em ratio. Used by tests and as a fallback; the
// engine fills FontMetrics from the actual font instead.
CellMetrics
makeCellMetrics(const Theme& theme, int scale, float advancePerEm, float ascentPerEm, float descentPerEm);

} // namespace kr::ui
