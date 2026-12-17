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
//   vk.cmd(line)                          runs a command line; raises on failure
//   vk.notify(msg, level)                 command line message; level "error" fails it
//   vk.g.mapleader                        leader, read when a mapping is set
//   vk.o.timeoutlen                       key sequence timeout, ms
//   print(...)                            to the console log
//
// The runtime also adds the commands :lua {code} (`:lua =expr` prints the value),
// :source {file} and :luafile {file}. Lua errors never escape: they come back as a
// failed CommandResult. Destroying the runtime removes every command and mapping it
// added. Nothing outside this module includes Lua or sol2 headers.
#pragma once

#include "vimkorin/command_registry.hpp"
#include "vimkorin/modal_input.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace vimkorin::lua {

class Runtime {
public:
    explicit Runtime(ModalInput& input);  // commands go to input.registry()
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    CommandResult run(std::string_view code, std::string_view chunk_name = "=(lua)");
    CommandResult run_file(const std::string& path);
    // Runs `path` if it exists; a missing file is not an error.
    CommandResult load_config(const std::string& path);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// $XDG_CONFIG_HOME/<app>/init.lua, or ~/.config/<app>/init.lua.
std::string default_config_path(std::string_view app_name);

}  // namespace vimkorin::lua
