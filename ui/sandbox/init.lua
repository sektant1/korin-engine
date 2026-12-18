-- Example vim-korin config, loaded by the sandbox when you have no
-- ~/.config/vim-korin/init.lua (or pass --config FILE).
-- Edit it and run :ReloadConfig to load it again.

vk.g.mapleader = " "    -- <leader> is Space (the default; set it to change it)
vk.o.timeoutlen = 800   -- ms to wait for the rest of a key sequence

if vk.workspace and vk.g.inspector then
    vk.workspace.configure {
        tabs = { "explorer", "hierarchy" }, width = 30, open_sidebar = false,
        pages = { { name = "GameView", center = "game", right = "inspector", right_width = 38 } },
    }
end

-- Host actions (registered by the engine in C++ with a command, menu item and
-- shortcut) are moved here, not remapped: keys, menu and label; false hides or clears.
-- Leaving one out restores its default on :ReloadConfig.
if vk.action then
    vk.action.configure("DebugStart", { keys = "<leader>d", label = "Start debugger" })
end
-- Palette tokens as "#RRGGBB" (sRGB); they apply at the next start.
-- vk.theme.configure { accent = "#FF8877" }

-- Plain host commands bound to keys.
vk.keymap.set("n", "<leader>B", ":BuildGame!<CR>", { desc = "clean build" })

-- Menus are data too: F10 / Alt+letter, the mouse, and :Menu Build>Build game.
-- The host made the Build menu; the config extends it. A `checked` function makes
-- a toggle, drawn [x] / [ ].
local grid = true
vk.api.create_user_command("ToggleGrid", function()
  grid = not grid
  vk.notify("grid " .. (grid and "on" or "off"))
end, { nargs = 0, desc = "show or hide the scene grid" })
vk.menu.rule("Build")
vk.menu.add("Build", { label = "Show grid", cmd = "ToggleGrid", checked = function() return grid end })

-- A user command made in Lua that chains two host commands.
vk.api.create_user_command("Rebuild", function(opts)
  vk.cmd("BuildGame! " .. opts.args)
  vk.cmd("DebugStart")
end, { nargs = "*", desc = "clean build, then debug" })
vk.keymap.set("n", "<leader>r", ":Rebuild<CR>", { desc = "rebuild and debug" })

-- A Lua function mapping that uses the count: try 3<leader>c.
local clicks = 0
vk.keymap.set("n", "<leader>c", function(count)
  clicks = clicks + math.max(count, 1)
  vk.notify("clicked " .. clicks .. " times")
end, { desc = "count clicks" })

-- Insert mode: jk leaves INSERT, as in many vim configs.
vk.keymap.set("i", "jk", "<Esc>", { desc = "leave insert" })
vk.keymap.set("n", "<leader>w", ":w<CR>", { desc = "save file" })
vk.keymap.set("n", "<leader>q", ":q<CR>", { desc = "close buffer" })

-- Command mode: <C-b> types a command for you.
vk.keymap.set("c", "<C-b>", "BuildGame", { desc = "type BuildGame" })

-- A command with no arguments, and one that fails on purpose.
vk.api.create_user_command("Hello", function()
  print("hello from init.lua")   -- print goes to the console (~)
  vk.notify("said hello in the console")
end, { nargs = 0, desc = "print to the console" })
vk.api.create_user_command("Oops", function()
  error("this command fails on purpose")
end, { desc = "show how Lua errors look" })

print("init.lua loaded")
