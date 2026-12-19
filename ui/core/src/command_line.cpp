#include "korin/ui/command_line.h"

#include "korin/ui/draw_list.h"
#include "korin/ui/modal_input.h"

#include <algorithm>

namespace kr::ui {

namespace {

// Code points [from, from + n) of `s`.
std::string slice(const std::string& s, int from, int n) {
    std::string out;
    int k = 0;
    for (std::size_t i = 0; i < s.size() && k < from + n; ++k) {
        const std::size_t start = i;
        nextCodepoint(s, i);
        if (k >= from) {
            out.append(s, start, i - start);
        }
    }
    return out;
}

} // namespace

CommandLineView commandLineView(const ModalInput& in) {
    CommandLineView v;
    v.mode = in.mode();
    v.text = in.commandLine().text();
    v.cursor = in.commandLine().cursor();
    v.message = in.message();
    v.pending = in.pendingKeys();
    return v;
}

int commandLineHeight(const CellMetrics& m) {
    return m.cellH();
}

void appendPrompt(
    std::vector<TextRun>& runs, int x, int cols, const std::string& text, int cursor, const CellMetrics& m) {
    const int adv = m.cellW();
    runs.push_back({x, kPromptGlyph, Token::Accent, false});
    // The prompt and a space take 2 cells; the cursor needs one cell of its own past the end.
    const int room = std::max(1, cols - 2);
    const int first = std::max(0, cursor - room + 1);
    const std::string shown = slice(text, first, room);
    if (!shown.empty()) {
        runs.push_back({x + 2 * adv, shown, Token::CodeText, false});
    }
    runs.push_back({x + (2 + cursor - first) * adv, "_", Token::Accent, false});
}

CommandLineLayout
layoutCommandLine(const CommandLineView& v, Rect area, const Theme& theme, const CellMetrics& m) {
    CommandLineLayout l;
    l.area = area;
    l.textY = area.y;
    l.textH = m.cellH();
    const int adv = m.cellW();
    const int padX = m.px(theme.spacing.s5);
    const int x0 = area.x + padX;
    const int innerCols = std::max(0, (area.w - 2 * padX) / std::max(1, adv));

    int pendingCols = 0;
    if (!v.pending.empty()) {
        pendingCols = codepointCount(v.pending);
        l.runs.push_back({area.right() - padX - pendingCols * adv, v.pending, Token::Muted, false});
        pendingCols += 1; // a gap before it
    }
    const int cols = std::max(0, innerCols - pendingCols);

    if (v.mode == Mode::Command) {
        appendPrompt(l.runs, x0, cols, v.text, v.cursor, m);
    } else if (v.mode == Mode::Insert) {
        // A mode message, not input: no prompt before it (as in vim).
        l.runs.push_back({x0, "-- INSERT --", Token::Text, true});
    } else if (!v.message.ok || !v.message.message.empty()) {
        l.runs.push_back({x0, kPromptGlyph, Token::Accent, false});
        int x = x0 + 2 * adv;
        int room = cols - 2;
        if (!v.message.ok) {
            const std::string prefix = "error:";
            l.runs.push_back({x, prefix, Token::Accent, false});
            x += 7 * adv;
            room -= 7;
        }
        const std::string text = ellipsize(v.message.message, room);
        if (!text.empty()) {
            l.runs.push_back({x, text, Token::CodeText, false});
        }
    }
    return l;
}

void drawCommandLine(Canvas& c, const CommandLineLayout& l) {
    c.fill(l.area, Token::CodeBg);
    for (const auto& r : l.runs) {
        c.text(r.x, l.textY, l.textH, FontRole::Grid, r.color, r.text, r.bold);
    }
}

} // namespace kr::ui
