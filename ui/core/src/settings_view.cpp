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
    feedback_ = r.ok ? r.message : (r.message.starts_with("error:") ? r.message : "error: " + r.message);
}

void SettingsBuffer::move(int delta) {
    const auto n = settings_.entries().size();
    if (!n) {
        return;
    }
    cursor_ =
        static_cast<std::size_t>(std::clamp(static_cast<int>(cursor_) + delta, 0, static_cast<int>(n) - 1));
}

void SettingsBuffer::step(int delta) {
    const auto& entries = settings_.entries();
    if (cursor_ >= entries.size()) {
        return;
    }
    const auto& e = entries[cursor_];
    const auto v = settings_.value(e);
    const auto& s = e.setting;
    if (std::holds_alternative<bool>(v)) {
        report(settings_.set(s.path, !std::get<bool>(v)));
    } else if (const auto* n = std::get_if<int>(&v)) {
        int next = *n + delta;
        if (s.range) {
            next = std::clamp(next, s.range->first, s.range->second);
        }
        report(settings_.set(s.path, next));
    } else if (!s.choices.empty()) {
        const auto& c = s.choices;
        const auto at = std::find(c.begin(), c.end(), std::get<std::string>(v)) - c.begin();
        const auto n2 = static_cast<int>(c.size());
        report(settings_.set(s.path,
                             c[static_cast<std::size_t>(((static_cast<int>(at) + delta) % n2 + n2) % n2)]));
    }
}

void SettingsBuffer::activate() {
    const auto& entries = settings_.entries();
    if (cursor_ >= entries.size()) {
        return;
    }
    const auto& e = entries[cursor_];
    const auto v = settings_.value(e);
    if (std::holds_alternative<bool>(v) || !e.setting.choices.empty()) {
        step(1);
        return;
    }
    editor_.emplace();
    editor_->set(std::holds_alternative<int>(v) ? std::to_string(std::get<int>(v))
                                                : std::get<std::string>(v));
    feedback_.clear();
}

void SettingsBuffer::commit() {
    const auto& e = settings_.entries()[cursor_];
    const auto text = editor_->text();
    editor_.reset();
    if (std::holds_alternative<int>(e.fallback)) {
        int n = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec != std::errc{} || end != text.data() + text.size()) {
            report({false, e.setting.path + ": not a whole number"});
            return;
        }
        report(settings_.set(e.setting.path, n));
    } else {
        report(settings_.set(e.setting.path, text));
    }
}

bool SettingsBuffer::paste(std::string_view utf8) {
    if (!editor_) {
        return false;
    }
    editor_->insert(utf8);
    return true;
}

bool SettingsBuffer::key(const KeyEvent& ev) {
    if (editor_) {
        if (ev.key == key::escape) {
            editor_.reset();
        } else if (ev.key == key::enter) {
            commit();
        } else {
            editor_->handle(ev);
        }
        return true; // the field keeps every key while editing
    }
    const bool plain = ev.mods == mod_none;
    const char32_t k = ev.key;
    if ((plain && (k == U'j' || k == U'J' || k == key::down)) || (ev.mods == mod_shift && k == U'j')) {
        move(1);
    } else if ((plain && (k == U'k' || k == U'K' || k == key::up)) || (ev.mods == mod_shift && k == U'k')) {
        move(-1);
    } else if (plain && (k == U'h' || k == key::left)) {
        step(-1);
    } else if (plain && (k == U'l' || k == key::right)) {
        step(1);
    } else if (plain && (k == key::enter || k == U' ')) {
        activate();
    } else if (plain && k == U'r' && cursor_ < settings_.entries().size()) {
        report(settings_.reset(settings_.entries()[cursor_].setting.path));
    } else if (plain && k == U'g') {
        cursor_ = 0;
    } else if (plain && k == U'G') {
        move(static_cast<int>(settings_.entries().size()));
    } else {
        return false;
    }
    return true;
}

void SettingsBuffer::mouse(const MouseEvent& ev) {
    if (ev.kind == MouseEvent::Kind::wheel) {
        move(-ev.wheel);
        return;
    }
    if (ev.kind != MouseEvent::Kind::down || ev.button != MouseButton::left || editor_) {
        return;
    }
    for (const auto& [r, index] : rows_) {
        if (ev.x >= r.x && ev.x < r.right() && ev.y >= r.y && ev.y < r.bottom()) {
            if (index == cursor_) {
                activate();
            }
            cursor_ = index;
            return;
        }
    }
}

StatusLine SettingsBuffer::status() const {
    StatusLine s;
    s.name = "[settings]";
    s.dirty = settings_.dirty();
    if (!feedback_.empty()) {
        s.fields.push_back(feedback_);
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
    const int w = c.metrics().cell_w(), h = c.metrics().cell_h();
    const int cols = px.w / w, rows = px.h / h;
    rows_.clear();
    c.fill(px, Token::chrome);
    if (cols < 8 || rows < 3) {
        return;
    }
    const auto& entries = settings_.entries();
    if (entries.empty()) {
        c.text(px.x + w, px.y, h, FontRole::grid, Token::muted, "No settings");
        return;
    }
    cursor_ = std::min(cursor_, entries.size() - 1);

    // Lines: a section title before each new section, then its settings.
    struct Line {
        std::size_t entry;
        bool title;
    };

    std::vector<Line> lines;
    int cursor_line = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!i || section(entries[i].setting) != section(entries[i - 1].setting)) {
            lines.push_back({i, true});
        }
        if (i == cursor_) {
            cursor_line = static_cast<int>(lines.size());
        }
        lines.push_back({i, false});
    }
    const int body = rows - 1; // the last row: help for the selected setting
    if (cursor_line < first_) {
        first_ = std::max(0, cursor_line - 1);
    }
    if (cursor_line >= first_ + body) {
        first_ = cursor_line - body + 1;
    }
    first_ = std::clamp(first_, 0, std::max(0, static_cast<int>(lines.size()) - body));

    auto at = [&](int col, int row) { return std::pair{px.x + col * w, px.y + row * h}; };
    auto text = [&](int col, int row, int n, Token token, const std::string& s, bool bold = false) {
        if (n <= 0) {
            return;
        }
        const auto [x, y] = at(col, row);
        c.text(x, y, h, FontRole::grid, token, ellipsize(s, n), bold);
    };
    for (int row = 0; row < body && first_ + row < static_cast<int>(lines.size()); ++row) {
        const auto line = lines[static_cast<std::size_t>(first_ + row)];
        const auto& e = entries[line.entry];
        if (line.title) {
            text(1, row, cols - 2, Token::text, section(e.setting), true);
            continue;
        }
        const auto [x, y] = at(0, row);
        const Rect r{x, y, cols * w, h};
        rows_.emplace_back(r, line.entry);
        const bool current = line.entry == cursor_;
        if (current) {
            c.fill(r, Token::line);
        }
        if (current) {
            text(1, row, 1, focused ? Token::accent : Token::muted, ">", true);
        }
        const auto v = settings_.value(e);
        if (settings_.changed(e)) {
            text(3, row, 1, Token::link, "*");
        }
        // value at the right: [x], ◂ 42 ▸ for steppers and choices, the text otherwise
        std::string shown = setting_text(v);
        if (current && editor_) {
            shown = editor_->text() + "_";
        } else if (std::holds_alternative<int>(v) || !e.setting.choices.empty()) {
            shown = "◂ " + shown + " ▸";
        }
        const int value_cols = std::min(cols / 2, codepoint_count(shown));
        text(cols - value_cols - 1, row, value_cols, Token::text, shown);
        std::string label = name(e.setting);
        const int room = cols - value_cols - 7;
        text(5, row, room, Token::text, label);
        if (e.setting.restart && codepoint_count(label) + 11 <= room) {
            text(5 + codepoint_count(label) + 1, row, 9, Token::muted, "(restart)");
        }
    }
    // The selected setting's path and help (or the last result) on the bottom row.
    const auto& sel = entries[cursor_].setting;
    std::string help = sel.help.empty() ? sel.path : sel.path + "  " + sel.help;
    if (!feedback_.empty()) {
        help = feedback_;
    }
    c.fill({px.x, px.y + (rows - 1) * h, px.w, h}, Token::bar);
    text(1, rows - 1, cols - 2, feedback_.starts_with("error:") ? Token::accent : Token::muted, help);
}

} // namespace kr::ui
