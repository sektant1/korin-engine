#include "korin/ui/text_view.h"

#include <algorithm>

namespace kr::ui {

bool CursorBlink::visible(const Theme& theme, Mode mode, bool focused, std::int64_t now) const {
    if (mode != Mode::Insert || !focused || theme.reduceMotion) {
        return true;
    }
    const auto elapsed = now - m_start;
    const int delay = std::max(0, theme.cursor.firstBlinkMs);
    const int half = std::max(1, theme.cursor.blinkCycleMs / 2);
    return elapsed < delay || ((elapsed - delay) / half) % 2 != 0;
}

std::int64_t CursorBlink::nextDeadline(const Theme& theme, Mode mode, bool focused, std::int64_t now) const {
    if (mode != Mode::Insert || !focused || theme.reduceMotion) {
        return -1;
    }
    const auto first = m_start + std::max(0, theme.cursor.firstBlinkMs);
    if (now < first) {
        return first;
    }
    const int half = std::max(1, theme.cursor.blinkCycleMs / 2);
    return first + ((now - first) / half + 1) * half;
}

// Draws runs, not cells: a row's backgrounds merge into one fill per colour (the view is
// already code_bg) and neighbouring one-code-point cells of one style into one text
// command. Wide cells, clusters of several code points and the cursor stay per cell.
void drawTextView(Canvas& canvas, const TextState& state, Rect bounds, bool focused, bool cursorVisible) {
    if (bounds.empty()) {
        return;
    }
    canvas.fill(bounds, Token::CodeBg);
    const auto& grid = state.grid;
    const int cw = canvas.metrics().cellW(), ch = canvas.metrics().cellH();
    const int rows = std::min(grid.rows, bounds.h / ch);
    const int cols = std::min(grid.cols, bounds.w / cw);
    std::string run;
    for (int row = 0; row < rows; ++row) {
        const int y = bounds.y + row * ch;
        auto cellAt = [&](int col) -> const TextCell* {
            const auto index = static_cast<std::size_t>(row * grid.cols + col);
            return index < grid.cells.size() ? &grid.cells[index] : nullptr;
        };
        // backgrounds
        for (int col = 0; col < cols;) {
            const TextCell* c = cellAt(col);
            if (!c || c->background == Token::CodeBg) {
                ++col;
                continue;
            }
            int end = col + 1;
            while (end < cols && cellAt(end) && cellAt(end)->background == c->background) {
                ++end;
            }
            canvas.fill({bounds.x + col * cw, y, (end - col) * cw, ch}, c->background);
            col = end;
        }
        // text
        int runCol = 0, runEnd = 0;
        Token runFg = Token::CodeText;
        bool runBold = false, runInk = false;
        auto flush = [&] {
            if (runInk) {
                canvas.gridRun({bounds.x + runCol * cw, y, (runEnd - runCol) * cw, ch}, runFg, run, runBold);
            }
            run.clear();
            runInk = false;
        };
        for (int col = 0; col < cols; ++col) {
            const TextCell* c = cellAt(col);
            if (!c || c->width == 0) {
                continue;
            }
            const bool cursor = row == state.cursor.row && col == state.cursor.col;
            const bool simple = c->width == 1 && !cursor && !c->text.empty() && codepointCount(c->text) == 1;
            if (!simple) {
                flush();
                const Rect rect{bounds.x + col * cw, y, std::min(std::max(1, c->width), cols - col) * cw, ch};
                const bool block = cursor && focused && cursorVisible;
                if (block) {
                    canvas.fill(rect, Token::Accent);
                }
                canvas.cluster(rect, block ? Token::Desk : c->foreground, c->text, c->bold);
                if (cursor && !focused) {
                    canvas.outline(rect, canvas.theme().lines.border, Token::Accent);
                }
                continue;
            }
            const bool blank = c->text == " ";
            if (!run.empty() &&
                (runEnd != col || (!blank && runInk && (c->foreground != runFg || c->bold != runBold)))) {
                flush();
            }
            if (run.empty()) {
                runCol = col;
            }
            if (!blank && !runInk) {
                if (!run.empty()) { // leading blanks: start the run at this cell
                    run.clear();
                    runCol = col;
                }
                runFg = c->foreground;
                runBold = c->bold;
                runInk = true;
            }
            run += c->text;
            runEnd = col + 1;
        }
        flush();
    }
}

} // namespace kr::ui
