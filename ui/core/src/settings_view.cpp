#include "korin/ui/settings_view.h"

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <charconv>

namespace kr::ui {

namespace {

std::string section(const Setting& s) {
    return s.path.substr(0, s.path.find('.'));
}

std::string name(const Setting& s) {
    return s.label.empty() ? s.path.substr(s.path.find('.') + 1) : s.label;
}

} // namespace

void SettingsBuffer::report(const CommandResult& r) {
    m_feedback = r.ok ? r.message : (r.message.starts_with("error:") ? r.message : "error: " + r.message);
}

void SettingsBuffer::move(int delta) {
    const auto n = m_settings.entries().size();
    if (!n) {
        return;
    }
    m_cursor =
        static_cast<std::size_t>(std::clamp(static_cast<int>(m_cursor) + delta, 0, static_cast<int>(n) - 1));
}

void SettingsBuffer::step(int delta) {
    const auto& entries = m_settings.entries();
    if (m_cursor >= entries.size()) {
        return;
    }
    const auto& e = entries[m_cursor];
    const auto v = m_settings.value(e);
    const auto& s = e.setting;
    if (std::holds_alternative<bool>(v)) {
        report(m_settings.set(s.path, !std::get<bool>(v)));
    } else if (const auto* n = std::get_if<int>(&v)) {
        int next = *n + delta;
        if (s.range) {
            next = std::clamp(next, s.range->first, s.range->second);
        }
        report(m_settings.set(s.path, next));
    } else if (!s.choices.empty()) {
        const auto& c = s.choices;
        const auto at = std::find(c.begin(), c.end(), std::get<std::string>(v)) - c.begin();
        const auto n2 = static_cast<int>(c.size());
        report(m_settings.set(s.path,
                              c[static_cast<std::size_t>(((static_cast<int>(at) + delta) % n2 + n2) % n2)]));
    }
}

void SettingsBuffer::activate() {
    const auto& entries = m_settings.entries();
    if (m_cursor >= entries.size()) {
        return;
    }
    const auto& e = entries[m_cursor];
    const auto v = m_settings.value(e);
    if (std::holds_alternative<bool>(v) || !e.setting.choices.empty()) {
        step(1);
        return;
    }
    m_editor.emplace();
    m_editor->set(std::holds_alternative<int>(v) ? std::to_string(std::get<int>(v))
                                                 : std::get<std::string>(v));
    m_feedback.clear();
}

void SettingsBuffer::commit() {
    const auto& e = m_settings.entries()[m_cursor];
    const auto text = m_editor->text();
    m_editor.reset();
    if (std::holds_alternative<int>(e.fallback)) {
        int n = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec != std::errc{} || end != text.data() + text.size()) {
            report({false, e.setting.path + ": not a whole number"});
            return;
        }
        report(m_settings.set(e.setting.path, n));
    } else {
        report(m_settings.set(e.setting.path, text));
    }
}

bool SettingsBuffer::paste(std::string_view utf8) {
    if (!m_editor) {
        return false;
    }
    m_editor->insert(utf8);
    return true;
}

bool SettingsBuffer::key(const KeyEvent& ev) {
    if (m_editor) {
        if (ev.key == key::kEscape) {
            m_editor.reset();
        } else if (ev.key == key::kEnter) {
            commit();
        } else {
            m_editor->handle(ev);
        }
        return true; // the field keeps every key while editing
    }
    const bool plain = ev.mods == ModNone;
    const char32_t k = ev.key;
    if ((plain && (k == U'j' || k == U'J' || k == key::kDown)) || (ev.mods == ModShift && k == U'j')) {
        move(1);
    } else if ((plain && (k == U'k' || k == U'K' || k == key::kUp)) || (ev.mods == ModShift && k == U'k')) {
        move(-1);
    } else if (plain && (k == U'h' || k == key::kLeft)) {
        step(-1);
    } else if (plain && (k == U'l' || k == key::kRight)) {
        step(1);
    } else if (plain && (k == key::kEnter || k == U' ')) {
        activate();
    } else if (plain && k == U'r' && m_cursor < m_settings.entries().size()) {
        report(m_settings.reset(m_settings.entries()[m_cursor].setting.path));
    } else if (plain && k == U'g') {
        m_cursor = 0;
    } else if (plain && k == U'G') {
        move(static_cast<int>(m_settings.entries().size()));
    } else {
        return false;
    }
    return true;
}

void SettingsBuffer::mouse(const MouseEvent& ev) {
    if (ev.kind == MouseEvent::Kind::Wheel) {
        move(-ev.wheel);
        return;
    }
    if (ev.kind != MouseEvent::Kind::Down || ev.button != MouseButton::Left || m_editor) {
        return;
    }
    for (const auto& [r, index] : m_rows) {
        if (ev.x >= r.x && ev.x < r.right() && ev.y >= r.y && ev.y < r.bottom()) {
            if (index == m_cursor) {
                activate();
            }
            m_cursor = index;
            return;
        }
    }
}

StatusLine SettingsBuffer::status() const {
    StatusLine s;
    s.name = "[settings]";
    s.dirty = m_settings.dirty();
    if (!m_feedback.empty()) {
        s.fields.push_back(m_feedback);
    }
    return s;
}

std::vector<HelpKey> SettingsBuffer::help() const {
    return {{"j k", "next / previous setting"},
            {"h l", "step a number or choice, toggle a check box"},
            {"<CR>", "toggle, or edit the value (<CR> keeps, <Esc> drops)"},
            {"r", "back to the default"},
            {":w", "save the settings file"}};
}

void SettingsBuffer::draw(Canvas& c, Rect px, bool focused) {
    const int w = c.metrics().cellW(), h = c.metrics().cellH();
    const int cols = px.w / w, rows = px.h / h;
    m_rows.clear();
    c.fill(px, Token::Chrome);
    if (cols < 8 || rows < 3) {
        return;
    }
    const auto& entries = m_settings.entries();
    if (entries.empty()) {
        c.text(px.x + w, px.y, h, FontRole::Grid, Token::Muted, "No settings");
        return;
    }
    m_cursor = std::min(m_cursor, entries.size() - 1);

    // Lines: a section title before each new section, then its settings.
    struct Line {
        std::size_t entry;
        bool title;
    };

    std::vector<Line> lines;
    int cursorLine = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!i || section(entries[i].setting) != section(entries[i - 1].setting)) {
            lines.push_back({i, true});
        }
        if (i == m_cursor) {
            cursorLine = static_cast<int>(lines.size());
        }
        lines.push_back({i, false});
    }
    const int body = rows - 1; // the last row: help for the selected setting
    if (cursorLine < m_first) {
        m_first = std::max(0, cursorLine - 1);
    }
    if (cursorLine >= m_first + body) {
        m_first = cursorLine - body + 1;
    }
    m_first = std::clamp(m_first, 0, std::max(0, static_cast<int>(lines.size()) - body));

    auto at = [&](int col, int row) { return std::pair{px.x + col * w, px.y + row * h}; };
    auto text = [&](int col, int row, int n, Token token, const std::string& s, bool bold = false) {
        if (n <= 0) {
            return;
        }
        const auto [x, y] = at(col, row);
        c.text(x, y, h, FontRole::Grid, token, ellipsize(s, n), bold);
    };
    for (int row = 0; row < body && m_first + row < static_cast<int>(lines.size()); ++row) {
        const auto line = lines[static_cast<std::size_t>(m_first + row)];
        const auto& e = entries[line.entry];
        if (line.title) {
            text(1, row, cols - 2, Token::Text, section(e.setting), true);
            continue;
        }
        const auto [x, y] = at(0, row);
        const Rect r{x, y, cols * w, h};
        m_rows.emplace_back(r, line.entry);
        const bool current = line.entry == m_cursor;
        if (current) {
            c.fill(r, Token::Line);
        }
        if (current) {
            text(1, row, 1, focused ? Token::Accent : Token::Muted, ">", true);
        }
        const auto v = m_settings.value(e);
        if (m_settings.changed(e)) {
            text(3, row, 1, Token::Link, "*");
        }
        // value at the right: [x], ◂ 42 ▸ for steppers and choices, the text otherwise
        std::string shown = settingText(v);
        if (current && m_editor) {
            shown = m_editor->text() + "_";
        } else if (std::holds_alternative<int>(v) || !e.setting.choices.empty()) {
            shown = "◂ " + shown + " ▸";
        }
        const int valueCols = std::min(cols / 2, codepointCount(shown));
        text(cols - valueCols - 1, row, valueCols, Token::Text, shown);
        std::string label = name(e.setting);
        const int room = cols - valueCols - 7;
        text(5, row, room, Token::Text, label);
        if (e.setting.restart && codepointCount(label) + 11 <= room) {
            text(5 + codepointCount(label) + 1, row, 9, Token::Muted, "(restart)");
        }
    }
    // The selected setting's path and help (or the last result) on the bottom row.
    const auto& sel = entries[m_cursor].setting;
    std::string help = sel.help.empty() ? sel.path : sel.path + "  " + sel.help;
    if (!m_feedback.empty()) {
        help = m_feedback;
    }
    c.fill({px.x, px.y + (rows - 1) * h, px.w, h}, Token::Bar);
    text(1, rows - 1, cols - 2, m_feedback.starts_with("error:") ? Token::Accent : Token::Muted, help);
}

} // namespace kr::ui
