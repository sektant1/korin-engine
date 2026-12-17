# Engine editor demo

Source of the "Engine editor demo" design (game view, Neovim buffer, console),
made in Claude Design on top of the **frame_time UI** design system.

- `Main.dc.html`: the screen. It uses the design system classes (`ft-menubar`,
  `ft-tree`, ...) and tokens instead of inline colors.
- `ds/frametimeui/`: the copy of the design system the demo was built against.
  The canonical copy is `../design-system/`.
- `canvas.json`: board size (1440 x 820) and the design system version it copied.

This file needs the Claude Design runtime (`support.js`) to render. For a page that
opens straight from disk, use the exported zip in `../` (an older snapshot).
