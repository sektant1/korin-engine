// Moving focus between windows by screen geometry (Ctrl+h/j/k/l), as Neovim's
// <C-w>h/j/k/l does. Pure functions over a Layout, unit-tested without a window.
#pragma once

#include "korin/ui/input.h"
#include "korin/ui/layout_tree.h"

#include <optional>

namespace kr::ui {

enum class Direction : unsigned char { left, down, up, right };

// Ctrl+h / Ctrl+j / Ctrl+k / Ctrl+l -> a direction; anything else -> nullopt.
std::optional<Direction> focus_direction(const KeyEvent& ev);

// The window to focus when moving from `current` in `dir`.
//
// Candidates lie entirely beyond the matching edge of `current` and overlap it on the
// perpendicular axis. The nearest wins; ties go to the window that contains `anchor`
// (the cursor's row when moving left/right, its column when moving up/down; by
// default the top row / left column of `current`), then to the one closest to it.
// Returns `current` when there is nothing in that direction.
WindowId focus_neighbor(const Layout& layout,
                        WindowId current,
                        Direction dir,
                        std::optional<int> anchor = std::nullopt);

} // namespace kr::ui
