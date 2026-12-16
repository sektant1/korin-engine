#include "vimkorin/status_line.hpp"

#include <algorithm>

namespace vimkorin {

std::string_view mode_name(Mode m) {
    switch (m) {
        case Mode::normal:      return "NORMAL";
        case Mode::insert:      return "INSERT";
        case Mode::visual:      return "VISUAL";
        case Mode::visual_line: return "V-LINE";
        case Mode::command:     return "COMMAND";
    }
    return "NORMAL";
}

Token mode_color(Mode m) {
    switch (m) {
        case Mode::normal:      return Token::muted;
        case Mode::insert:      return Token::accent;
        case Mode::visual:
        case Mode::visual_line: return Token::link;
        case Mode::command:     return Token::text;
    }
    return Token::muted;
}

int status_line_height(const Theme& theme, const CellMetrics& m) {
    return m.px(theme.lines.border) + 2 * m.px(theme.spacing.s1) + m.small.line_h;
}

namespace {

// Keeps the first `n` code points of `s`; if it had to cut, the last one becomes "…".
std::string fit(const std::string& s, int n) {
    if (n <= 0) return {};
    if (codepoint_count(s) <= n) return s;
    std::string out;
    std::size_t i = 0;
    for (int k = 0; k < n - 1; ++k) {
        const std::size_t start = i;
        next_codepoint(s, i);
        out.append(s, start, i - start);
    }
    return out + "…";
}

}  // namespace

StatusLineLayout layout_status_line(const StatusLine& s, Rect area, const Theme& theme,
                                    const CellMetrics& m) {
    StatusLineLayout L;
    L.area = area;
    const int border = m.px(theme.lines.border);
    const int pad_x = m.px(theme.spacing.s5);
    const int adv = m.small.advance;
    L.top_border = {area.x, area.y, area.w, border};
    L.text_y = area.y + border + m.px(theme.spacing.s1);
    L.text_h = m.small.line_h;
    const int inner_y = area.y + border;
    const int inner_h = std::max(0, area.h - border);

    auto cell_w = [&](int chars, bool last) { return 2 * pad_x + chars * adv + (last ? 0 : border); };

    const std::string mode(mode_name(s.mode));
    const int mode_chars = std::max(kModeCellChars, codepoint_count(mode));
    const std::string dirty_mark = "[+]";
    const int dirty_chars = s.dirty ? 1 + codepoint_count(dirty_mark) : 0;

    // Drop right-hand fields until the name cell keeps at least one character.
    std::vector<std::string> fields = s.fields;
    auto fixed_width = [&] {
        int w = cell_w(mode_chars, false);
        for (std::size_t i = 0; i < fields.size(); ++i)
            w += cell_w(codepoint_count(fields[i]), i + 1 == fields.size());
        return w;
    };
    const int min_name = cell_w(1 + dirty_chars, fields.empty());
    while (!fields.empty() && fixed_width() + min_name > area.w) fields.pop_back();

    int x = area.x;
    auto add_cell = [&](int w, bool last) {
        StatusCell c;
        c.rect = {x, inner_y, w, inner_h};
        if (!last) L.rules.push_back({x + w - border, inner_y, border, inner_h});
        x += w;
        L.cells.push_back(c);
        return &L.cells.back();
    };

    // mode
    StatusCell* mc = add_cell(cell_w(mode_chars, false), false);
    mc->texts.push_back({mc->rect.x + pad_x, mode, mode_color(s.mode), true});

    // name (stretches)
    const bool name_last = fields.empty();
    const int fields_w = fixed_width() - cell_w(mode_chars, false);
    const int name_w = std::max(0, area.right() - x - fields_w);
    StatusCell* nc = add_cell(name_w, name_last);
    const int name_room = (name_w - 2 * pad_x - (name_last ? 0 : border)) / std::max(1, adv);
    const std::string name = fit(s.name, name_room - dirty_chars);
    int tx = nc->rect.x + pad_x;
    if (!name.empty()) {
        nc->texts.push_back({tx, name, Token::text, false});
        tx += (codepoint_count(name) + 1) * adv;
    }
    if (s.dirty) nc->texts.push_back({tx, dirty_mark, Token::accent, false});

    // fields
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const bool last = i + 1 == fields.size();
        StatusCell* fc = add_cell(cell_w(codepoint_count(fields[i]), last), last);
        fc->texts.push_back({fc->rect.x + pad_x, fields[i], Token::muted, false});
    }
    return L;
}

void draw_status_line(Canvas& c, const StatusLineLayout& L) {
    c.fill(L.area, Token::chrome);
    c.fill(L.top_border, Token::line);
    for (const Rect& r : L.rules) c.fill(r, Token::line);
    for (const auto& cell : L.cells)
        for (const auto& t : cell.texts)
            c.text(t.x, L.text_y, L.text_h, FontRole::small, t.color, t.text, t.bold);
}

}  // namespace vimkorin
