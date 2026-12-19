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

#include "korin/ui/canvas.h"
#include "korin/ui/geometry.h"
#include "korin/ui/input.h"

#include <string>
#include <vector>

namespace kr::ui {

enum class TreeIcon { None, World, Entity, Camera, Weapon, Light, Mesh, Ui };

struct TreeItem {
    std::string name; // shown as is: folders usually end in "/" in file trees
    int depth = 0;    // 0 for top-level items
    bool folder = false;
    bool open = false;  // folders only
    std::string meta;   // optional right-hand text: a count, a scene name
    bool dirty = false; // adds `[+]` to the meta
    TreeIcon icon = TreeIcon::None;
};

// The tree as the host gives it: every item in pre-order (a folder's children follow
// it with depth + 1), including the children of closed folders.
struct TreeView {
    std::vector<TreeItem> items;
    int active = -1;      // item index marked `>`, or -1
    int cursor = 0;       // item index under the keyboard cursor
    int scroll = 0;       // first visible row; store TreeLayout::scroll back here
    bool focused = false; // the cursor row shows only while focused
    bool pendingG = false;
    bool pendingZ = false;
    bool searching = false; // typing after `/`; the host shows "/" + search
    std::string search;     // the last pattern, kept for n/N
    int searchFrom = 0;     // cursor when `/` was pressed
};

// Item indices whose name holds `pattern`, ignoring ASCII case; all items, open or not.
std::vector<int> treeSearch(const TreeView& tree, const std::string& pattern);

// Indices of the items that are not inside a closed folder, top to bottom.
std::vector<int> treeVisibleItems(const TreeView& tree);

struct TreeRow {
    int item = 0;
    int y = 0;
    Rect background; // row fill, empty for a plain row
    Token backgroundColor = Token::Raised;
    std::vector<Rect> guides; // 1 px vertical lines, one per nesting level
    int markerX = 0;
    int iconX = 0;
    TreeIcon icon = TreeIcon::None;
    bool selected = false;
    std::string marker; // "▾", "▸", ">" or empty
    Token markerColor = Token::Muted;
    int nameX = 0;
    std::string name; // ellipsized to fit
    Token nameColor = Token::Text;
    bool bold = false;
    int metaX = 0; // small font
    std::string meta;
    Token metaColor = Token::Muted;
    int dirtyX = 0;
    bool dirty = false;
    Token dirtyColor = Token::Accent;
};

struct TreeLayout {
    Rect area;
    int rowH = 0;
    int scroll = 0; // keeps the cursor `scrolloff` rows from the edges; store it back
    int pageRows = 0;
    std::vector<TreeRow> rows;
};

TreeLayout layoutTreeView(const TreeView& tree, Rect area, const Theme& theme, const CellMetrics& m);
// Draws the rows; the host fills the area's background (`chrome` in side panels).
void drawTreeView(Canvas& canvas, const TreeLayout& layout);

struct TreeKeyResult {
    bool handled = false;
    int activated = -1;       // item index <CR> activated (not a folder), else -1
    bool expandedAll = false; // zR: hosts that read folders lazily load them now
    bool notFound = false;    // a search or n/N found nothing
};

// Moves the cursor and opens and closes folders. The next layout scrolls to the cursor.
TreeKeyResult treeViewKey(TreeView& tree, const KeyEvent& ev);

} // namespace kr::ui
