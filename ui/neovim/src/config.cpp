#include "config.h"

#include <cstdio>

namespace kr::ui::neovim {

std::string bundled_config(const Palette& palette) {
    std::string code = R"lua(
local channel = ...
vim.o.termguicolors = true
vim.o.hidden = true
vim.o.swapfile = false
vim.o.undofile = false
vim.o.backup = false
vim.o.writebackup = false
vim.o.modeline = false
vim.o.exrc = false
vim.o.mouse = ''
vim.o.laststatus = 0
vim.o.showtabline = 0
vim.o.showmode = false
vim.o.showcmd = true
vim.o.ruler = false
-- Guide 6.11: absolute number on the current line, distances elsewhere,
-- a gutter of max(3, digits) + 1 cells.
vim.o.number = true
vim.o.relativenumber = false
vim.o.numberwidth = 4
vim.o.signcolumn = 'number'
vim.o.foldcolumn = '0'
vim.o.scrolloff = 4
vim.o.shortmess = 'atIF'
vim.o.guicursor = 'n-v-c:block-blinkon0,i:block-blinkwait500-blinkon530-blinkoff530'
vim.cmd('filetype on')
vim.cmd('syntax enable')
vim.cmd('highlight clear')
_G.korin_ui = { views = {} }
function korin_ui.snapshot()
  for win, _ in pairs(korin_ui.views) do
    if vim.api.nvim_win_is_valid(win) then
      local buf = vim.api.nvim_win_get_buf(win)
      local pos = vim.api.nvim_win_get_cursor(win)
      vim.rpcnotify(channel, 'korin_ui_state', win, buf, vim.api.nvim_buf_get_name(buf),
        vim.bo[buf].modified, pos[1], pos[2] + 1)
    end
  end
end
vim.api.nvim_create_autocmd(
  {'TextChanged', 'TextChangedI', 'TextChangedP', 'BufEnter',
   'BufFilePost', 'BufWritePost', 'CursorMoved', 'CursorMovedI', 'ModeChanged'},
  {callback = function() korin_ui.snapshot() end})
)lua";
    auto hex = [&](Token token) {
        const auto c = color(palette, token);
        char buf[8];
        std::snprintf(buf, sizeof buf, "#%02X%02X%02X", c.r, c.g, c.b);
        return std::string(buf);
    };
    auto highlight = [&](const char* name, Token fg, Token bg, bool bold = false) {
        code += "vim.api.nvim_set_hl(0, '" + std::string(name) + "', {fg='" + hex(fg) + "', bg='" + hex(bg) +
                "', bold=" + (bold ? "true" : "false") + "})\n";
    };
    highlight("Normal", Token::code_text, Token::code_bg);
    highlight("NormalFloat", Token::code_text, Token::code_bg);
    highlight("NonText", Token::muted, Token::code_bg);
    highlight("EndOfBuffer", Token::muted, Token::code_bg);
    highlight("LineNr", Token::muted, Token::code_bg);
    highlight("CursorLineNr", Token::text, Token::code_bg);
    highlight("Visual", Token::text, Token::line);
    highlight("Search", Token::desk, Token::link);
    highlight("IncSearch", Token::desk, Token::accent);
    highlight("Pmenu", Token::text, Token::chrome);
    highlight("PmenuSel", Token::text, Token::line);
    for (const char* name : {"Statement", "Conditional", "Repeat", "Keyword", "Operator", "Exception"}) {
        highlight(name, Token::code_kw, Token::code_bg);
    }
    for (const char* name : {"Type", "Structure", "StorageClass", "Typedef"}) {
        highlight(name, Token::code_ty, Token::code_bg);
    }
    for (const char* name : {"Function", "Identifier"}) {
        highlight(name, Token::code_fn, Token::code_bg);
    }
    for (const char* name : {"String", "Character"}) {
        highlight(name, Token::code_str, Token::code_bg);
    }
    for (const char* name : {"Number", "Boolean", "Float", "Constant"}) {
        highlight(name, Token::code_num, Token::code_bg);
    }
    highlight("Comment", Token::code_cm, Token::code_bg);
    return code;
}

} // namespace kr::ui::neovim
