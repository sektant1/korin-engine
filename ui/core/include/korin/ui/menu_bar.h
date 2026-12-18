// Menu bar with dropdown menus (design guide 5, 6.4; design system MenuBar and
// PopupMenu). The bar is drawn like a PopupMenu laid on its side:
//
//   engine_  Scene Assets Build Run Help                 [sandbox · vulkan · debug]
//            ‾‾‾‾‾ <- current / open: `line` bg, key letter `text` and underlined
//            ^ key letters in `accent` (Alt + letter opens the menu)
//                          ┌────────────────────────────────────┐
//                          │> Build game              <leader>b │  <- selected: `line` bg
//                          │  Clean build             <leader>B │
//                          │- - - - - - - - - - - - - - - - - - │  <- separator, dashed
//                          │  [x] Show grid                     │  <- toggle
//                          │  Start debugger               <F5> │  <- disabled: `muted`
//                          └────────────────────────────────────┘
//
// The bar: one grid cell tall plus 1 px above and below each row, on `chrome` with a
// 1 px `line` bottom border and s2 side padding. The app name is bold `text` then `_`
// in `accent`, padded s3 with s4 after it. Titles sit side by side with s3 padding and
// no gaps, in `text` with their key letter in `accent`. The current (or open) title is
// `text` on `line` with its key letter in `text` and underlined; while a menu is open
// only the open one is. Hover gives `raised`. The context label sits at the right in
// brackets, `muted`, grid size. Titles that don't fit are dropped from the right; the
// label goes first. No accent underlines, icons or dropdown arrows.
//
// The dropdown is a PopupMenu: `chrome`, 1 px `line` border, no shadow, 24-60 cells
// wide, whole grid rows with s3 padding. The selected row has a `line` background and
// a `>` marker. Shortcuts sit at the right in `muted`. Disabled entries are `muted`.
//
// Behaviour is data in, commands out, like the rest of the core: menu_bar_key and
// menu_bar_mouse update a MenuBarState and return the command line of the chosen
// entry. The host runs it through its CommandRegistry, so a menu entry, a `:` command,
// a key mapping and the console all do the same thing.
//
// Keys (menu_bar_key):
//   closed   <F10> opens the first menu, <M-letter> the menu with that key letter
//   open     h l / Left Right / <M-letter>  switch menus
//            j k / Down Up / Tab <S-Tab>    move the selection (skips separators and
//                                           disabled entries)
//            Enter / Space                  run the selected entry
//            a letter                       select the next entry starting with it; run
//                                           it when it is the only one
//            Esc / q / <F10>                close
//   While a menu is open every key is the menu's.
//
// Mouse (menu_bar_mouse): press a title to open or close it; while open, moving over
// another title switches to it. Release over an entry runs it (so press-drag-release
// works). A press outside closes the menu and is swallowed.
#pragma once

#include "korin/ui/canvas.h"
#include "korin/ui/command_registry.h"
#include "korin/ui/geometry.h"
#include "korin/ui/input.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace kr::ui {

struct MenuEntry {
    std::string label;
    std::string command;           // command line for the registry: "BuildGame!", "w"
    std::string keys;              // shortcut shown at the right: "<leader>b", "<F5>"
    bool separator = false;        // a dashed rule; the other fields are ignored
    bool enabled = true;           // see sync_menu_bar
    std::function<bool()> checked; // set: a toggle, drawn [x] / [ ]
    const void* owner = nullptr;   // who added it (e.g. a script runtime), for cleanup

    static MenuEntry rule() {
        MenuEntry e;
        e.separator = true;
        return e;
    }

    bool selectable() const { return !separator && enabled; }
};

struct Menu {
    std::string label;
    std::vector<MenuEntry> entries;
    char32_t key = 0; // key letter (Alt + it opens the menu); 0: the label's first letter
};

// Index (in code points) of the menu's key letter in its label: the first letter that
// matches `key` regardless of case, else 0.
int menu_key_index(const Menu& menu);

struct MenuBar {
    std::string name;        // app name, drawn bold and followed by `_`
    std::vector<Menu> menus; // left to right
    int current = -1;        // a menu shown as current (e.g. the active workspace), or -1
    std::string tagline;     // short, muted, right-aligned

    // The menu titled `label` (exact), appended if there is none.
    Menu& menu(std::string_view label);
    // Appends `entry` to the menu titled `menu` (made if needed).
    MenuEntry& add(std::string_view menu, MenuEntry entry);
    MenuEntry& add_separator(std::string_view menu, const void* owner = nullptr);
    // Removes the entry `label` from `menu`; false if there is none.
    bool remove(std::string_view menu, std::string_view label);
    // Removes every entry `owner` added, then menus left empty. Returns entries removed.
    int remove_owned_by(const void* owner);
};

// Enables each entry whose command the registry knows and disables the rest, so a menu
// never offers a command that would fail with "not an editor command".
void sync_menu_bar(MenuBar& bar, const CommandRegistry& registry);

struct MenuBarState {
    int open = -1;     // index of the open menu, or -1
    int selected = -1; // entry in the open menu, or -1
    int hover = -1;    // title under the pointer, or -1

    bool is_open() const { return open >= 0; }
};

struct MenuAction {
    bool consumed = false; // the event belonged to the menu bar; don't pass it on
    std::string command;   // non-empty: the host should run this command line
};

// --- Layout and drawing ------------------------------------------------------------------

struct MenuBarItem {
    Rect rect; // background box: the cell row plus 1 px above and below
    int text_x = 0;
    std::string before, key, after; // the label split around its key letter
    int key_x = 0;
    bool current = false; // the open menu, else MenuBar::current: `line`, key underlined
    bool hover = false;
    Rect underline; // under the key letter of the current item, else empty
};

struct MenuPopupRow {
    Rect rect; // inside the border
    int entry = -1;
    bool separator = false;
    bool selected = false;
    bool enabled = true;
    int text_x = 0;
    std::string text; // marker, check box and label
    int keys_x = 0;
    std::string keys;
};

struct MenuBarLayout {
    Rect area;
    Rect bottom_border;
    int text_y = 0; // top of the title line box
    int text_h = 0;
    int name_x = 0;
    std::string name;
    int mark_x = 0; // the accent `_` after the name
    std::vector<MenuBarItem> items;
    int tagline_x = 0;
    std::string tagline; // "[label]", empty when it doesn't fit

    // The dropdown of the open menu; empty box when closed.
    int popup_menu = -1;
    Rect popup; // border included
    std::vector<MenuPopupRow> rows;
};

inline constexpr int kMenuPopupMinCols = 24;
inline constexpr int kMenuPopupMaxCols = 60;

// Height of the bar in physical px: one grid cell, 1 px of row padding and 1 px of bar
// padding above and below, and the 1 px bottom border.
int menu_bar_height(const Theme& theme, const CellMetrics& m);

// Lays out the bar across `area` and, when a menu is open, its dropdown under the title,
// kept inside `screen`.
MenuBarLayout layout_menu_bar(const MenuBar& bar,
                              const MenuBarState& state,
                              Rect area,
                              Rect screen,
                              const Theme& theme,
                              const CellMetrics& m);

// The bar only. Draw it with the rest of the frame.
void draw_menu_bar(Canvas& canvas, const MenuBarLayout& layout);
// The open dropdown, if any. Draw it last so it covers the panes.
void draw_menu_popup(Canvas& canvas, const MenuBarLayout& layout);

// Title under (x, y) in physical px, or -1.
int menu_bar_hit(const MenuBarLayout& layout, int x, int y);
// Entry of the open dropdown under (x, y), separators included, or -1.
int menu_popup_hit(const MenuBarLayout& layout, int x, int y);

// --- Behaviour ---------------------------------------------------------------------------

// Opens `menu` and selects its first selectable entry (or none with select_first false).
void menu_bar_open(const MenuBar& bar, MenuBarState& state, int menu, bool select_first = true);
void menu_bar_close(MenuBarState& state);
// Index of the menu whose title starts with `prefix` (case-insensitive), or -1.
int menu_bar_find(const MenuBar& bar, std::string_view prefix);
// Index of the menu whose key letter is `key` (case-insensitive), or -1.
int menu_bar_find_key(const MenuBar& bar, char32_t key);

MenuAction menu_bar_key(const MenuBar& bar, MenuBarState& state, const KeyEvent& ev);
// `layout` is the last one drawn: hit testing uses what the user sees.
MenuAction
menu_bar_mouse(const MenuBar& bar, MenuBarState& state, const MenuBarLayout& layout, const MouseEvent& ev);

} // namespace kr::ui
