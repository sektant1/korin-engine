// Vim key notation: KeyEvent <-> "<C-w>", "<CR>", ":", "<lt>", "<Space>".
// Used by keymaps, tests, the sandbox --keys flag and the pending-keys display.
#pragma once

#include "vimkorin/input.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vimkorin {

// One key in vim notation: "a", ":", "<C-w>", "<M-x>", "<CR>", "<Esc>", "<Space>",
// "<lt>" (for '<'), "<Up>". Printable keys carry no shift (see input.hpp).
std::string key_notation(const KeyEvent& ev);

// A whole sequence, concatenated: {':', 'w', <CR>} -> ":w<CR>".
std::string keys_notation(const std::vector<KeyEvent>& keys);

// Parses a key string. Names in <> are case-insensitive ("<cr>", "<C-W>"). "<leader>"
// becomes `leader`. A '<' that does not start a known name is a literal '<'.
std::vector<KeyEvent> parse_keys(std::string_view s, char32_t leader = U'\\');

}  // namespace vimkorin
