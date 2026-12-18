#include "korin/ui/line_editor.h"

#include "korin/ui/draw_list.h"

namespace kr::ui {

namespace {
bool printable(const KeyEvent& ev) {
    return ev.key >= 0x20 && ev.key != 0x7F && ev.key < key::named &&
           (ev.mods & (mod_ctrl | mod_alt | mod_super)) == 0;
}
} // namespace

bool LineEditor::handle(const KeyEvent& ev) {
    if (printable(ev)) {
        text_.insert(text_.begin() + cursor_, ev.key);
        ++cursor_;
        return true;
    }
    if (ev.mods != mod_none) {
        return false;
    }
    switch (ev.key) {
    case key::backspace:
        if (cursor_ > 0) {
            text_.erase(static_cast<std::size_t>(--cursor_), 1);
        }
        return true;
    case key::left:
        if (cursor_ > 0) {
            --cursor_;
        }
        return true;
    case key::right:
        if (cursor_ < static_cast<int>(text_.size())) {
            ++cursor_;
        }
        return true;
    case key::up:
        if (walk_ > 0) {
            if (walk_ == history_.size()) {
                draft_ = text_;
            }
            load(history_[--walk_]);
        }
        return true;
    case key::down:
        if (walk_ < history_.size()) {
            ++walk_;
            load(walk_ == history_.size() ? draft_ : history_[walk_]);
        }
        return true;
    default:
        return false;
    }
}

std::string LineEditor::text() const {
    std::string out;
    for (char32_t c : text_) {
        append_utf8(out, c);
    }
    return out;
}

void LineEditor::load(const std::u32string& s) {
    text_ = s;
    cursor_ = static_cast<int>(text_.size());
}

void LineEditor::set(std::string_view utf8) {
    std::u32string s;
    const std::string str(utf8);
    for (std::size_t i = 0; i < str.size();) {
        s.push_back(next_codepoint(str, i));
    }
    load(s);
}

void LineEditor::insert(std::string_view utf8) {
    const std::string str(utf8);
    for (std::size_t i = 0; i < str.size();) {
        text_.insert(text_.begin() + cursor_, next_codepoint(str, i));
        ++cursor_;
    }
}

void LineEditor::clear() {
    text_.clear();
    cursor_ = 0;
    walk_ = history_.size();
}

void LineEditor::commit() {
    if (!text_.empty() && (history_.empty() || history_.back() != text_)) {
        history_.push_back(text_);
    }
    draft_.clear();
    clear();
}

} // namespace kr::ui
