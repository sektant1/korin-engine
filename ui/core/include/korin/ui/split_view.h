// Draws the frame of a split layout: window backgrounds, separators and the focus
// outline. Window contents (buffers) draw themselves into the rects it reports,
// between drawSplitView() and drawFocusOutline().
//
// - Windows fill with `editor`.
// - A separator column/row is `editor` with a 1 px `line` rule through its middle.
// - The focused window gets a 1 px `accent` outline inside its rect (guide 7:
//   focus outline, 1 px inside dense editors). The status line names it in text.
#pragma once

#include "korin/ui/canvas.h"
#include "korin/ui/layout_tree.h"

#include <vector>

namespace kr::ui {

// The cell grid that fits in a pixel area.
CellRect gridFor(Rect pxArea, const CellMetrics& m);

// A cell rect inside `grid`, in px. Rects touching the grid's right or bottom edge
// stretch to the edge of `pxArea`, so the leftover partial cell isn't a stray strip.
Rect cellsToPx(CellRect r, CellRect grid, Rect pxArea, const CellMetrics& m);

struct WindowView {
    WindowId id = kNoWindow;
    CellRect cells;
    Rect px;
};

// Draws backgrounds and separators; returns each window's rects, in layout order.
std::vector<WindowView> drawSplitView(Canvas& c, const Layout& layout, CellRect grid, Rect pxArea);

// Draws the focus outline. Call it after window contents so text never covers it.
void drawFocusOutline(Canvas& c, const std::vector<WindowView>& views, WindowId focused);

} // namespace kr::ui
