# Engine editor demo

Source of the "Engine editor demo" design, made in Claude Design on top of the
**frame_time UI** design system. Two boards, 1440 x 820 each:

- `Main.dc.html`: game view, Neovim buffer, console and inspector around the
  selected `player` entity. Spec: [`screen-spec.md`](screen-spec.md).
- `Code.dc.html`: script view. `scripts/player.lua` open in INSERT with a
  completion popup (`[field]`, `[buf]`, `[lsp]`), the console after a hot reload,
  and side panels `[watch]` (live values), `[docs]` (the field under the cursor)
  and `[attached to]`.

Other files:

- `ds/frametimeui/`: the copy of the design system the boards were built against.
  The canonical copy is `../design-system/`.
- `canvas.json`: board sizes and positions, and the design system version copied.

The boards need the Claude Design runtime (`support.js`) to render. For a page that
opens straight from disk, use the exported zip in `../` (an older snapshot of
`Main` only).
