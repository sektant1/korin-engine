// Status line (design guide 5, 6.10; values from the visual reference in docs/design-guide/):
//
//   NORMAL    │ scripts/player.lua [+]               │ lua │ 6:5 │ 54% │ 16.6 ms
//
// `chrome` background, 1 px `line` top border, 14 px `muted` text. Cells have 2 px x
// 14 px padding (s1 x s5) and a 1 px `line` rule on their right, except the last.
// The mode cell is bold and at least 9 characters wide so the layout never shifts.
// The name cell stretches, in `text`, with `[+]` in `accent` when dirty.
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/geometry.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vimkorin {

enum class Mode : unsigned char { normal, insert, visual, visual_line, command };

std::string_view mode_name(Mode m);  // NORMAL, INSERT, VISUAL, V-LINE, COMMAND
Token mode_color(Mode m);            // guide 6.10

struct StatusLine {
    Mode mode = Mode::normal;
    std::string name;                 // stretching cell
    bool dirty = false;               // shows " [+]"
    std::vector<std::string> fields;  // right-hand cells, left to right
};

struct StatusText {
    int x = 0;
    std::string text;
    Token color = Token::muted;
    bool bold = false;
};

struct StatusCell {
    Rect rect;                       // outer box, includes the right rule
    std::vector<StatusText> texts;   // one run, or name + "[+]"
};

struct StatusLineLayout {
    Rect area;
    Rect top_border;
    int text_y = 0;                  // top of the text line box
    int text_h = 0;
    std::vector<StatusCell> cells;
    std::vector<Rect> rules;         // vertical 1 px separators
};

inline constexpr int kModeCellChars = 9;

// Height in physical px: top border + vertical padding + one 14 px line box.
int status_line_height(const Theme& theme, const CellMetrics& m);

// Lays the status line out across `area` (its height should be status_line_height).
// Fields that don't fit are dropped from the right; a long name ends in "…".
StatusLineLayout layout_status_line(const StatusLine& s, Rect area, const Theme& theme,
                                    const CellMetrics& m);

void draw_status_line(Canvas& canvas, const StatusLineLayout& layout);

}  // namespace vimkorin
