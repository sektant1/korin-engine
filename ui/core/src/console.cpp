#include "korin/ui/console.h"

#include "korin/ui/draw_list.h"

#include <algorithm>

namespace kr::ui {

namespace {

// Splits a leading marker word ("ok", "warning:") off an output line.
std::vector<TextRun> line_runs(const ConsoleLine& line, int x, int cols, int adv) {
    std::vector<TextRun> runs;
    auto add = [&](std::string_view prefix, Token prefix_color, const std::string& rest, Token rest_color) {
        int room = cols;
        if (!prefix.empty()) {
            runs.push_back({x, std::string(prefix), prefix_color, false});
            const int used = codepoint_count(std::string(prefix)) + 1;
            x += used * adv;
            room -= used;
        }
        const std::string shown = ellipsize(rest, room);
        if (!shown.empty()) {
            runs.push_back({x, shown, rest_color, false});
        }
    };
    const std::string& t = line.text;
    switch (line.kind) {
    case ConsoleLine::Kind::input:
        add(kPromptGlyph, Token::accent, t, Token::code_text);
        break;
    case ConsoleLine::Kind::error:
        add("error:", Token::accent, t, Token::code_text);
        break;
    case ConsoleLine::Kind::output:
        if (t == "ok" || t.starts_with("ok ")) {
            add("ok", Token::code_str, t.size() > 3 ? t.substr(3) : std::string(), Token::muted);
        } else if (t.starts_with("warning: ")) {
            add("warning:", Token::accent, t.substr(9), Token::muted);
        } else if (t.starts_with("error: ")) {
            add("error:", Token::accent, t.substr(7), Token::muted);
        } else {
            add({}, Token::muted, t, Token::muted);
        }
        break;
    }
    return runs;
}

} // namespace

ConsoleLayout layout_console(const std::deque<ConsoleLine>& log,
                             const LineEditor& input,
                             Rect window,
                             const Theme& theme,
                             const CellMetrics& m) {
    ConsoleLayout L;
    const int cell_h = std::max(1, m.cell_h());
    const int adv = std::max(1, m.cell_w());
    const int pad_x = m.px(theme.spacing.s5);
    const int pad_y = m.px(theme.spacing.s3);
    const int border = m.px(theme.lines.border);
    L.text_h = cell_h;

    const int wanted = static_cast<int>(static_cast<float>(window.h) * theme.console.height_ratio) / cell_h;
    const int fit = (window.h - 2 * pad_y - border) / cell_h;
    const int rows = std::max(1, std::min(std::max(theme.console.min_rows, wanted), fit));

    L.area = {window.x, window.y, window.w, std::min(window.h, rows * cell_h + 2 * pad_y + border)};
    L.border = {window.x, L.area.bottom() - border, window.w, border};

    const int x0 = window.x + pad_x;
    const int cols = std::max(1, (window.w - 2 * pad_x) / adv);
    const int top = window.y + pad_y;

    const int log_rows = rows - 1;
    const int shown = std::min(log_rows, static_cast<int>(log.size()));
    const int first_row = log_rows - shown;
    for (int i = 0; i < shown; ++i) {
        const auto& line = log[log.size() - static_cast<std::size_t>(shown - i)];
        L.rows.push_back({top + (first_row + i) * cell_h, line_runs(line, x0, cols, adv)});
    }
    ConsoleRow prompt{top + (rows - 1) * cell_h, {}};
    append_prompt(prompt.runs, x0, cols, input.text(), input.cursor(), m);
    L.rows.push_back(std::move(prompt));
    return L;
}

void draw_console(Canvas& c, const ConsoleLayout& L) {
    c.fill(L.area, Token::code_bg);
    c.fill(L.border, Token::line);
    for (const auto& row : L.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, L.text_h, FontRole::grid, r.color, r.text, r.bold);
        }
    }
}

} // namespace kr::ui
