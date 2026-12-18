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
        next_codepoint(s, i);
        if (k >= from) {
            out.append(s, start, i - start);
        }
    }
    return out;
}

} // namespace

CommandLineView command_line_view(const ModalInput& in) {
    CommandLineView v;
    v.mode = in.mode();
    v.text = in.command_line().text();
    v.cursor = in.command_line().cursor();
    v.message = in.message();
    v.pending = in.pending_keys();
    return v;
}

int command_line_height(const CellMetrics& m) {
    return m.cell_h();
}

void append_prompt(
    std::vector<TextRun>& runs, int x, int cols, const std::string& text, int cursor, const CellMetrics& m) {
    const int adv = m.cell_w();
    runs.push_back({x, kPromptGlyph, Token::accent, false});
    // The prompt and a space take 2 cells; the cursor needs one cell of its own past the end.
    const int room = std::max(1, cols - 2);
    const int first = std::max(0, cursor - room + 1);
    const std::string shown = slice(text, first, room);
    if (!shown.empty()) {
        runs.push_back({x + 2 * adv, shown, Token::code_text, false});
    }
    runs.push_back({x + (2 + cursor - first) * adv, "_", Token::accent, false});
}

CommandLineLayout
layout_command_line(const CommandLineView& v, Rect area, const Theme& theme, const CellMetrics& m) {
    CommandLineLayout L;
    L.area = area;
    L.text_y = area.y;
    L.text_h = m.cell_h();
    const int adv = m.cell_w();
    const int pad_x = m.px(theme.spacing.s5);
    const int x0 = area.x + pad_x;
    const int inner_cols = std::max(0, (area.w - 2 * pad_x) / std::max(1, adv));

    int pending_cols = 0;
    if (!v.pending.empty()) {
        pending_cols = codepoint_count(v.pending);
        L.runs.push_back({area.right() - pad_x - pending_cols * adv, v.pending, Token::muted, false});
        pending_cols += 1; // a gap before it
    }
    const int cols = std::max(0, inner_cols - pending_cols);

    if (v.mode == Mode::command) {
        append_prompt(L.runs, x0, cols, v.text, v.cursor, m);
    } else if (v.mode == Mode::insert) {
        // A mode message, not input: no prompt before it (as in vim).
        L.runs.push_back({x0, "-- INSERT --", Token::text, true});
    } else if (!v.message.ok || !v.message.message.empty()) {
        L.runs.push_back({x0, kPromptGlyph, Token::accent, false});
        int x = x0 + 2 * adv;
        int room = cols - 2;
        if (!v.message.ok) {
            const std::string prefix = "error:";
            L.runs.push_back({x, prefix, Token::accent, false});
            x += 7 * adv;
            room -= 7;
        }
        const std::string text = ellipsize(v.message.message, room);
        if (!text.empty()) {
            L.runs.push_back({x, text, Token::code_text, false});
        }
    }
    return L;
}

void draw_command_line(Canvas& c, const CommandLineLayout& L) {
    c.fill(L.area, Token::code_bg);
    for (const auto& r : L.runs) {
        c.text(r.x, L.text_y, L.text_h, FontRole::grid, r.color, r.text, r.bold);
    }
}

} // namespace kr::ui
