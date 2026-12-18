// Workspace: the system clipboard in vim-korin's own text lines.
#include "korin/ui/workspace.h"

namespace kr::ui {

namespace {

// The clipboard as one line: line breaks and tabs become spaces, other control
// characters go, trailing spaces (a copied line's newline) are dropped.
std::string one_line(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        const char32_t c = next_codepoint(text, i);
        if (c == U'\n' || c == U'\r' || c == U'\t') {
            out += ' ';
        } else if (c >= 0x20 && c != 0x7F) {
            append_utf8(out, c);
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

} // namespace

bool Workspace::text_input_open() {
    if (finder_open() || input_.console_open()) {
        return true;
    }
    if (input_.mode() == Mode::command && input_.host_command_active()) {
        return true;
    }
    Buffer* b = buffer(focused_);
    return b && input_.mode() == Mode::normal && b->paste("");
}

bool Workspace::paste(std::string_view utf8) {
    if (finder_open()) {
        const std::string text(utf8);
        for (std::size_t i = 0; i < text.size();) {
            finder_.type(next_codepoint(text, i));
        }
        return true;
    }
    if (input_.paste(utf8)) {
        return true;
    }
    Buffer* b = buffer(focused_);
    return b && input_.mode() == Mode::normal && !input_.console_open() && b->paste(utf8);
}

bool Workspace::clipboard_key(const KeyEvent& k) {
    if (register_pending_) {
        register_pending_ = false;
        // Only the clipboard registers exist here; any other register inserts nothing.
        if (k.mods == mod_none && (k.key == U'+' || k.key == U'*') && clipboard_.get) {
            paste(one_line(clipboard_.get()));
        }
        return true;
    }
    const bool ctrl_r = k == KeyEvent{U'r', mod_ctrl};
    const bool ctrl_shift_v = k == KeyEvent{U'v', mod_ctrl | mod_shift};
    const bool ctrl_y = k == KeyEvent{U'y', mod_ctrl};
    if (!ctrl_r && !ctrl_shift_v && !ctrl_y) {
        return false;
    }
    if (ctrl_y) {
        const FinderItem* item = finder_open() ? finder_.selected() : nullptr;
        if (!item || !clipboard_.set) {
            return false;
        }
        clipboard_.set(item->label);
        input_.echo("copied: " + item->label);
        return true;
    }
    if (!text_input_open()) {
        return false;
    }
    if (ctrl_r) {
        register_pending_ = true;
    } else if (clipboard_.get) {
        paste(one_line(clipboard_.get()));
    }
    return true;
}

} // namespace kr::ui
