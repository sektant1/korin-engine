#include "korin/ui/line_editor.h"

#include "korin/ui/draw_list.h"

namespace kr::ui {

namespace {
bool printable(const KeyEvent& ev) {
    return ev.key >= 0x20 && ev.key != 0x7F && ev.key < key::kNamed &&
           (ev.mods & (ModCtrl | ModAlt | ModSuper)) == 0;
}
} // namespace

bool LineEditor::handle(const KeyEvent& ev) {
    if (printable(ev)) {
        m_text.insert(m_text.begin() + m_cursor, ev.key);
        ++m_cursor;
        return true;
    }
    if (ev.mods != ModNone) {
        return false;
    }
    switch (ev.key) {
    case key::kBackspace:
        if (m_cursor > 0) {
            m_text.erase(static_cast<std::size_t>(--m_cursor), 1);
        }
        return true;
    case key::kLeft:
        if (m_cursor > 0) {
            --m_cursor;
        }
        return true;
    case key::kRight:
        if (m_cursor < static_cast<int>(m_text.size())) {
            ++m_cursor;
        }
        return true;
    case key::kUp:
        if (m_walk > 0) {
            if (m_walk == m_history.size()) {
                m_draft = m_text;
            }
            load(m_history[--m_walk]);
        }
        return true;
    case key::kDown:
        if (m_walk < m_history.size()) {
            ++m_walk;
            load(m_walk == m_history.size() ? m_draft : m_history[m_walk]);
        }
        return true;
    default:
        return false;
    }
}

std::string LineEditor::text() const {
    std::string out;
    for (char32_t c : m_text) {
        appendUtf8(out, c);
    }
    return out;
}

void LineEditor::load(const std::u32string& s) {
    m_text = s;
    m_cursor = static_cast<int>(m_text.size());
}

void LineEditor::set(std::string_view utf8) {
    std::u32string s;
    const std::string str(utf8);
    for (std::size_t i = 0; i < str.size();) {
        s.push_back(nextCodepoint(str, i));
    }
    load(s);
}

void LineEditor::insert(std::string_view utf8) {
    const std::string str(utf8);
    for (std::size_t i = 0; i < str.size();) {
        m_text.insert(m_text.begin() + m_cursor, nextCodepoint(str, i));
        ++m_cursor;
    }
}

void LineEditor::clear() {
    m_text.clear();
    m_cursor = 0;
    m_walk = m_history.size();
}

void LineEditor::commit() {
    if (!m_text.empty() && (m_history.empty() || m_history.back() != m_text)) {
        m_history.push_back(m_text);
    }
    m_draft.clear();
    clear();
}

} // namespace kr::ui
