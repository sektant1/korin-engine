#include "vimkorin/text_view.hpp"

#include <algorithm>

namespace vimkorin {

bool CursorBlink::visible(const Theme& theme, Mode mode, bool focused, std::int64_t now) const {
    if (mode != Mode::insert || !focused || theme.reduce_motion) return true;
    const auto elapsed = now - start_;
    const int delay = std::max(0, theme.cursor.first_blink_ms);
    const int half = std::max(1, theme.cursor.blink_cycle_ms / 2);
    return elapsed < delay || ((elapsed - delay) / half) % 2 != 0;
}

std::int64_t CursorBlink::next_deadline(const Theme& theme, Mode mode, bool focused,
                                      std::int64_t now) const {
    if (mode != Mode::insert || !focused || theme.reduce_motion) return -1;
    const auto first = start_ + std::max(0, theme.cursor.first_blink_ms);
    if (now < first) return first;
    const int half = std::max(1, theme.cursor.blink_cycle_ms / 2);
    return first + ((now - first) / half + 1) * half;
}

void draw_text_view(Canvas& canvas, const TextState& state, Rect bounds, bool focused,
                    bool cursor_visible) {
    if (bounds.empty()) return;
    canvas.fill(bounds, Token::code_bg);
    const auto& grid = state.grid;
    const int cw = canvas.metrics().cell_w(), ch = canvas.metrics().cell_h();
    const int rows = std::min(grid.rows, bounds.h / ch);
    const int cols = std::min(grid.cols, bounds.w / cw);
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            const auto index = static_cast<std::size_t>(row * grid.cols + col);
            if (index >= grid.cells.size()) continue;
            const auto& cell = grid.cells[index];
            if (cell.width == 0) continue;
            const Rect rect{bounds.x + col * cw, bounds.y + row * ch,
                            std::min(std::max(1, cell.width), cols - col) * cw, ch};
            const bool cursor = row == state.cursor.row && col == state.cursor.col;
            const bool block = cursor && focused && cursor_visible;
            canvas.fill(rect, block ? Token::accent : cell.background);
            canvas.cluster(rect, block ? Token::desk : cell.foreground, cell.text, cell.bold);
            if (cursor && !focused)
                canvas.outline(rect, canvas.theme().lines.border, Token::accent);
        }
    }
}

}
