# Modal input, `:` commands and the `~` console

Date: 2026-12-17. Build order step 2 (CLAUDE.md).

## Intent

The sandbox should show vim-korin working as a library, not a mockup. The user
picked "build the most important widgets first", following the build order: the
input and command layer comes first because every later widget (hierarchy `j`/`k`,
inspector focus, the Neovim panel) sits on it. Each step must show up in the
sandbox.

## Goals

- One global mode state machine: Normal, Insert, Command (Visual exists in `Mode`
  but stays unused until there is a buffer to select in).
- One command registry shared by the `:` command line and the console.
- A command line widget under the status line (guide 6.10, design system
  CommandLine): `λ` prompt, typed text, static `_` cursor, messages, errors,
  `-- INSERT --`, pending keys on the right.
- A Quake console toggled with backtick or `~`, opening over the top of the screen
  with no animation, with a `λ` prompt and a scrollback log.
- A keymap trie per mode: multi-key sequences (`<C-w>h`), counts (`3<C-w>l`),
  leader, timeout. The pending sequence shows on the command line.
- Sandbox commands that act on the real layout: `:sp`, `:vsp`, `:close`, `:q`,
  `:only`, `:echo`, `:help`, plus `clear` in the console.
- Everything above is in `vimkorin::core` and unit-tested with no window or GPU.
- Engine actions work like Neovim commands. The host registers commands such as
  `:BuildGame` and `:DebugStart` in C++; the user binds them to keys and adds their
  own commands in an `init.lua`, with an API shaped like Neovim's (`vk.keymap.set`,
  `vk.api.create_user_command`, `vk.cmd`). Optional module `vimkorin::lua`.

## Non-goals

- Text editing in Insert mode. Insert only changes the mode and the messages; text
  buffers arrive with the embedded Neovim (step 4).
- Visual mode, `/` search, command history persistence, `:` completion popup.
- IME / composed text input. Printable keys come from key events only.
- Mouse input.

## Anti-goals (a failure even if it works)

- Any animation other than the cursor blink: no console slide, no blinking prompt.
- A second command system for the console.
- A widget that hardcodes a color, a pixel size or a key.
- SDL or Vulkan types in the core.

## Constraints

- Theme is data: every color, padding and size from `Theme`; any new value (console
  height, scrollback size, key timeout) becomes a theme or config field.
- Grid: the command line is one cell row; the console sizes itself in whole rows.
- Text first: `λ` prompt, `_` cursor, `error:` prefix, `ok` for success.
- Feedback is text on the command line, no toasts.

## Approaches

- **A. Input and commands first (picked).** Mode machine, registry, command line,
  console, then the trie. Everything later depends on it; visible early as `:` and
  `~`. Cost: the screen changes less than with B at first.
- B. Visual widgets first (tree, panel titles, tab strip) with static data. Looks
  like the demo sooner, but each widget would get ad hoc key handling that the trie
  later replaces.
- C. A minus the trie. Same visible result sooner, but counts and leader wait.

The user picked A.

Config language, decided in the same conversation:

- **Lua now (picked).** Lua 5.4 + sol2, `init.lua` with a Neovim-shaped API. Has
  logic and functions; costs a new dependency and a binding module.
- Ex-style `init.vk` (lines of `:` commands, run by `:source`). No dependency, no
  logic.
- Ex-style now, Lua later on the same registry.

The user picked Lua now. This closes the CLAUDE.md open decision on scripting.

## Design

### Keys (`input.hpp`, `vimkorin::sdl3`)

`KeyEvent` keeps its shape. Change: a printable key carries the code point it
types, shifted (`:` not `;` + shift, `~` not `` ` `` + shift), and `mod_shift` is
dropped for printable keys. `translate_key` gets it from
`SDL_GetKeyFromScancode(scancode, mod, false)`, so it follows the keyboard layout.
Named keys and Ctrl chords are unchanged (`<C-w>` stays `{'w', mod_ctrl}`).

A small `key_notation(KeyEvent)` / `parse_keys("<C-w>h")` pair turns keys to and
from vim notation for keymaps, tests, the sandbox `--keys` flag and the pending-keys
display.

### Command registry (`command_registry.hpp`)

```cpp
struct CommandResult { bool ok = true; std::string message; };  // message may be empty
using CommandFn = std::function<CommandResult(std::string_view args)>;
void add(std::string name, int min_abbrev, CommandFn fn, std::string help);
CommandResult run(std::string_view line);   // "vsp", "vsplit foo", " echo hi"
```

Vim-style abbreviations: `add("vsplit", 2, ...)` accepts `vs`, `vsp`, ... `vsplit`.
Exact names win over prefixes. Unknown command:
`error: E492: Not an editor command: foo`. Empty line: no-op. `list()` feeds
`:help`.

### Line editor (`line_editor.hpp`)

The text being typed, with a cursor: insert a code point, backspace, left/right,
home/end (`<C-a>`/`<C-e>` later), and an in-memory history walked with up/down.
Shared by the command line and the console.

### Keymap trie (`keymap.hpp`)

Per mode, maps key sequences to an action name (a registry command line, e.g.
`"wincmd h"`). `feed(KeyEvent, now_ms)` returns one of: `pending`, `matched{action,
count}`, `no_match{keys}`. Counts are leading digits in Normal mode (`0` alone is
not a count). `<leader>` is a configurable key (default Space; Vim's is `\`). The timeout
(`timeoutlen`, default 1000 ms) is a config value; the clock is passed in, so tests
need no sleeping. When a sequence is both a match and a prefix (`<C-w>` vs
`<C-w>h`), it waits for the next key or the timeout, as vim does.

### Mode machine (`modal_input.hpp`)

`ModalInput` owns the mode, the keymaps, the command line state, the console state
and a reference to the registry. `handle(KeyEvent, now_ms)` and `tick(now_ms)` (for
timeouts). Rules:

| Mode / state | Key | Result |
|---|---|---|
| Normal | `:` | Command mode, empty line |
| Normal | `i` | Insert mode, message `-- INSERT --` |
| Normal | `` ` `` or `~` | console opens (console has input focus) |
| Normal | anything else | goes through the Normal keymap trie |
| Insert | `Esc` | Normal, message cleared |
| Command | printable / editing keys | line editor |
| Command | `Enter` | run the line; back to Normal; result on the command line |
| Command | `Esc` | back to Normal, nothing run |
| Console open | printable / editing keys | console line editor |
| Console open | `Enter` | echo `λ line` to the log, run it, append the result |
| Console open | `` ` ``, `~` or `Esc` | console closes (guide 8: the toggle key opens and closes it) |

Results: an `ok` result shows its message in `code_text` (nothing if empty); a
failed one shows `error: ...` with the prefix in `accent`.

Window commands from the Normal trie (`<C-w>h/j/k/l`, `<C-w>s`, `<C-w>v`,
`<C-w>c`, `<C-w>o`) and the existing `Ctrl+h/j/k/l` map to registry commands, so
keys and `:` share one path.

### Command line widget (`command_line.hpp`)

Layout + draw, like the status line. One grid row on `code_bg` under the status
line. Contents by state:

- Command mode: `λ` (`accent`) + typed text (`text`) + `_` (`accent`) after the
  cursor position.
- Message: `λ` + message, `error:` part in `accent`, rest in `text`.
- Insert: `-- INSERT --` in bold `text`, with no prompt before it.
- Pending keys (`<C-w>`, `3`) right-aligned in `muted`.

### Console widget (`console.hpp`)

Overlay drawn last, from the top of the window down to a theme-defined fraction of
the height (`ConsoleStyle::height_ratio`, default 0.4), snapped to whole rows.
`code_bg` fill, 1 px `line` bottom border. Log lines bottom-up above the prompt:
input echo `λ cmd` in `muted`, output in `code_text`, `ok` in `code_str`,
`error:`/`warning:` prefix in `accent`. Scrollback capped
(`ConsoleStyle::max_lines`, default 500). Prompt row: `λ` + text + `_`.

### Command names

As in Neovim: built-in commands are lowercase (`split`, `echo`); commands added by
the host or by the user start with an uppercase letter (`BuildGame`). `add` rejects
an uppercase built-in or a lowercase user command. User commands are not
abbreviated (Neovim allows unique prefixes; vim-korin requires the full name, to
keep `:B` from changing meaning when a command is added). Commands may take a
bang (`:BuildGame!`) and arguments; the callback gets both.

### Keymap actions

A mapping's right-hand side is either a key string or a callback:

- **Key string** (`":BuildGame<CR>"`): fed back through `ModalInput` as keys, with
  no further remapping (Neovim's `noremap`, the only kind vim-korin offers).
- **Callback**: called with the count. Lua functions arrive this way.

### Lua config (`vimkorin::lua`, optional target)

Lua 5.4 (source via `FetchContent`, built as a static library) and sol2 v3
(header-only, `FetchContent`). CMake option `VIMKORIN_LUA`, default ON. The core
does not depend on it; nothing outside this module includes Lua or sol2 headers.

`vimkorin::lua::Runtime` takes a `ModalInput&` and a `CommandRegistry&` and exposes
a global `vk` table shaped like Neovim's:

| Lua | Does |
|---|---|
| `vk.keymap.set(mode, lhs, rhs, opts)` | `mode` is `"n"`, `"i"`, `"c"` or a list; `rhs` a key string or a function; `opts.desc` |
| `vk.keymap.del(mode, lhs)` | removes a mapping |
| `vk.api.create_user_command(name, cmd, opts)` | `cmd` a function (gets `{args, fargs, bang}`) or a command string; `opts.desc`, `opts.nargs` |
| `vk.api.del_user_command(name)` | |
| `vk.cmd(str)` | runs a command line through the registry; raises a Lua error on failure |
| `vk.g.mapleader` | leader key, read when a mapping containing `<leader>` is set (as in Neovim) |
| `vk.o.timeoutlen` | key sequence timeout in ms |
| `vk.notify(msg, level)` | message on the command line; level `"error"`/`"warn"` add the prefix |
| `print(...)` | goes to the console log |

Commands added by the runtime itself: `:lua {code}` (run a chunk), `:source {file}`
(run a Lua file), `:luafile` as an alias. A Lua error never crashes the host: it
becomes `error: init.lua:12: ...` on the command line and in the console log.

The host chooses the config path. `Runtime::load_config(path)` runs it if it
exists; a missing file is not an error. The sandbox uses `--config FILE`, default
`$XDG_CONFIG_HOME/vim-korin/init.lua` (falling back to `~/.config/...`).

### Sandbox

- Status line + command line at the bottom; console overlay when open.
- Registers `split/sp`, `vsplit/vs`, `close/clo`, `only/on`, `quit/q`,
  `wincmd`, `echo`, `help`, and `clear` (console log).
- Registers sample host commands `:BuildGame` and `:DebugStart` that only report
  (`ok build started (sandbox has no game)`), to show host commands end to end.
- Ships `sandbox/init.lua` as an example config: leader, `<leader>b` ->
  `:BuildGame`, a user command made in Lua that chains two others.
- `:q` closes the focused window; on the last one it quits.
- `--keys` accepts vim notation (`":vsp<CR><C-w>l~echo hi<CR>"`) so screenshots can
  show each state; `--config FILE` picks the init.lua.

## Build steps (each one visible in the sandbox)

1. Key notation + shifted printable keys in `translate_key`.
2. Command registry + line editor.
3. Mode machine (no trie yet: direct `:`/`i`/Esc/`~`) + command line widget;
   sandbox `:` commands work.
4. Console widget.
5. Keymap trie with counts, leader, timeout; `<C-w>` window commands and pending
   keys display; callback actions.
6. `vimkorin::lua`: Lua + sol2 build, `vk` API, `:lua`, `:source`, sandbox
   `init.lua` with sample host commands.

## Left to the builder

- Exact names of types and files beyond the ones above.
- How `ModalInput` exposes its state to the widgets (getters or a snapshot struct).
- Which theme struct holds `ConsoleStyle` and the timeout.
- Whether `wincmd` takes a count from the trie or the trie repeats the action.
