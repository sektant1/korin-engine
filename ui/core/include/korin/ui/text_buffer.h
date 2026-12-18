#pragma once

#include "korin/ui/command_registry.h"
#include "korin/ui/input.h"
#include "korin/ui/mode.h"
#include "korin/ui/theme.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kr::ui {

struct TextCell {
    std::string text = " ";
    Token foreground = Token::code_text;
    Token background = Token::code_bg;
    bool bold = false;
    int width = 1;
};

struct TextGrid {
    int cols = 0, rows = 0;
    std::vector<TextCell> cells;
};

struct TextCursor {
    int row = 0, col = 0, width = 1;
    friend bool operator==(const TextCursor&, const TextCursor&) = default;
};

struct TextState {
    TextGrid grid;
    TextCursor cursor;
    Mode mode = Mode::normal;
    std::int64_t document = 0;
    std::string path;
    bool modified = false;
    int line = 1, column = 1;
    std::uint64_t revision = 0;
    bool pending = false;
};

struct TextPrompt {
    bool visible = false;
    std::string prefix, text;
    int cursor = 0;
};

struct TextPopup {
    bool visible = false;
    std::vector<std::string> entries;
    int selected = -1, row = 0, col = 0;
};

class TextBuffer {
  public:
    virtual ~TextBuffer() = default;
    virtual const TextState& state() const = 0;
    virtual CommandResult key(const KeyEvent&) = 0;
    virtual CommandResult resize(int cols, int rows) = 0;
    virtual CommandResult edit(std::string_view path, bool force = false) = 0;
    virtual CommandResult write(std::string_view path = {}, bool force = false) = 0;
    virtual CommandResult command(std::string_view line) = 0;
};

// Where text views come from: the embedded Neovim (kr::ui::neovim::Session) in the
// app, an in-memory fake in tests. A Workspace drives every text window through it.
// One backend owns many views (windows on its documents); one prompt, popup and
// message line are shared by all of them.
class TextBackend {
  public:
    virtual ~TextBackend() = default;
    virtual std::shared_ptr<TextBuffer> create_view() = 0;
    // A new view on the same document as `source` (:split).
    virtual std::shared_ptr<TextBuffer> split_view(const TextBuffer& source) = 0;
    virtual CommandResult focus(TextBuffer&) = 0;
    // Fails on unsaved changes the view alone shows, unless `force`.
    virtual CommandResult close(TextBuffer&, bool force = false) = 0;
    // Takes pending redraws; true when something on screen changed.
    virtual bool poll() = 0;
    virtual const TextPrompt& prompt() const = 0;
    virtual const TextPopup& popup() const = 0;
    virtual const CommandResult& message() const = 0;
    virtual bool alive() const = 0;
};

} // namespace kr::ui
