#include "korin/ui/focus.h"

#include <climits>
#include <tuple>

namespace kr::ui {

std::optional<Direction> focus_direction(const KeyEvent& ev) {
    if (!ev.ctrl_only()) {
        return std::nullopt;
    }
    switch (ev.key) {
    case U'h':
        return Direction::left;
    case U'j':
        return Direction::down;
    case U'k':
        return Direction::up;
    case U'l':
        return Direction::right;
    default:
        return std::nullopt;
    }
}

namespace {

struct Span {
    int lo, hi;
}; // [lo, hi)

int distance_to(Span s, int p) {
    if (p < s.lo) {
        return s.lo - p;
    }
    if (p >= s.hi) {
        return p - s.hi + 1;
    }
    return 0;
}

} // namespace

WindowId focus_neighbor(const Layout& layout, WindowId current, Direction dir, std::optional<int> anchor) {
    const WindowRect* cur = layout.find(current);
    if (!cur) {
        return current;
    }
    const CellRect c = cur->rect;
    const bool horizontal = dir == Direction::left || dir == Direction::right;
    const Span cur_perp = horizontal ? Span{c.row, c.bottom()} : Span{c.col, c.right()};
    const int a = anchor.value_or(cur_perp.lo);

    WindowId best = current;
    std::tuple<int, int, int> best_key{INT_MAX, INT_MAX, INT_MAX};
    for (const auto& w : layout.windows) {
        if (w.id == current || w.rect.cols <= 0 || w.rect.rows <= 0) {
            continue;
        }
        const CellRect r = w.rect;
        int gap = -1;
        switch (dir) {
        case Direction::right:
            if (r.col >= c.right()) {
                gap = r.col - c.right();
            }
            break;
        case Direction::left:
            if (r.right() <= c.col) {
                gap = c.col - r.right();
            }
            break;
        case Direction::down:
            if (r.row >= c.bottom()) {
                gap = r.row - c.bottom();
            }
            break;
        case Direction::up:
            if (r.bottom() <= c.row) {
                gap = c.row - r.bottom();
            }
            break;
        }
        if (gap < 0) {
            continue;
        }
        const Span perp = horizontal ? Span{r.row, r.bottom()} : Span{r.col, r.right()};
        if (perp.hi <= cur_perp.lo || perp.lo >= cur_perp.hi) {
            continue; // no overlap
        }
        const std::tuple<int, int, int> key{gap, distance_to(perp, a), perp.lo};
        if (key < best_key) {
            best_key = key;
            best = w.id;
        }
    }
    return best;
}

} // namespace kr::ui
