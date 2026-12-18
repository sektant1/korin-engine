// Quake console (guide 8; design system CommandLine): an overlay over the top of the
// screen, opened and closed with `` ` `` or `~`, no animation. `code_bg`, padding
// s3 x s5, a 1 px `line` bottom border, whole grid rows:
//
//   λ map level_01                       <- input: `λ` accent, text code_text
//   loaded 31 entities, 9 materials      <- output: muted
//   ok player.lua reloaded in 3 ms       <- `ok` in code_str
//   warning: rock_n.png has no mipmaps   <- `warning:` / `error:` in accent
//   λ _                                  <- prompt, always the last row
//
// The newest log lines that fit are shown above the prompt.
#pragma once

#include "korin/ui/command_line.h"
#include "korin/ui/line_editor.h"
#include "korin/ui/modal_input.h"

#include <deque>
#include <vector>

namespace kr::ui {

struct ConsoleRow {
    int y = 0;
    std::vector<TextRun> runs;
};

struct ConsoleLayout {
    Rect area;   // the whole overlay, border included
    Rect border; // bottom 1 px
    int text_h = 0;
    std::vector<ConsoleRow> rows; // top to bottom; the prompt is last
};

ConsoleLayout layout_console(const std::deque<ConsoleLine>& log,
                             const LineEditor& input,
                             Rect window,
                             const Theme& theme,
                             const CellMetrics& m);
void draw_console(Canvas& canvas, const ConsoleLayout& layout);

} // namespace kr::ui
