#pragma once

#include "vimkorin/command_registry.hpp"
#include "vimkorin/input.hpp"
#include "vimkorin/mode.hpp"
#include "vimkorin/theme.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace vimkorin {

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

}
