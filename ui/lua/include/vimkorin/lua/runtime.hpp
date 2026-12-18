// vimkorin::lua: Lua 5.4 config and scripting, shaped like Neovim's Lua API.
//
//   vk.g.mapleader = " "
//   vk.keymap.set("n", "<leader>b", ":BuildGame<CR>", { desc = "build" })
//   vk.api.create_user_command("Rebuild", function(opts)
//       vk.cmd("BuildGame! " .. opts.args)
//       vk.cmd("DebugStart")
//   end, { nargs = "*", desc = "build and debug" })
//
// The global `vk` table:
//   vk.keymap.set(mode, lhs, rhs, opts)   mode "n" | "i" | "c" or a list; rhs is a key
//                                         string (no remap) or function(count); opts.desc
//   vk.keymap.del(mode, lhs)
//   vk.api.create_user_command(name, cmd, opts)
//                                         cmd is a command string or function(opts) with
//                                         opts.args, opts.fargs, opts.bang; opts.desc,
//                                         opts.nargs ("0" rejects arguments)
//   vk.api.del_user_command(name)
//   vk.menu.add(menu, { label, cmd, keys, checked })
//                                         menu is created if needed; cmd is a command
//                                         line, checked a function returning a bool for
//                                         [x]/[ ] toggles. Also accepts
//                                         (menu, label, cmd, opts). The runtime removes
//                                         its entries when destroyed.
//   vk.menu.rule(menu)                    dashed separator
//   vk.menu.remove(menu, label)
//   vk.cmd(line)                          runs a command line; raises on failure
//   vk.notify(msg, level)                 command line message; level "error" fails it
//   vk.settings.set(path, value)          a Workspace setting ("Game.fov", 90); see :Settings
//   vk.settings.get(path)                 its current value
//   vk.g.mapleader                        leader, read when a mapping is set
//   vk.o.timeoutlen                       key sequence timeout, ms
//   print(...)                            to the console log
//
// The runtime also adds the commands :lua {code} (`:lua =expr` prints the value),
// :source {file} and :luafile {file}. Lua errors never escape: they come back as a
// failed CommandResult. Destroying the runtime removes every command, mapping and menu
// item it added. Nothing outside this module includes Lua or sol2 headers.
#pragma once

#include "vimkorin/command_registry.hpp"
#include "vimkorin/menu_bar.hpp"
#include "vimkorin/modal_input.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vimkorin { class Workspace; }

namespace vimkorin::lua {

class Runtime {
public:
    // Commands go to input.registry(); menus (when given) receive vk.menu entries.
    explicit Runtime(ModalInput& input, MenuBar* menu = nullptr);
    explicit Runtime(Workspace&);
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    CommandResult run(std::string_view code, std::string_view chunk_name = "=(lua)");
    CommandResult run_file(const std::string& path);
    // Runs `path` if it exists; a missing file is not an error.
    CommandResult load_config(const std::string& path);
    // Runs each existing file in order as one config: vk.action / vk.theme settings
    // from all of them apply together at the end (the settings panel's file first,
    // then init.lua, so hand-written settings win).
    CommandResult load_configs(const std::vector<std::string>& paths);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// $XDG_CONFIG_HOME/<app>/init.lua, or ~/.config/<app>/init.lua. On Windows first
// %LOCALAPPDATA%\<app>\init.lua (as Neovim).
std::string default_config_path(std::string_view app_name);

}  // namespace vimkorin::lua
