// Canvas: the only way widgets draw. It reads every color from the theme (by token)
// and every size from CellMetrics, and turns lines into whole-pixel rects.
#pragma once

#include "korin/ui/cell_metrics.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/theme.h"

#include <string>

namespace kr::ui {

enum class LineStyle : unsigned char { Solid, Dashed };

class Canvas {
  public:
    Canvas(const Theme& theme, const CellMetrics& metrics, DrawList& out)
        : m_theme(theme), m__(metrics), m_out(out) {}

    const Theme& theme() const { return m_theme; }

    const CellMetrics& metrics() const { return m__; }

    void fill(Rect r, Token color);
    // A host image (a game view's render target) over `r`; nothing for kNoTexture or
    // an empty rect.
    void image(Rect r, TextureId texture, UvRect uv = {});

    // Horizontal / vertical line starting at (x, y) in physical px, `length` px long.
    // `widthLogical` is in logical px (1 for borders, 2-3 for accent edges) and is
    // multiplied by the integer scale. Dashed lines use the theme's 3-on / 3-off
    // pattern, also scaled.
    void hline(int x, int y, int length, int widthLogical, Token color, LineStyle style = LineStyle::Solid);
    void vline(int x, int y, int length, int widthLogical, Token color, LineStyle style = LineStyle::Solid);
    // 1 px border drawn inside `r` (logical width, scaled).
    void outline(Rect r, int widthLogical, Token color);

    // Text on the grid of `role`. Returns the x just past the run.
    int text(int x, int y, int boxH, FontRole role, Token color, const std::string& utf8, bool bold = false);
    void cluster(Rect cell, Token color, const std::string& utf8, bool bold = false);
    // One code point per grid cell from run.x, clipped to `run` (a row of grid cells).
    void gridRun(Rect run, Token color, const std::string& utf8, bool bold = false);

  private:
    void line(int x, int y, int length, int widthLogical, Token color, LineStyle style, bool horizontal);

    const Theme& m_theme;
    const CellMetrics& m__;
    DrawList& m_out;
};

} // namespace kr::ui
