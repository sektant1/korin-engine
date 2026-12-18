// Key help: a popup listing every key mapping, opened from a key (the sandbox uses
// <leader>?) or :Keymaps. A centered box like the design system's PopupMenu (`chrome`,
// 1 px `line` border, no shadow) with a Panel-style title bar:
//
//   ┌ keymaps ─────────────────────────── 23 mappings · q close ┐   <- `bar`, 14 px
//   │ n  :              command line                            │
//   │ n  <C-h>          focus window                            │   <- mode muted,
//   │ n  <leader>b      build the game                          │      keys text,
//   │ i  jk             <Esc>                                   │      desc muted
//   └───────────────────────────────────────────────────────────┘
//
// Whole grid rows; it scrolls with j/k, <C-d>/<C-u>, gg/G and closes with q or <Esc>.
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/input.hpp"
#include "vimkorin/modal_input.hpp"

#include <string>
#include <vector>

namespace vimkorin {

struct KeyHelpEntry {
    std::string mode;  // "n", "i", "c"
    std::string keys;  // vim notation
    std::string desc;  // the mapping's description, else its right-hand side
};

// The mappings of `input` (Normal, Insert, Command), then `extra` (keys a host handles
// outside the keymaps, like `:` and `~`), sorted by mode then keys.
std::vector<KeyHelpEntry> key_help_entries(ModalInput& input,
                                           std::vector<KeyHelpEntry> extra = {});

// ModalInput's own keys that no keymap holds.
std::vector<KeyHelpEntry> modal_input_builtin_keys();

struct KeyHelp {
    bool open = false;
    std::vector<KeyHelpEntry> entries;
    int scroll = 0;  // store KeyHelpLayout::scroll back here
    bool pending_g = false;
};

struct KeyHelpLayout {
    Rect box;        // border included
    Rect title_bar;
    int text_h = 0;
    int scroll = 0;
    int page_rows = 0;
    std::vector<TextRun> title;  // small font, on the title bar
    struct Row {
        int y = 0;
        std::vector<TextRun> runs;
    };
    std::vector<Row> rows;
};

inline constexpr int kKeyHelpMaxKeyCols = 18;

KeyHelpLayout layout_key_help(const KeyHelp& help, Rect screen, const Theme& theme,
                              const CellMetrics& m);
void draw_key_help(Canvas& canvas, const KeyHelpLayout& layout);

// While open the popup is modal: it takes every key (scrolling, or q/<Esc> to close)
// and returns true. Returns false, taking nothing, when it is closed.
bool key_help_key(KeyHelp& help, const KeyEvent& ev, const KeyHelpLayout& layout);

}  // namespace vimkorin
