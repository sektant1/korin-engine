// Command line (guide 6.5, 6.10; design system CommandLine), one grid row under the
// status line on `code_bg`, padding 0 x s5:
//
//   λ vsplit_                                                         3<C-w>
//   λ error: E492: Not an editor command: foo
//   -- INSERT --
//
// `λ` prompt (kPromptGlyph) and the static `_` cursor in `accent`; typed text and messages in
// `code_text`; failed results get an `error:` prefix in `accent`; INSERT shows
// `-- INSERT --` in bold `text` with no prompt; pending keys sit at the right in `muted`.
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/command_registry.hpp"
#include "vimkorin/geometry.hpp"
#include "vimkorin/mode.hpp"

#include <string>
#include <vector>

namespace vimkorin {

class ModalInput;

// The prompt before command and console input, and before echoed console input
// (design system CommandLine). One grid cell, in `accent`.
inline constexpr const char* kPromptGlyph = "λ";

// One run of text on a grid row.
struct TextRun {
    int x = 0;
    std::string text;
    Token color = Token::code_text;
    bool bold = false;
};

struct CommandLineView {
    Mode mode = Mode::normal;
    std::string text;       // Command mode: the line being typed
    int cursor = 0;         // in code points
    CommandResult message;  // shown outside Command / Insert mode
    std::string pending;    // keys typed so far, vim notation
};

CommandLineView command_line_view(const ModalInput& input);

int command_line_height(const CellMetrics& m);  // one grid cell

struct CommandLineLayout {
    Rect area;
    int text_y = 0;
    int text_h = 0;
    std::vector<TextRun> runs;
};

CommandLineLayout layout_command_line(const CommandLineView& v, Rect area, const Theme& theme,
                                      const CellMetrics& m);
void draw_command_line(Canvas& canvas, const CommandLineLayout& layout);

// Shared by the console: the prompt + a line being typed with its `_` cursor, scrolled so the
// cursor stays inside `cols` cells. Runs start at `x`.
void append_prompt(std::vector<TextRun>& runs, int x, int cols, const std::string& text,
                   int cursor, const CellMetrics& m);

}  // namespace vimkorin
