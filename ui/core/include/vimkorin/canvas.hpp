// Canvas: the only way widgets draw. It reads every color from the theme (by token)
// and every size from CellMetrics, and turns lines into whole-pixel rects.
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/draw_list.hpp"
#include "vimkorin/theme.hpp"

#include <string>

namespace vimkorin {

enum class LineStyle : unsigned char { solid, dashed };

class Canvas {
public:
    Canvas(const Theme& theme, const CellMetrics& metrics, DrawList& out)
        : theme_(theme), m_(metrics), out_(out) {}

    const Theme& theme() const { return theme_; }
    const CellMetrics& metrics() const { return m_; }

    void fill(Rect r, Token color);
    // A host image (a game view's render target) over `r`; nothing for kNoTexture or
    // an empty rect.
    void image(Rect r, TextureId texture, UvRect uv = {});

    // Horizontal / vertical line starting at (x, y) in physical px, `length` px long.
    // `width_logical` is in logical px (1 for borders, 2-3 for accent edges) and is
    // multiplied by the integer scale. Dashed lines use the theme's 3-on / 3-off
    // pattern, also scaled.
    void hline(int x, int y, int length, int width_logical, Token color,
               LineStyle style = LineStyle::solid);
    void vline(int x, int y, int length, int width_logical, Token color,
               LineStyle style = LineStyle::solid);
    // 1 px border drawn inside `r` (logical width, scaled).
    void outline(Rect r, int width_logical, Token color);

    // Text on the grid of `role`. Returns the x just past the run.
    int text(int x, int y, int box_h, FontRole role, Token color, const std::string& utf8,
              bool bold = false);
    void cluster(Rect cell, Token color, const std::string& utf8, bool bold = false);
    // One code point per grid cell from run.x, clipped to `run` (a row of grid cells).
    void grid_run(Rect run, Token color, const std::string& utf8, bool bold = false);

private:
    void line(int x, int y, int length, int width_logical, Token color, LineStyle style,
              bool horizontal);

    const Theme& theme_;
    const CellMetrics& m_;
    DrawList& out_;
};

}  // namespace vimkorin
