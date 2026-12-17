# Engine editor demo

Source of the "Engine editor demo" design, made in Claude Design on top of the
**frame_time UI** design system. Eight boards, 1440 px wide (820 tall unless noted):

- `Start.dc.html`: home, the main menu.
- `New.dc.html`: new project, a form and the files it will create.
- `Open.dc.html`: open project, an oil-style folder picker.
- `Build.dc.html`: loading, compiling the project.
- `BuildFailed.dc.html`: loading, the build failed.
- `Main.dc.html`: editor with game view, Neovim buffer, console and inspector
  around the selected `player` entity. Spec: [`screen-spec.md`](screen-spec.md).
- `Code.dc.html`: script view. `scripts/player.lua` open in INSERT with a
  completion popup (`[field]`, `[buf]`, `[lsp]`), the console after a hot reload,
  and side panels `[watch]`, `[docs]` and `[attached to]`.
- `Components.dc.html`: showcase of every design system component (2980 tall).

Other files:

- `ds/frametimeui/`: the copy of the design system the boards were built against.
  The canonical copy is `../design-system/`.
- `canvas.json`: board sizes and positions, and the design system version copied.

The boards need the Claude Design runtime (`support.js`) to render. For a page that
opens straight from disk, use the exported zip in `../` (an older snapshot of
`Main` only).
