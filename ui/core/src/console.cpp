#include "korin/ui/console.h"

#include "korin/ui/draw_list.h"

#include <algorithm>

namespace kr::ui {

namespace {

// Splits a leading marker word ("ok", "warning:") off an output line.
std::vector<TextRun> lineRuns(const ConsoleLine& line, int x, int cols, int adv) {
    std::vector<TextRun> runs;
    auto add = [&](std::string_view prefix, Token prefixColor, const std::string& rest, Token restColor) {
        int room = cols;
        if (!prefix.empty()) {
            runs.push_back({x, std::string(prefix), prefixColor, false});
            const int used = codepointCount(std::string(prefix)) + 1;
            x += used * adv;
            room -= used;
        }
        const std::string shown = ellipsize(rest, room);
        if (!shown.empty()) {
            runs.push_back({x, shown, restColor, false});
        }
    };
    const std::string& t = line.text;
    switch (line.kind) {
    case ConsoleLine::Kind::Input:
        add(kPromptGlyph, Token::Accent, t, Token::CodeText);
        break;
    case ConsoleLine::Kind::Error:
        add("error:", Token::Accent, t, Token::CodeText);
        break;
    case ConsoleLine::Kind::Output:
        if (t == "ok" || t.starts_with("ok ")) {
            add("ok", Token::CodeStr, t.size() > 3 ? t.substr(3) : std::string(), Token::Muted);
        } else if (t.starts_with("warning: ")) {
            add("warning:", Token::Accent, t.substr(9), Token::Muted);
        } else if (t.starts_with("error: ")) {
            add("error:", Token::Accent, t.substr(7), Token::Muted);
        } else {
            add({}, Token::Muted, t, Token::Muted);
        }
        break;
    }
    return runs;
}

} // namespace

ConsoleLayout layoutConsole(const std::deque<ConsoleLine>& log,
                            const LineEditor& input,
                            Rect window,
                            const Theme& theme,
                            const CellMetrics& m) {
    ConsoleLayout l;
    const int cellH = std::max(1, m.cellH());
    const int adv = std::max(1, m.cellW());
    const int padX = m.px(theme.spacing.s5);
    const int padY = m.px(theme.spacing.s3);
    const int border = m.px(theme.lines.border);
    l.textH = cellH;

    const int wanted = static_cast<int>(static_cast<float>(window.h) * theme.console.heightRatio) / cellH;
    const int fit = (window.h - 2 * padY - border) / cellH;
    const int rows = std::max(1, std::min(std::max(theme.console.minRows, wanted), fit));

    l.area = {window.x, window.y, window.w, std::min(window.h, rows * cellH + 2 * padY + border)};
    l.border = {window.x, l.area.bottom() - border, window.w, border};

    const int x0 = window.x + padX;
    const int cols = std::max(1, (window.w - 2 * padX) / adv);
    const int top = window.y + padY;

    const int logRows = rows - 1;
    const int shown = std::min(logRows, static_cast<int>(log.size()));
    const int firstRow = logRows - shown;
    for (int i = 0; i < shown; ++i) {
        const auto& line = log[log.size() - static_cast<std::size_t>(shown - i)];
        l.rows.push_back({top + (firstRow + i) * cellH, lineRuns(line, x0, cols, adv)});
    }
    ConsoleRow prompt{top + (rows - 1) * cellH, {}};
    appendPrompt(prompt.runs, x0, cols, input.text(), input.cursor(), m);
    l.rows.push_back(std::move(prompt));
    return l;
}

void drawConsole(Canvas& c, const ConsoleLayout& l) {
    c.fill(l.area, Token::CodeBg);
    c.fill(l.border, Token::Line);
    for (const auto& row : l.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, l.textH, FontRole::Grid, r.color, r.text, r.bold);
        }
    }
}

} // namespace kr::ui
