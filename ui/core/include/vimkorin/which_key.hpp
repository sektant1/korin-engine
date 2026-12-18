// WhichKey (design system WhichKey): a popup that lists the keys you can press right
// now, after a prefix such as the leader. Drawn like the PopupMenu:
//
//   ┌ explorer                                   Space ┐   <- title: panel name bold
//   │      b  build the game      ?  which key         │      `text`, prefix `muted`
//   │      B  clean build         e  toggle explorer   │   <- keys `accent`, right-aligned
//   │      d  start the debugger  w  +3 keys           │      in 6 cells; groups `link`
//   │- - - - - - - - - - - - - - - - - - - - - - - - - │
//   │ Esc close · BS up                                │   <- foot, 14 px `muted`
//   └──────────────────────────────────────────────────┘
//
// `chrome` with a 1 px `line` border, 24 to 72 cells wide, at the bottom right of the
// focused panel. Columns fill left to right, as many as fit, each at least 22 cells.
// Hosts open it when a prefix has been pending for `kWhichKeyDelayMs` (or at once on
// `<leader>?`), and stop the key timeout while it is open: quick typists never see it.
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/keymap.hpp"

#include <map>
#include <string>
#include <vector>

namespace vimkorin {

inline constexpr int kWhichKeyDelayMs = 300;
inline constexpr int kWhichKeyKeyCols = 6;
inline constexpr int kWhichKeyMinColumnCols = 22;
inline constexpr int kWhichKeyMinCols = 24;
inline constexpr int kWhichKeyMaxCols = 72;

struct WhichKeyItem {
    std::string key;    // the next key, in vim notation
    std::string label;  // the mapping's description, or "+name" for a group
    bool group = false; // more keys follow
};

// Names for groups, by their full key sequence (e.g. <leader>w -> "windows").
using WhichKeyGroups = std::map<std::vector<KeyEvent>, std::string, KeyOrder>;

// The keys that can follow `prefix` in `map`: one item per next key, sorted. A key that
// both runs a mapping and starts longer ones shows the mapping. Mappings without a
// description show their right-hand side; callbacks without one are left out.
std::vector<WhichKeyItem> which_key_items(const Keymap& map, const std::vector<KeyEvent>& prefix,
                                          const WhichKeyGroups& groups = {});

struct WhichKey {
    bool open = false;
    std::vector<KeyEvent> prefix;
    std::string title;   // the focused panel
    std::string prefix_text;  // shown at the right of the title, e.g. "Space"
    std::vector<WhichKeyItem> items;
    std::string foot_extra;  // the host's own popup keys, after "Esc close · BS up"
};

struct WhichKeyLayout {
    Rect box;  // border included; empty when closed
    Rect title_bar;
    Rect foot;  // includes the dashed rule at its top
    int text_h = 0;
    std::vector<TextRun> title;  // small font
    std::vector<TextRun> foot_runs;
    struct Cell {
        int y = 0;
        TextRun key, label;
    };
    std::vector<Cell> cells;  // grid font
};

// `anchor` is the focused panel: the popup sits at its bottom right, inside `screen`.
WhichKeyLayout layout_which_key(const WhichKey& wk, Rect anchor, Rect screen, const Theme& theme,
                                const CellMetrics& m);
void draw_which_key(Canvas& canvas, const WhichKeyLayout& layout);

}  // namespace vimkorin
