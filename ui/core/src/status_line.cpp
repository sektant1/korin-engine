#include "korin/ui/status_line.h"

#include <algorithm>

namespace kr::ui {

std::string_view modeName(Mode m) {
    switch (m) {
    case Mode::Normal:
        return "NORMAL";
    case Mode::Insert:
        return "INSERT";
    case Mode::Visual:
        return "VISUAL";
    case Mode::VisualLine:
        return "V-LINE";
    case Mode::Command:
        return "COMMAND";
    }
    return "NORMAL";
}

Token modeColor(Mode m) {
    switch (m) {
    case Mode::Normal:
        return Token::Muted;
    case Mode::Insert:
        return Token::Accent;
    case Mode::Visual:
    case Mode::VisualLine:
        return Token::Link;
    case Mode::Command:
        return Token::Text;
    }
    return Token::Muted;
}

int statusLineHeight(const Theme& theme, const CellMetrics& m) {
    return m.px(theme.lines.border) + 2 * m.px(theme.spacing.s1) + m.small.lineH;
}

StatusLineLayout layoutStatusLine(const StatusLine& s, Rect area, const Theme& theme, const CellMetrics& m) {
    StatusLineLayout l;
    l.area = area;
    const int border = m.px(theme.lines.border);
    const int padX = m.px(theme.spacing.s5);
    const int adv = m.small.advance;
    l.topBorder = {area.x, area.y, area.w, border};
    l.textY = area.y + border + m.px(theme.spacing.s1);
    l.textH = m.small.lineH;
    const int innerY = area.y + border;
    const int innerH = std::max(0, area.h - border);

    auto cellW = [&](int chars, bool last) { return 2 * padX + chars * adv + (last ? 0 : border); };

    const std::string mode(modeName(s.mode));
    const int modeChars = std::max(kModeCellChars, codepointCount(mode));
    const std::string dirtyMark = "[+]";
    const int dirtyChars = s.dirty ? 1 + codepointCount(dirtyMark) : 0;

    // Drop right-hand fields until the name cell keeps at least one character.
    std::vector<std::string> fields = s.fields;
    auto fixedWidth = [&] {
        int w = cellW(modeChars, false);
        for (std::size_t i = 0; i < fields.size(); ++i) {
            w += cellW(codepointCount(fields[i]), i + 1 == fields.size());
        }
        return w;
    };
    const int minName = cellW(1 + dirtyChars, fields.empty());
    while (!fields.empty() && fixedWidth() + minName > area.w) {
        fields.pop_back();
    }

    int x = area.x;
    auto addCell = [&](int w, bool last) {
        StatusCell c;
        c.rect = {x, innerY, w, innerH};
        if (!last) {
            l.rules.push_back({x + w - border, innerY, border, innerH});
        }
        x += w;
        l.cells.push_back(c);
        return &l.cells.back();
    };

    // mode
    StatusCell* mc = addCell(cellW(modeChars, false), false);
    mc->texts.push_back({mc->rect.x + padX, mode, modeColor(s.mode), true});

    // name (stretches)
    const bool nameLast = fields.empty();
    const int fieldsW = fixedWidth() - cellW(modeChars, false);
    const int nameW = std::max(0, area.right() - x - fieldsW);
    StatusCell* nc = addCell(nameW, nameLast);
    const int nameRoom = (nameW - 2 * padX - (nameLast ? 0 : border)) / std::max(1, adv);
    const std::string name = ellipsize(s.name, nameRoom - dirtyChars);
    int tx = nc->rect.x + padX;
    if (!name.empty()) {
        nc->texts.push_back({tx, name, Token::Text, false});
        tx += (codepointCount(name) + 1) * adv;
    }
    if (s.dirty) {
        nc->texts.push_back({tx, dirtyMark, Token::Accent, false});
    }

    // fields
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const bool last = i + 1 == fields.size();
        StatusCell* fc = addCell(cellW(codepointCount(fields[i]), last), last);
        fc->texts.push_back({fc->rect.x + padX, fields[i], Token::Muted, false});
    }
    return l;
}

void drawStatusLine(Canvas& c, const StatusLineLayout& l) {
    c.fill(l.area, Token::Chrome);
    c.fill(l.topBorder, Token::Line);
    for (const Rect& r : l.rules) {
        c.fill(r, Token::Line);
    }
    for (const auto& cell : l.cells) {
        for (const auto& t : cell.texts) {
            c.text(t.x, l.textY, l.textH, FontRole::Small, t.color, t.text, t.bold);
        }
    }
}

} // namespace kr::ui
