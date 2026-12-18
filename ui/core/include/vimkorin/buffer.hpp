// Buffer: a window's content that is not text (Workspace, CLAUDE.md architecture 1).
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/command_registry.hpp"
#include "vimkorin/input.hpp"
#include "vimkorin/status_line.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vimkorin {

struct HelpKey {
    std::string keys;  // vim notation, "j k"
    std::string desc;  // "down / up"
};

// A window's content that is not a text view. The host subclasses it for its own
// panels and opens them with Workspace::open(); any Buffer can show in any window.
// Buffers with a type() are saved with the layout and made again on load by the
// factory registered under that type (Workspace::register_buffer).
class Buffer {
public:
    virtual ~Buffer() = default;
    // Short lowercase name: the which-key title, the status line's "[title]", the
    // prefix of its keys in the keymap popup ("game", "inspector").
    virtual std::string title() const = 0;
    // Draws into the window's pixel rect (cell-aligned). Draw only inside `px`.
    virtual void draw(Canvas&, Rect px, bool focused) = 0;
    // A Normal-mode key while the window has focus and no key sequence is pending.
    // false: the key goes on to the mappings and `:`, `~`.
    virtual bool key(const KeyEvent&) { return false; }
    virtual void mouse(const MouseEvent&) {}
    // Pasted text (one line, UTF-8) while focused; true if a text field took it.
    // Called with "" to ask whether a field is open (then <C-r> waits for a register).
    virtual bool paste(std::string_view) { return false; }
    virtual CommandResult write() { return {false, "Buffer does not support writing"}; }
    // The status line while focused; the Workspace fills in the mode.
    virtual StatusLine status() const;
    // The menu bar title marked current while focused (empty: "Edit").
    virtual std::string menu() const { return {}; }
    // Keys listed in the keymap popup, without the "title: " prefix.
    virtual std::vector<HelpKey> help() const { return {}; }
    // true: keys this buffer, the mappings and the built-in keys leave alone go back
    // to the host (Workspace::key returns false), and so does the mouse inside it.
    // For a game view in play mode.
    virtual bool passthrough() const { return false; }
    virtual InputTarget input_target() const { return InputTarget::host; }
    // Saved layouts: the factory name (empty: not restored; the window comes back
    // as an empty text window) and a one-line state the factory gets back.
    virtual std::string type() const { return {}; }
    virtual std::string save() const { return {}; }
};

inline StatusLine Buffer::status() const {
    StatusLine s;
    s.name = "[" + title() + "]";
    return s;
}

}  // namespace vimkorin
