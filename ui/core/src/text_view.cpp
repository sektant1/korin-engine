#include "korin/ui/text_view.h"

#include <algorithm>

namespace kr::ui {

bool CursorBlink::visible(const Theme& theme, Mode mode, bool focused, std::int64_t now) const {
    if (mode != Mode::insert || !focused || theme.reduce_motion) {
        return true;
    }
    const auto elapsed = now - start_;
    const int delay = std::max(0, theme.cursor.first_blink_ms);
    const int half = std::max(1, theme.cursor.blink_cycle_ms / 2);
    return elapsed < delay || ((elapsed - delay) / half) % 2 != 0;
}

std::int64_t CursorBlink::next_deadline(const Theme& theme, Mode mode, bool focused, std::int64_t now) const {
    if (mode != Mode::insert || !focused || theme.reduce_motion) {
        return -1;
    }
    const auto first = start_ + std::max(0, theme.cursor.first_blink_ms);
    if (now < first) {
        return first;
    }
    const int half = std::max(1, theme.cursor.blink_cycle_ms / 2);
    return first + ((now - first) / half + 1) * half;
}

// Draws runs, not cells: a row's backgrounds merge into one fill per colour (the view is
// already code_bg) and neighbouring one-code-point cells of one style into one text
// command. Wide cells, clusters of several code points and the cursor stay per cell.
void draw_text_view(Canvas& canvas, const TextState& state, Rect bounds, bool focused, bool cursor_visible) {
    if (bounds.empty()) {
        return;
    }
    canvas.fill(bounds, Token::code_bg);
    const auto& grid = state.grid;
    const int cw = canvas.metrics().cell_w(), ch = canvas.metrics().cell_h();
    const int rows = std::min(grid.rows, bounds.h / ch);
    const int cols = std::min(grid.cols, bounds.w / cw);
    std::string run;
    for (int row = 0; row < rows; ++row) {
        const int y = bounds.y + row * ch;
        auto cell_at = [&](int col) -> const TextCell* {
            const auto index = static_cast<std::size_t>(row * grid.cols + col);
            return index < grid.cells.size() ? &grid.cells[index] : nullptr;
        };
        // backgrounds
        for (int col = 0; col < cols;) {
            const TextCell* c = cell_at(col);
            if (!c || c->background == Token::code_bg) {
                ++col;
                continue;
            }
            int end = col + 1;
            while (end < cols && cell_at(end) && cell_at(end)->background == c->background) {
                ++end;
            }
            canvas.fill({bounds.x + col * cw, y, (end - col) * cw, ch}, c->background);
            col = end;
        }
        // text
        int run_col = 0, run_end = 0;
        Token run_fg = Token::code_text;
        bool run_bold = false, run_ink = false;
        auto flush = [&] {
            if (run_ink) {
                canvas.grid_run(
                    {bounds.x + run_col * cw, y, (run_end - run_col) * cw, ch}, run_fg, run, run_bold);
            }
            run.clear();
            run_ink = false;
        };
        for (int col = 0; col < cols; ++col) {
            const TextCell* c = cell_at(col);
            if (!c || c->width == 0) {
                continue;
            }
            const bool cursor = row == state.cursor.row && col == state.cursor.col;
            const bool simple = c->width == 1 && !cursor && !c->text.empty() && codepoint_count(c->text) == 1;
            if (!simple) {
                flush();
                const Rect rect{bounds.x + col * cw, y, std::min(std::max(1, c->width), cols - col) * cw, ch};
                const bool block = cursor && focused && cursor_visible;
                if (block) {
                    canvas.fill(rect, Token::accent);
                }
                canvas.cluster(rect, block ? Token::desk : c->foreground, c->text, c->bold);
                if (cursor && !focused) {
                    canvas.outline(rect, canvas.theme().lines.border, Token::accent);
                }
                continue;
            }
            const bool blank = c->text == " ";
            if (!run.empty() &&
                (run_end != col || (!blank && run_ink && (c->foreground != run_fg || c->bold != run_bold)))) {
                flush();
            }
            if (run.empty()) {
                run_col = col;
            }
            if (!blank && !run_ink) {
                if (!run.empty()) { // leading blanks: start the run at this cell
                    run.clear();
                    run_col = col;
                }
                run_fg = c->foreground;
                run_bold = c->bold;
                run_ink = true;
            }
            run += c->text;
            run_end = col + 1;
        }
        flush();
    }
}

} // namespace kr::ui
