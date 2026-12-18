# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

**vim-korin**: a C++20 editor UI library for game engines that works like Neovim: a monospace cell grid,
split windows, modal keys, `:` commands and a Quake-style `~` console. The look
follows the **frame_time design guide** (`docs/design-guide/design-guide.md`). When this file
and the guide disagree on visuals, the guide wins.

## Core decision (do not re-litigate)

- vim-korin is **consumed like Dear ImGui**. The **host engine** owns the window, the
  GPU device and the swapchain. The **core** (`vimkorin::core`) owns layout, input
  state and widgets and produces backend-neutral draw data (`vimkorin::DrawList`).
  Optional **backends** render it (`vimkorin::vulkan`) and translate platform input
  (`vimkorin::sdl3`). An optional **app helper** (`vimkorin::app`) creates a window +
  swapchain for standalone tools and the sandbox.
- **Real Neovim is embedded** (`nvim --embed`, msgpack-RPC) only for text panels
  (code, shaders, config, notes). The file explorer is vim-korin's own
  (`vimkorin::FileTree` on the TreeView widget), not oil.nvim (user decision, 2026-12-17).
  vim-korin draws Neovim's grid with its own cell renderer.
- We do **not** reimplement vim text editing, and we do **not** host the library
  inside a Neovim distro.

## Architecture (top = what the user sees, bottom = GPU)

1. **Buffers**: content sources. Any buffer can show in any window (as in nvim).
   - Game view: GPU texture placed in a cell-aligned rect.
   - Scene / hierarchy: tree, `j`/`k`, `>` marks the active item.
   - Inspector: Dear ImGui, confined to the rect it is given. ImGui never owns layout.
   - Console (`~`): `λ` prompt, runs registered commands.
   - Text: backed by the embedded Neovim.
   - File explorer: `FileTree` (folders read on open) drawn by the TreeView widget.
2. **Layout tree**: binary splits like nvim windows. `Ctrl+h/j/k/l` moves focus by
   screen geometry; `Ctrl-w <>+-` and border drag resize. Layouts serialize to a file.
3. **Modal input + command registry**: one global state machine
   (Normal / Insert / Visual / Command), keymaps in a trie (counts, leader, timeouts),
   per-buffer-type keymaps. `:` commands and the console share **one** registry.
4. **Neovim bridge**: `nvim_ui_attach` with `ext_linegrid`, `ext_cmdline`,
   `ext_popupmenu`. Keys go in, grid events come out. Keep it behind a small
   `TextBuffer` interface so it can be swapped or stubbed in tests.
5. **Cell renderer**: glyph atlas, pixel-snapped 1 px lines, integer UI scaling,
   theme tokens. Draws vim-korin panels and Neovim's grid the same way.
6. **Window + GPU**: viewports render to textures.

## Design rules (summary of the guide; read the guide for details)

- **Theme is data.** Every color, spacing value, font size and line width comes from
  the theme struct (`vimkorin::Palette` etc.). Never hardcode a color or pixel size in a widget.
- **Text first.** State is shown with characters before color: `>` active, `[+]` dirty,
  `[x]` checked, `error:`/`warning:`/`note:` prefixes, `λ` prompt, `_` cursor.
  Color only reinforces.
- **Flat and square.** No shadows, gradients, rounded corners, blur, transparency,
  icons or icon fonts.
- **Still.** No animations, transitions or spinners. The only motion is the cursor
  blink (1.06 s cycle, hard step, restarts on every move; off under reduce-motion).
- **One monospace font**, regular + bold, ligatures off, nothing readable below 14 px.
- **Grid.** Text widgets size and place themselves in whole cells
  (cell = advance × 1.2 × font size). Every metric derives from that one constant.
- **Lines** snap to whole physical pixels: 1 px solid borders, 1 px dashed (3 on / 3 off)
  separators, 3 px accent edges only to mark state (callouts). The menu bar and tab strip
  are drawn like popup rows: key letter/number in `accent`, current item on `line`.
- **Accent** (`#FF6A61`) under ~5% of screen pixels; never a background except the
  block cursor cell.
- **Feedback is text** on the command line or status line. No toasts.
- **Color space:** tokens are sRGB. Convert to linear only for sRGB render targets.
  Check: text on `editor` must screenshot as `#E6E1D6`.
- Neovim's colorscheme is **generated from the Palette struct**, never edited by hand.

Before finishing any widget, run the guide's checklist (section 11.5): theme-only
colors that pass the contrast table, a marker character for every state, no
animation, crisp lines at 1x/2x/3x, keyboard-only use with visible focus,
left-aligned monospace text >= 14 px.

## Code conventions

- C++20, CMake. Library targets `vimkorin::core`, `vimkorin::vulkan`, `vimkorin::opengl3`,
  `vimkorin::sdl3`, `vimkorin::glfw`, `vimkorin::app`, `vimkorin::lua`; `sandbox` app;
  tests and tools only when top-level.
- Namespaces: `vimkorin::` for the core, `vimkorin::vulkan`, `vimkorin::opengl3`,
  `vimkorin::sdl3`, `vimkorin::glfw`, `vimkorin::app`, `vimkorin::lua` for the optional
  modules. Headers under `<vimkorin/...>`.
- Core, editor, opengl3 and glfw build with `-fno-exceptions -fno-rtti`: no `throw`/`try`
  there. Use `vimkorin::fatal` (error.hpp) or a `CommandResult`; `core/src/exceptions.hpp`
  has `detail::guarded` for host callbacks and `detail::parse_int` instead of `std::stoi`.
- The core never includes SDL or Vulkan headers. Backends never own the host's
  device or swapchain; they take handles in an init struct.
- No widget reads raw pixels or colors directly; go through the theme and the cell renderer.
- Keep the Neovim RPC code isolated in its own module; nothing else includes msgpack.
- Prefer small, testable pieces: layout tree, keymap trie and command registry should
  have unit tests that need no window or GPU.

## Build order (current plan)

1. Cell renderer, theme struct, split tree, `Ctrl+hjkl`, status line
2. Modal input, keymap trie, `:` commands, `~` console
3. Game view, hierarchy and inspector buffers
4. Embedded Neovim text panel, then the FileTree explorer, then open-asset RPC
5. Layouts saved to file, drag-resize, fuzzy asset picker

## Decided stack

- **Platform:** Linux first (Wayland and X11). Windows later (named-pipe RPC then).
- **Window/input:** SDL3. **GPU:** Vulkan (shaders compiled with `glslc`).
- **Font:** JetBrains Mono NL (Regular + Bold, OFL) vendored in `assets/fonts/`.
- **Tests:** doctest via CMake `FetchContent`.
- **Scripting / config:** Lua 5.4 + sol2 (`FetchContent`) in the optional `vimkorin::lua`
  module. The host loads an `init.lua` with a Neovim-shaped `vk` API (`vk.keymap.set`,
  `vk.api.create_user_command`, `vk.cmd`). Host and user commands start uppercase
  (`:BuildGame`), built-ins are lowercase. Nothing outside `vimkorin::lua` includes Lua.

## Layout of the repo

- `core/` — `vimkorin::core`: theme, cell metrics, draw list, canvas, font atlas (CPU,
  FreeType, embedded JetBrains Mono NL), layout tree, focus, widgets, and
  `vimkorin::Workspace` (the whole editor behind `key`/`mouse`/`tick`/`frame`; host panels
  are `Buffer`s, text comes from a `TextBackend`). No SDL, no Vulkan. Everything here is
  unit-testable; `tests/test_workspace.cpp` drives the Workspace with a fake TextBackend.
- Renderers consume `vimkorin::DrawData` (`tessellate()`, core `draw_data.hpp`): vertices,
  indices, one batch per texture, one `color * texture` shader. `backends/vulkan/` —
  `vimkorin::vulkan` (dynamic rendering); `backends/opengl3/` — `vimkorin::opengl3`
  (GL 3.3 / GLES 3, loads GL through the host's `get_proc_address`, links no GL).
  `tools/render_check` and `tools/gl_check` draw the same card (`card.hpp`) and must read
  back identical pixels. `backends/sdl3/` and `backends/glfw/`: input, DPI, clipboard.
- `app/` — `vimkorin::app`: SDL3 window + Vulkan swapchain helper, PNG screenshots.
- `lua/` — `vimkorin::lua`: Lua 5.4 + sol2 runtime, the `vk` API, `:lua` / `:source`.
  Its tests build as `vimkorin_lua_tests`.
- `docs/design-guide/`: `design-guide.md` (the visual rules), `design-system/` and
  `editor-demo/` (snapshots of the Claude Design artifacts). To sync them with the
  remote design, follow `docs/design-guide/SYNC.md`.
- `showcase/`: every design system component as the library draws it, like the ImGui
  demo (`make showcase`). The page is `vimkorin::layout_showcase` in core; when you
  add a widget, give its catalog entry in `core/src/showcase.cpp` a sample.
- `sandbox/` (with an example `init.lua`), `tools/render_check/`, `tests/` (`vimkorin_tests`, links only core).
- Build: `cmake --preset debug && cmake --build --preset debug && ctest --preset debug`.
  `--preset tests-only` builds the tests without SDL/Vulkan.

## Open decisions (ask before assuming)

- Neovim config: the user's own `~/.config/nvim`, a bundled one, or both?
