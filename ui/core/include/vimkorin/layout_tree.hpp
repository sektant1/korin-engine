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

    // Splits `target` in two. The new window goes left (vertical) or above
    // (horizontal), like Neovim's defaults (nosplitright, nosplitbelow). Each half gets
    // an equal share. Returns the new window's id, or kNoWindow if `target` is unknown.
    // With `new_cells` > 0 the new window keeps that many columns (vertical) or rows
    // (horizontal), like `:30vsplit`, as far as the area allows.
    WindowId split(WindowId target, SplitAxis axis, int new_cells = 0);
    // Splits the whole layout: the new window spans its full height (vertical) or
    // width (horizontal), at the left or top, like `:topleft vsplit`.
    WindowId split_root(SplitAxis axis, int new_cells = 0);
    WindowId vsplit(WindowId target) { return split(target, SplitAxis::vertical); }   // :vsp
    WindowId hsplit(WindowId target) { return split(target, SplitAxis::horizontal); } // :sp

    // Closes a window; its sibling takes the space. The last window can't be closed.
    bool close(WindowId id);

    bool contains(WindowId id) const;
    std::size_t window_count() const;
    std::vector<WindowId> windows() const;  // tree order

    // Places every window and separator inside `area` (in cells). Windows that would get
    // less than one cell are still listed, with a zero-sized rect.
    Layout layout(CellRect area) const;

    struct Node;  // implementation detail

private:
    std::unique_ptr<Node> root_;
    WindowId next_id_ = 1;
};

}  // namespace vimkorin
