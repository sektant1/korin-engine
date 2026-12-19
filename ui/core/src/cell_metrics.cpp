#include "korin/ui/cell_metrics.h"

namespace kr::ui {

namespace {
FontMetrics makeFont(int pxSize, float lineRatio, float adv, float asc, float desc) {
    FontMetrics f;
    f.pxSize = pxSize;
    f.advance = static_cast<int>(std::lround(static_cast<float>(pxSize) * adv));
    f.lineH = lineHeightPx(pxSize, lineRatio);
    f.ascent = static_cast<int>(std::lround(static_cast<float>(pxSize) * asc));
    f.descent = static_cast<int>(std::lround(static_cast<float>(pxSize) * desc));
    return f;
}
} // namespace

CellMetrics
makeCellMetrics(const Theme& theme, int scale, float advancePerEm, float ascentPerEm, float descentPerEm) {
    CellMetrics m;
    m.scale = scale;
    m.grid =
        makeFont(theme.fonts.grid * scale, theme.lineHeights.grid, advancePerEm, ascentPerEm, descentPerEm);
    m.small =
        makeFont(theme.fonts.small * scale, theme.lineHeights.small, advancePerEm, ascentPerEm, descentPerEm);
    return m;
}

} // namespace kr::ui
