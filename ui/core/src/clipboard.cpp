// Workspace: the system clipboard in Korin UI's own text lines.
#include "korin/ui/workspace.h"

namespace kr::ui {

namespace {

// The clipboard as one line: line breaks and tabs become spaces, other control
// characters go, trailing spaces (a copied line's newline) are dropped.
std::string oneLine(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        const char32_t c = nextCodepoint(text, i);
        if (c == U'\n' || c == U'\r' || c == U'\t') {
            out += ' ';
        } else if (c >= 0x20 && c != 0x7F) {
            appendUtf8(out, c);
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

} // namespace

bool Workspace::textInputOpen() {
    if (finderOpen() || m_input.consoleOpen()) {
        return true;
    }
    if (m_input.mode() == Mode::Command && m_input.hostCommandActive()) {
        return true;
    }
    Buffer* b = buffer(m_focused);
    return b && m_input.mode() == Mode::Normal && b->paste("");
}

bool Workspace::paste(std::string_view utf8) {
    if (finderOpen()) {
        const std::string text(utf8);
        for (std::size_t i = 0; i < text.size();) {
            m_finder.type(nextCodepoint(text, i));
        }
        return true;
    }
    if (m_input.paste(utf8)) {
        return true;
    }
    Buffer* b = buffer(m_focused);
    return b && m_input.mode() == Mode::Normal && !m_input.consoleOpen() && b->paste(utf8);
}

bool Workspace::clipboardKey(const KeyEvent& k) {
    if (m_registerPending) {
        m_registerPending = false;
        // Only the clipboard registers exist here; any other register inserts nothing.
        if (k.mods == ModNone && (k.key == U'+' || k.key == U'*') && m_clipboard.get) {
            paste(oneLine(m_clipboard.get()));
        }
        return true;
    }
    const bool ctrlR = k == KeyEvent{U'r', ModCtrl};
    const bool ctrlShiftV = k == KeyEvent{U'v', ModCtrl | ModShift};
    const bool ctrlY = k == KeyEvent{U'y', ModCtrl};
    if (!ctrlR && !ctrlShiftV && !ctrlY) {
        return false;
    }
    if (ctrlY) {
        const FinderItem* item = finderOpen() ? m_finder.selected() : nullptr;
        if (!item || !m_clipboard.set) {
            return false;
        }
        m_clipboard.set(item->label);
        m_input.echo("copied: " + item->label);
        return true;
    }
    if (!textInputOpen()) {
        return false;
    }
    if (ctrlR) {
        m_registerPending = true;
    } else if (m_clipboard.get) {
        paste(oneLine(m_clipboard.get()));
    }
    return true;
}

} // namespace kr::ui
