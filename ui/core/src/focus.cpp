#include "korin/ui/focus.h"

#include <climits>
#include <tuple>

namespace kr::ui {

std::optional<Direction> focusDirection(const KeyEvent& ev) {
    if (!ev.ctrlOnly()) {
        return std::nullopt;
    }
    switch (ev.key) {
    case U'h':
        return Direction::Left;
    case U'j':
        return Direction::Down;
    case U'k':
        return Direction::Up;
    case U'l':
        return Direction::Right;
    default:
        return std::nullopt;
    }
}

namespace {

struct Span {
    int lo, hi;
}; // [lo, hi)

int distanceTo(Span s, int p) {
    if (p < s.lo) {
        return s.lo - p;
    }
    if (p >= s.hi) {
        return p - s.hi + 1;
    }
    return 0;
}

} // namespace

WindowId focusNeighbor(const Layout& layout, WindowId current, Direction dir, std::optional<int> anchor) {
    const WindowRect* cur = layout.find(current);
    if (!cur) {
        return current;
    }
    const CellRect c = cur->rect;
    const bool horizontal = dir == Direction::Left || dir == Direction::Right;
    const Span curPerp = horizontal ? Span{c.row, c.bottom()} : Span{c.col, c.right()};
    const int a = anchor.value_or(curPerp.lo);

    WindowId best = current;
    std::tuple<int, int, int> bestKey{INT_MAX, INT_MAX, INT_MAX};
    for (const auto& w : layout.windows) {
        if (w.id == current || w.rect.cols <= 0 || w.rect.rows <= 0) {
            continue;
        }
        const CellRect r = w.rect;
        int gap = -1;
        switch (dir) {
        case Direction::Right:
            if (r.col >= c.right()) {
                gap = r.col - c.right();
            }
            break;
        case Direction::Left:
            if (r.right() <= c.col) {
                gap = c.col - r.right();
            }
            break;
        case Direction::Down:
            if (r.row >= c.bottom()) {
                gap = r.row - c.bottom();
            }
            break;
        case Direction::Up:
            if (r.bottom() <= c.row) {
                gap = c.row - r.bottom();
            }
            break;
        }
        if (gap < 0) {
            continue;
        }
        const Span perp = horizontal ? Span{r.row, r.bottom()} : Span{r.col, r.right()};
        if (perp.hi <= curPerp.lo || perp.lo >= curPerp.hi) {
            continue; // no overlap
        }
        const std::tuple<int, int, int> key{gap, distanceTo(perp, a), perp.lo};
        if (key < bestKey) {
            bestKey = key;
            best = w.id;
        }
    }
    return best;
}

} // namespace kr::ui
