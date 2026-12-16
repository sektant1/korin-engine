# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

A C++20 game engine whose editor UI works like Neovim: a monospace cell grid,
split windows, modal keys, `:` commands and a Quake-style `~` console. The look
follows the **frame_time design guide** (`docs/design-guide.md`). When this file
and the guide disagree on visuals, the guide wins.

## Core decision (do not re-litigate)

- The **engine owns** the window, the GPU, the layout and all rendering.
- **Real Neovim is embedded** (`nvim --embed`, msgpack-RPC) only for text panels
  (code, shaders, config, notes) and the file explorer (oil.nvim running inside it).
  The engine draws Neovim's grid with its own renderer.
- We do **not** reimplement vim text editing, and we do **not** host the engine
  inside a Neovim distro.

## Architecture (top = what the user sees, bottom = GPU)

1. **Buffers**: content sources. Any buffer can show in any window (as in nvim).
   - Game view: GPU texture placed in a cell-aligned rect.
   - Scene / hierarchy: tree, `j`/`k`, `>` marks the active item.
   - Inspector: Dear ImGui, confined to the rect it is given. ImGui never owns layout.
   - Console (`~`): `]` prompt, runs registered commands.
   - Text and file explorer: backed by the embedded Neovim.
2. **Layout tree**: binary splits like nvim windows. `Ctrl+h/j/k/l` moves focus by
   screen geometry; `Ctrl-w <>+-` and border drag resize. Layouts serialize to a file.
3. **Modal input + command registry**: one global state machine
   (Normal / Insert / Visual / Command), keymaps in a trie (counts, leader, timeouts),
   per-buffer-type keymaps. `:` commands and the console share **one** registry.
4. **Neovim bridge**: `nvim_ui_attach` with `ext_linegrid`, `ext_cmdline`,
   `ext_popupmenu`. Keys go in, grid events come out. Keep it behind a small
   `TextBuffer` interface so it can be swapped or stubbed in tests.
5. **Cell renderer**: glyph atlas, pixel-snapped 1 px lines, integer UI scaling,
   theme tokens. Draws engine panels and Neovim's grid the same way.
6. **Window + GPU**: viewports render to textures.

## Design rules (summary of the guide; read the guide for details)

- **Theme is data.** Every color, spacing value, font size and line width comes from
  the theme struct (`ui::Palette` etc.). Never hardcode a color or pixel size in a widget.
- **Text first.** State is shown with characters before color: `>` active, `[+]` dirty,
  `[x]` checked, `error:`/`warning:`/`note:` prefixes, `]` prompt, `_` cursor.
  Color only reinforces.
- **Flat and square.** No shadows, gradients, rounded corners, blur, transparency,
  icons or icon fonts.
- **Still.** No animations, transitions or spinners. The only motion is the cursor
  blink (1.06 s cycle, hard step, restarts on every move; off under reduce-motion).
- **One monospace font**, regular + bold, ligatures off, nothing readable below 14 px.
- **Grid.** Text widgets size and place themselves in whole cells
  (cell = advance × 1.2 × font size). Every metric derives from that one constant.
- **Lines** snap to whole physical pixels: 1 px solid borders, 1 px dashed (3 on / 3 off)
  separators, 2-3 px accent edges only to mark state.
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

- C++20, CMake. Engine library + `sandbox` app (see the blog series layout).
- Namespaces: `engine::` for core, `ui::` for the UI library.
- No widget reads raw pixels or colors directly; go through the theme and the cell renderer.
- Keep the Neovim RPC code isolated in its own module; nothing else includes msgpack.
- Prefer small, testable pieces: layout tree, keymap trie and command registry should
  have unit tests that need no window or GPU.

## Build order (current plan)

1. Cell renderer, theme struct, split tree, `Ctrl+hjkl`, status line
2. Modal input, keymap trie, `:` commands, `~` console
3. Game view, hierarchy and inspector buffers
4. Embedded Neovim text panel, then oil.nvim explorer, then open-asset RPC
5. Layouts saved to file, drag-resize, fuzzy asset picker

## Decided stack

- **Platform:** Linux first (Wayland and X11). Windows later (named-pipe RPC then).
- **Window/input:** SDL3. **GPU:** Vulkan (shaders compiled with `glslc`).
- **Font:** JetBrains Mono NL (Regular + Bold, OFL) vendored in `assets/fonts/`.
- **Tests:** doctest via CMake `FetchContent`.

## Layout of the repo

- `ui/` — library `ui`: theme, cell metrics, layout tree, focus, draw list, widgets.
  No SDL, no Vulkan, no FreeType. Everything here is unit-testable.
- `engine/` — library `engine`: SDL3 window, Vulkan context, glyph atlas (FreeType),
  cell renderer that consumes `ui::DrawList`. Only place that touches the GPU.
- `sandbox/` — app. `tests/` — `ui_tests` (links only `ui`).
- Build: `cmake --preset debug && cmake --build --preset debug && ctest --preset debug`.
  `--preset tests-only` builds the tests without SDL/Vulkan.

## Open decisions (ask before assuming)

- Neovim config: the user's own `~/.config/nvim`, a bundled one, or both?
- Engine scripting language: Lua (via sol2) to match Neovim?
