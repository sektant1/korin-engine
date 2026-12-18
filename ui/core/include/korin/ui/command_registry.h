// The one command registry behind `:` commands, the console and keymaps (CLAUDE.md:
// `:` commands and the console share one registry).
//
// Names follow Neovim: built-in commands are lowercase letters and may be
// abbreviated down to `min_abbrev` characters (`vs`, `vsp`, ... `vsplit`). Commands
// added by the host or the user start with an uppercase letter, may contain digits,
// and are matched by full name only (`:BuildGame`).
#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace kr::ui {

struct CommandResult {
    bool ok = true;
    std::string message; // shown on the command line / console; may be empty
};

struct CommandArgs {
    std::string_view args; // text after the name (and bang), trimmed
    bool bang = false;     // `:Name!`
};

using CommandFn = std::function<CommandResult(const CommandArgs&)>;

struct CommandOptions {
    int min_abbrev = 0;          // built-ins only; 0 = full name only
    std::string help;            // one line, for :help
    const void* owner = nullptr; // who added it (e.g. a script runtime), for cleanup
};

struct CommandInfo {
    std::string name;
    int min_abbrev = 0;
    std::string help;
    CommandFn fn;
    const void* owner = nullptr;
};

class CommandRegistry {
  public:
    // Adds or replaces a command. False if the name is invalid (see above) or
    // min_abbrev is larger than the name.
    bool add(std::string name, CommandFn fn, CommandOptions opts = {});
    bool remove(std::string_view name);
    // Removes every command added with this owner; returns how many.
    int remove_owned_by(const void* owner);

    // Resolves a typed name (full or abbreviated). Null if unknown.
    const CommandInfo* find(std::string_view typed) const;

    // Runs one command line: optional leading spaces and ':', a name, an optional
    // '!', then arguments. An empty line is a no-op. Unknown names fail with
    // "E492: Not an editor command: <line>".
    CommandResult run(std::string_view line) const;

    void set_fallback(std::function<CommandResult(std::string_view)> fn) { fallback_ = std::move(fn); }

    std::vector<const CommandInfo*> list() const; // sorted by name

  private:
    std::function<CommandResult(std::string_view)> fallback_;
    std::map<std::string, CommandInfo, std::less<>> commands_;
};

} // namespace kr::ui
