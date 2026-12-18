// Layout tree: binary splits, like Neovim windows (CLAUDE.md, layer 2).
//
// Leaves are windows; inner nodes split their area in two along one axis. Sizes are
// whole grid cells. As in Neovim (laststatus=3), a vertical split reserves one
// separator column and a horizontal split one separator row between its children.
// Pure data: no window, GPU or theme needed, so it is unit-tested directly.
#pragma once

#include "vimkorin/geometry.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vimkorin {

using WindowId = std::uint32_t;
inline constexpr WindowId kNoWindow = 0;

enum class SplitAxis : unsigned char {
    vertical,    // side by side (:vsplit)
    horizontal,  // stacked (:split)
};

struct WindowRect {
    WindowId id = kNoWindow;
    CellRect rect;
};

struct SeparatorRect {
    SplitAxis axis = SplitAxis::vertical;  // vertical: a 1-column strip
    CellRect rect;
    CellRect split;  // the area of the split this separator divides
};

struct Layout {
    std::vector<WindowRect> windows;        // in tree order: left/top before right/bottom
    std::vector<SeparatorRect> separators;
    const WindowRect* find(WindowId id) const;
};

class LayoutTree {
public:
    LayoutTree();  // one window, id 1
    ~LayoutTree();
    LayoutTree(LayoutTree&&) noexcept;
    LayoutTree& operator=(LayoutTree&&) noexcept;

    // Splits `target` in two (never the pinned window: kNoWindow). The new window goes left (vertical) or above
    // (horizontal), like Neovim's defaults (nosplitright, nosplitbelow). Each half gets
    // an equal share. Returns the new window's id, or kNoWindow if `target` is unknown.
    // With `new_cells` > 0 the new window keeps that many columns (vertical) or rows
    // (horizontal), like `:30vsplit`, as far as the area allows.
    WindowId split(WindowId target, SplitAxis axis, int new_cells = 0);
    // Splits the whole layout: the new window spans its full height (vertical) or
    // width (horizontal), at the left or top, like `:topleft vsplit`. With a pinned
    // window, "the whole layout" is everything right of it.
    WindowId split_root(SplitAxis axis, int new_cells = 0);
    WindowId vsplit(WindowId target) { return split(target, SplitAxis::vertical); }   // :vsp
    WindowId hsplit(WindowId target) { return split(target, SplitAxis::horizontal); } // :sp

    // Closes a window; its sibling takes the space. The last window can't be closed.
    bool close(WindowId id);

    // --- A pinned side window (the file explorer) -------------------------------------
    // A new window at the far left, full height, `cols` wide. Until it is closed, nothing
    // moves it: split_root and move_to_edge work on the rest of the layout, the window
    // can't be split, exchanged or moved, and equalize and resizing other windows keep
    // its width (resize it, or drag its separator, to change it). Only one window
    // is pinned; pinning again returns the one already there.
    WindowId pin_left(int cols);
    WindowId pinned() const { return pinned_; }

    // --- Sizes (Neovim <C-w>< > + - _ | =) -------------------------------------------
    // Sizes are kept as shares of their split, so they follow window resizes. `area` is
    // the area the layout is placed in, needed to turn cells into shares.

    // Grows `id` by `delta` cells (negative shrinks) along `axis` (vertical: width), by
    // moving the nearest enclosing separator that can move. False when nothing changed.
    bool resize(WindowId id, SplitAxis axis, int delta, CellRect area);
    // Sets the width (vertical) or height (horizontal) of `id`, as far as the area
    // allows; a huge value maximizes it (<C-w>_ and <C-w>|).
    bool set_size(WindowId id, SplitAxis axis, int cells, CellRect area);
    // Gives every window the same share, counting windows along each axis (<C-w>=).
    void equalize();
    // Moves separator `index` (Layout::separators order) by `delta` cells: a border
    // drag. False when it did not move.
    bool drag_separator(std::size_t index, int delta, CellRect area);

    // --- Moving windows -------------------------------------------------------------------

    // Exchanges `id` with the next window under the same split, or the previous one when
    // it is the last (<C-w>x). Returns the window it traded places with, or kNoWindow.
    WindowId exchange(WindowId id);
    // Moves `id` to an edge of the whole layout, full height or width (<C-w>H J K L).
    // `axis` vertical with `first` true is the far left; horizontal + first, the top.
    bool move_to_edge(WindowId id, SplitAxis axis, bool first);

    bool contains(WindowId id) const;
    std::size_t window_count() const;
    std::vector<WindowId> windows() const;  // tree order

    // --- Layout files -----------------------------------------------------------------
    // Text form, one node per line in pre-order, ids and sizes as they are:
    //   pinned <id> <cols>              (first, when a window is pinned)
    //   split <v|h> <ratio> <cells>     (then its two children)
    //   window <id>
    std::string serialize() const;
    // The tree serialize() wrote; nullopt for anything malformed (unknown words,
    // duplicate or zero ids, a missing child, a pinned window that isn't the far left).
    static std::optional<LayoutTree> parse(std::string_view text);

    // Places every window and separator inside `area` (in cells). Windows that would get
    // less than one cell are still listed, with a zero-sized rect.
    Layout layout(CellRect area) const;

    struct Node;  // implementation detail

private:
    std::unique_ptr<Node> root_;
    WindowId next_id_ = 1;
    WindowId pinned_ = kNoWindow;
    int pinned_cols_ = 0;

    bool pinned_root() const;
    std::unique_ptr<Node>& content_slot();
};

}  // namespace vimkorin
