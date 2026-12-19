// Integer geometry. Physical-pixel rects (Rect) and grid-cell rects (CellRect).
// Nothing in the UI uses fractional coordinates, so nothing can land on a half pixel.
#pragma once

namespace kr::ui {

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;

    int right() const { return x + w; }

    int bottom() const { return y + h; }

    bool empty() const { return w <= 0 || h <= 0; }

    friend constexpr bool operator==(const Rect&, const Rect&) = default;
};

struct CellRect {
    int col = 0, row = 0, cols = 0, rows = 0;

    int right() const { return col + cols; }

    int bottom() const { return row + rows; }

    friend constexpr bool operator==(const CellRect&, const CellRect&) = default;
};

} // namespace kr::ui
