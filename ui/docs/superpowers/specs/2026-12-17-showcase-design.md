# Showcase: every component, like the ImGui demo

## Intent

A page that shows every frame_time UI component as vim-korin draws it, the way
`ImGui::ShowDemoWindow()` shows Dear ImGui. It is the living counterpart of the
`Components.dc.html` board: it shows at a glance which components exist in the
library and how they look, and a host engine can open it inside itself.

## Scope (picked: option 1)

- Show the components that exist today: **StatusLine** and **CommandLine** (whose
  sample includes the console, its log; the design system has no separate console
  component, so the count is 2 of 15).
- The other 13 (MenuBar, TabStrip, Panel, TreeView, PopupMenu, Button, TextInput,
  Toggle, Slider, Progress, Diagnostic, CodeBlock, Table) appear as a placeholder row.
  Each one replaces its placeholder when it is implemented.
- Non-goals: implementing any new widget; a menu bar or navigation chrome around
  the page; interactive controls inside the samples (they are static data).

## Approaches

1. **Library function + thin executable (picked).** `vimkorin::Showcase` in core
   lays out and draws the page into a Rect like any widget; `showcase/` is a small
   app on the app helper. Hosts can embed it, and the layout is unit-testable.
2. Executable only (`tools/showcase`): simpler, but hosts can't embed it and
   nothing is testable.
3. A sandbox mode: reuses the window, but mixes manual editor testing with the
   component catalog in a 473-line file.

## Design

**Core** (`core/include/vimkorin/showcase.hpp`, `core/src/showcase.cpp`):

- The catalog is data: a list of groups (Layout, Navigation, Controls, Feedback,
  Text, in the board's order), each with its components in the board's order.
  Each component has a name, the design system's one-line summary, and either a
  sample-drawing function or nothing (placeholder).
- `struct ShowcaseState { int scroll_rows; }` plus key handling: `j`/`k` one
  row, `<C-d>`/`<C-u>` half a page, `gg`/`G` top and bottom. The scroll is
  clamped to the content.
- `ShowcaseLayout layout_showcase(const ShowcaseState&, Rect area, const Theme&,
  const CellMetrics&)` and `draw_showcase(Canvas&, const ShowcaseLayout&)`, the
  same split as the other widgets. Everything is in whole grid rows, on `editor`.
- Page content, top to bottom:
  - A header row: `# components` (marker `accent`, bold `text`) and, right-aligned
    in `muted`, `frame_time UI · 2 of 15 implemented` (counted from the
    catalog, so it stays true).
  - Per group: a `## Layout` heading (marker `accent`, bold `text`), then one
    block per component. The left column is the component name in `text`, padded
    to a fixed width in cells. The right column is the sample, or
    `not implemented` in `muted` for a placeholder, then the summary in `muted`.
  - Groups are separated by a 1 px dashed `line`.
- Samples, drawn by the real widgets into a sub-rect of the page:
  - StatusLine: the board's three rows (NORMAL, INSERT with `[build failed]`,
    VISUAL).
  - CommandLine: a message with pending `<C-w>`, and `-- INSERT --`.
  - Console: a short log (input, output, `Host_Error:` error) with the `λ _`
    prompt, at a fixed height.

**Executable** (`showcase/main.cpp`, target `showcase`, built with the sandbox
when all modules are on):

- Window from the app helper, input through `vimkorin::sdl3`, render through
  `vimkorin::vulkan`, like the sandbox.
- Flags: `--scale N`, `--size WxH`, `--screenshot out.png` (one frame, then exit).
- `q` or closing the window quits.

**Tests** (`tests/test_showcase.cpp`): the header count matches the catalog;
placeholders produce `not implemented`; every row stays inside the area; the
scroll is clamped at both ends; group order matches the board.

## Left to the builder

The exact name column width, the console sample height, and how
`ShowcaseLayout` stores runs (it can reuse `TextRun`).
