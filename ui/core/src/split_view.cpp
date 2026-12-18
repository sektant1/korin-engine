#include "korin/ui/split_view.h"

namespace kr::ui {

CellRect grid_for(Rect a, const CellMetrics& m) {
    return {0, 0, m.cell_w() > 0 ? a.w / m.cell_w() : 0, m.cell_h() > 0 ? a.h / m.cell_h() : 0};
}

Rect cells_to_px(CellRect r, CellRect grid, Rect a, const CellMetrics& m) {
    Rect p{a.x + (r.col - grid.col) * m.cell_w(),
           a.y + (r.row - grid.row) * m.cell_h(),
           r.cols * m.cell_w(),
           r.rows * m.cell_h()};
    if (r.right() == grid.right() && r.cols > 0) {
        p.w = a.right() - p.x;
    }
    if (r.bottom() == grid.bottom() && r.rows > 0) {
        p.h = a.bottom() - p.y;
    }
    return p;
}

std::vector<WindowView> draw_split_view(Canvas& c, const Layout& layout, CellRect grid, Rect area) {
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    const int border = m.px(th.lines.border);
    std::vector<WindowView> views;

    for (const auto& w : layout.windows) {
        const Rect p = cells_to_px(w.rect, grid, area, m);
        c.fill(p, Token::editor);
        views.push_back({w.id, w.rect, p});
    }
    for (const auto& s : layout.separators) {
        const Rect p = cells_to_px(s.rect, grid, area, m);
        if (p.empty()) {
            continue;
        }
        c.fill(p, Token::editor);
        if (s.axis == SplitAxis::vertical) {
            c.vline(p.x + (p.w - border) / 2, p.y, p.h, th.lines.border, Token::line);
        } else {
            c.hline(p.x, p.y + (p.h - border) / 2, p.w, th.lines.border, Token::line);
        }
    }
    return views;
}

void draw_focus_outline(Canvas& c, const std::vector<WindowView>& views, WindowId focused) {
    for (const auto& v : views) {
        if (v.id == focused && !v.px.empty()) {
            c.outline(v.px, c.theme().lines.border, Token::accent);
        }
    }
}

} // namespace kr::ui
