# Engine editor screen

Copied from the Claude Doc "Engine editor screen" (2026-12-17). It describes
`Main.dc.html`.

## Overview

The screen is the engine's main editor window, built entirely from the frame_time
UI design system: a game view, an embedded Neovim buffer, a Quake-style console and
an inspector around one selected entity, `player`. It is a static mockup at
1440 x 820 that fills the window; no control acts. The engine name `engine_` is a
placeholder, and the figures on screen (16.6 ms, 31 entities) are sample values.

## Layout

The window stacks a menu bar, a three-column work area, a status line and a command
line. The center column takes all spare width; the side columns wrap under it on
narrow screens.

```
┌─ menu bar ──────────────────────────────────────────────────┐
├─ tree ───────┬─ tabs: game · scene · grid.frag ────┬─ inspector ─────┤
│ [tree] assets/│ game view (400 px tall)          │ Transform       │
│               │                                  │ Player          │
├─ Scene ───────┤                                  │ Render          │
│ level_01 tree ├─ player.lua ──────┬─ [console] ────┤ note            │
│               │ Neovim buffer     │ Quake console  │ Apply  Revert   │
│ 31 entities   │                   │                │                 │
├─ status line ─┴───────────────────┴────────────────┴─────────────────┤
└─ command line ─────────────────────────────────────────────────┘
```

| Region | Width | Surface |
|---|---|---|
| Left column (tree, scene) | 250 px base | `chrome` |
| Center column (tabs, game view, buffer, console) | fills the rest, 560 px minimum | `editor`, game view and buffers on `code_bg` |
| Right column (inspector) | 465 px | `chrome` |
| Neovim buffer / console split | 420 px / 340 px base, side by side, 260 px minimum height | `code_bg` |

## Panels

Each region shows one piece of the same editing session: the player script is open
and unsaved, and the player entity is selected everywhere.

| Panel | What it shows |
|---|---|
| Menu bar | `engine_` name; items Scene (current), Assets, Build, Run, Help; tagline `sandbox · vulkan · debug` |
| Asset tree (`[tree] assets/`) | `scenes/` open with `level_01.scene` active and `menu.scene`; `scripts/` open with `player.lua [+]` and `camera.lua`; `shaders/` and `textures/` closed; `project.lua` |
| Scene tree | `level_01` with camera, sun, player (active), terrain, props (meta `24`); footer `31 entities, 9 materials` |
| Tab strip | `game` active, then `scene` and `grid.frag` |
| Game view | Perspective ground grid, a rock cube in `muted`, the selected player cube in `accent` with an x/y/z gizmo; overlays `persp · shaded · grid 1 m`, `16.6 ms · 60 fps`, `selected: player` |
| Neovim buffer | `scripts/player.lua [+]`: an 11-line Lua `Player:on_update(dt)` with relative line numbers, cursor on line 6, column 5, `~` past the end |
| Console | `map level_01`, load counts, `r_vsync 1`, a `warning: rock_n.png has no mipmaps [-Wassets]`, a script reload with `ok`, an empty `] _` prompt |
| Inspector | Transform (pos.x 2.40, pos.y 0.00, pos.z -1.20, rot.y 90° as steppers); Player (speed 4.5 and jump 0.55 sliders, cast shadows on, god mode off); Render (lit selected over unlit); a note that changes apply on `:w` or hot reload; Apply and Revert buttons |
| Status line | `NORMAL`, `scripts/player.lua [+]`, `lua`, `6:5`, `54%`, `16.6 ms` |
| Command line | `λ reloaded player.lua, built in 9 ms`, pending keys `<C-w>` on the right |

## States and markers

Every state on screen is carried by a character first and color second.

| State | Marker | Where |
|---|---|---|
| Active item | `>` marker, bold, `accent`, `raised` row | `level_01.scene`, `player` in the scene tree |
| Current menu item | `raised` fill, 2 px `accent` underline | Scene |
| Active tab | `editor` fill, 2 px `accent` top edge | `game` |
| Unsaved buffer | `[+]` in `accent` | tree, buffer title, status line |
| Folder | `link` color, trailing `/`, `▾` open or `▸` closed | asset tree |
| Selected object | `accent` outline | player cube in the game view |
| Cursor (NORMAL) | block cell, `accent` fill, glyph in `desk` | line 6 of `player.lua` |
| Mode | `NORMAL` in bold `muted`, first status cell | status line |
| Checked / unchecked | `[x]` / `[ ]` | cast shadows / god mode |
| Selected option | `(*)` / `( )` | lit / unlit |
| Warning | `warning:` in `accent`, flag in `muted` | console |
| Success | `ok` in `code_str` | console |
| Keyboard focus | 1 px `accent` outline | Apply button |
| Pending keys | `<C-w>` in `muted` | command line |

## Design system usage

The screen loads frame_time UI's `tokens.css` and component stylesheet and takes
every color, spacing step and line width from its tokens; no hex values are written
in the markup.

| Design system component | Used for |
|---|---|
| MenuBar | top bar |
| Panel (title bar) | `[tree] assets/`, Scene, `player.lua`, `[console]`, Inspector titles |
| TreeView | asset tree and scene tree |
| TabStrip | game / scene / grid.frag |
| CodeBlock | Neovim buffer: gutter, syntax colors, block cursor |
| CommandLine (console) | console log and the bottom command line |
| Diagnostic | console warning |
| Slider (NumberField) | Transform steppers |
| Slider | speed and jump |
| Toggle | checkboxes and radios |
| Diagnostic (callout) | the inspector note |
| Button | Apply, Revert |
| StatusLine | status line |

Type follows the system's styles: `grid` (16 px, 1.2 line height) for trees, the
buffer and the console; `ui` (16 px) for the inspector; `small` (14 px) for title
bars, overlays and the status line. The game view drawing is plain SVG colored with
`line`, `muted`, `accent`, `code_ty` and `code_num`; the design system has no
component for it.
