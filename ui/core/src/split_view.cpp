#include "korin/ui/split_view.h"

namespace kr::ui {

CellRect gridFor(Rect a, const CellMetrics& m) {
    return {0, 0, m.cellW() > 0 ? a.w / m.cellW() : 0, m.cellH() > 0 ? a.h / m.cellH() : 0};
}

Rect cellsToPx(CellRect r, CellRect grid, Rect a, const CellMetrics& m) {
    Rect p{a.x + (r.col - grid.col) * m.cellW(),
           a.y + (r.row - grid.row) * m.cellH(),
           r.cols * m.cellW(),
           r.rows * m.cellH()};
    if (r.right() == grid.right() && r.cols > 0) {
        p.w = a.right() - p.x;
    }
    if (r.bottom() == grid.bottom() && r.rows > 0) {
        p.h = a.bottom() - p.y;
    }
    return p;
}

std::vector<WindowView> drawSplitView(Canvas& c, const Layout& layout, CellRect grid, Rect area) {
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    const int border = m.px(th.lines.border);
    std::vector<WindowView> views;

    for (const auto& w : layout.windows) {
        const Rect p = cellsToPx(w.rect, grid, area, m);
        c.fill(p, Token::Editor);
        views.push_back({w.id, w.rect, p});
    }
    for (const auto& s : layout.separators) {
        const Rect p = cellsToPx(s.rect, grid, area, m);
        if (p.empty()) {
            continue;
        }
        c.fill(p, Token::Editor);
        if (s.axis == SplitAxis::Vertical) {
            c.vline(p.x + (p.w - border) / 2, p.y, p.h, th.lines.border, Token::Line);
        } else {
            c.hline(p.x, p.y + (p.h - border) / 2, p.w, th.lines.border, Token::Line);
        }
    }
    return views;
}

void drawFocusOutline(Canvas& c, const std::vector<WindowView>& views, WindowId focused) {
    for (const auto& v : views) {
        if (v.id == focused && !v.px.empty()) {
            c.outline(v.px, c.theme().lines.border, Token::Accent);
        }
    }
}

} // namespace kr::ui
