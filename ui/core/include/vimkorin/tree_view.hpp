// Tree view (guide 6.3; design system TreeView): a file or scene tree in three columns,
// one grid row per item:
//
//   ▾ scenes/                  <- folder: marker muted, name `link`
//   │ > level_01.scene         <- active: `raised` row, marker + name `accent`, bold
//   │   menu.scene             <- file: name `text`
//   ▾ scripts/
//   │   player.lua        [+]  <- meta: 14 px `muted`, right-aligned; `[+]` in `accent`
//   │   camera.lua             <- cursor (focused only): `line` row, everything `text`
//   ▸ shaders/              6
//
// The marker column is 2 cells (`▾` open, `▸` closed, `>` active file, blank). Each
// level indents 2 cells with a 1 px `line` guide down its first cell. Long names end
// in "…"; meta never wraps. The view scrolls to keep the cursor `scrolloff` rows from
// either edge.
//
// Keys (TreeKeys): j/k and the arrows move, gg/G jump, l/<Right> opens a folder (or
// steps into it), h/<Left> closes one (or steps to the parent), - goes to the parent
// folder, za toggles a folder (on a file: its folder), zM/zR collapse/expand every
// folder, <CR> toggles a folder or activates an item. / searches names (ignoring
// case) as you type, <CR> keeps the match, <Esc> goes back; n/N jump to the next and
// previous match, opening the folders around it.
#pragma once

#include "vimkorin/canvas.hpp"
#include "vimkorin/geometry.hpp"
#include "vimkorin/input.hpp"

#include <string>
#include <vector>

namespace vimkorin {

enum class TreeIcon { none, world, entity, camera, weapon, light, mesh, ui };

struct TreeItem {
    std::string name;   // shown as is: folders usually end in "/" in file trees
    int depth = 0;      // 0 for top-level items
    bool folder = false;
    bool open = false;  // folders only
    std::string meta;   // optional right-hand text: a count, a scene name
    bool dirty = false; // adds `[+]` to the meta
    TreeIcon icon = TreeIcon::none;
};

// The tree as the host gives it: every item in pre-order (a folder's children follow
// it with depth + 1), including the children of closed folders.
struct TreeView {
    std::vector<TreeItem> items;
    int active = -1;      // item index marked `>`, or -1
    int cursor = 0;       // item index under the keyboard cursor
    int scroll = 0;       // first visible row; store TreeLayout::scroll back here
    bool focused = false; // the cursor row shows only while focused
    bool pending_g = false;
    bool pending_z = false;
    bool searching = false;  // typing after `/`; the host shows "/" + search
    std::string search;      // the last pattern, kept for n/N
    int search_from = 0;     // cursor when `/` was pressed
};

// Item indices whose name holds `pattern`, ignoring ASCII case; all items, open or not.
std::vector<int> tree_search(const TreeView& tree, const std::string& pattern);

// Indices of the items that are not inside a closed folder, top to bottom.
std::vector<int> tree_visible_items(const TreeView& tree);

struct TreeRow {
    int item = 0;
    int y = 0;
    Rect background;          // row fill, empty for a plain row
    Token background_color = Token::raised;
    std::vector<Rect> guides; // 1 px vertical lines, one per nesting level
    int marker_x = 0;
    int icon_x = 0;
    TreeIcon icon = TreeIcon::none;
    bool selected = false;
    std::string marker;       // "▾", "▸", ">" or empty
    Token marker_color = Token::muted;
    int name_x = 0;
    std::string name;         // ellipsized to fit
    Token name_color = Token::text;
    bool bold = false;
    int meta_x = 0;           // small font
    std::string meta;
    Token meta_color = Token::muted;
    int dirty_x = 0;
    bool dirty = false;
    Token dirty_color = Token::accent;
};

struct TreeLayout {
    Rect area;
    int row_h = 0;
    int scroll = 0;     // keeps the cursor `scrolloff` rows from the edges; store it back
    int page_rows = 0;
    std::vector<TreeRow> rows;
};

TreeLayout layout_tree_view(const TreeView& tree, Rect area, const Theme& theme,
                            const CellMetrics& m);
// Draws the rows; the host fills the area's background (`chrome` in side panels).
void draw_tree_view(Canvas& canvas, const TreeLayout& layout);

struct TreeKeyResult {
    bool handled = false;
    int activated = -1;          // item index <CR> activated (not a folder), else -1
    bool expanded_all = false;   // zR: hosts that read folders lazily load them now
    bool not_found = false;      // a search or n/N found nothing
};

// Moves the cursor and opens and closes folders. The next layout scrolls to the cursor.
TreeKeyResult tree_view_key(TreeView& tree, const KeyEvent& ev);

}  // namespace vimkorin
