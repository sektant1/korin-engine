A terminal-era UI for game engine tools: editor panels, debug overlays, in-game consoles and menus. It reads like an old IDE or vim in a terminal plus the Quake console, built from text, a character grid, 1 px lines and flat fills. It copies no real product.

## Principles

- **Readability wins over theme.** The theme lives in the frame and the details (bars, markers, prompts, cursors). When the look and readability conflict, readability wins.
- **Text is the interface.** Show state with a character first, then color: `>` active, `[+]` unsaved, `#` before headings, `λ` prompt, `_` cursor, `[x]` checked. Color only reinforces.
- **Flat and square.** No shadows, gradients, rounded corners (`radius-0` everywhere), blur, glow, transparency or icons. Surfaces are flat fills separated by `stroke-1` lines in `line`.
- **Still.** Nothing moves except the text cursor blink (`cursor-blink-ms`). No easing, transitions, fades or spinners. State changes are instant.
- **Accent is rare.** Keep `accent` under 5% of the pixels on a screen.

## Content and voice

- Feedback is text, written to the command line or status line, never a toast: `saved`, `built in 6 ms`, `E486: Pattern not found: foo`.
- Diagnostics read like compiler output: lowercase, kind first, flag in brackets, `file:line` as a link.
  - `error: content/posts/a.md:12: duplicate key 'thumbnail'`
  - `warning: this series is still being written [-Wunder-construction]`
  - `note: the heuristic must never overestimate.`
- Engine errors read like the Quake host log: `Host_Error: couldn't load page: no such file`.
- The boot line states real counts in `muted`: `loaded 4 posts, 1 series, 4 tags`. Every number shown must be true. No invented stats, no false badges ("800x600", "HTML 4.01").
- No emoji, no exclamation marks, no marketing tone.

## Color

One dark theme, a warm graphite with a red accent. There is no light theme.

- **Surfaces, darkest to lightest:** `desk` (behind every window) → `code_bg` (code, console, command line, inputs) → `editor` (content pane) → `chrome` (menu bar, side panels, status line, popups) → `raised` (hover, buttons, inline code, zebra rows, callouts) → `bar` (title bars, table headers, tab strip) → `line` (borders, separators, selected row).
- **Text:** body and titles are always `text`. Use `muted` only for short labels (dates, counts, hints, disabled), never for paragraphs. Never dim text to soften it.
- **Accent:** `accent` marks the active item, heading markers, the `λ` prompt, the cursor, INSERT mode and the words `error:` / `warning:`. Never use it as the fill of a panel, a button or a block of text; the block cursor cell is the one exception.
- **Links and folders** use `link` and an underline on hover, so they don't depend on hue alone next to `accent`.
- **Syntax** (`code_kw`, `code_ty`, `code_fn`, `code_str`, `code_num`, `code_cm`) appears only on `code_bg`, `editor` or `chrome`. Color only, never bold or italic.
- **Semantic roles reuse tokens:** error and warning = `accent` plus the word; note = `muted` border, `text` label, the word `note:`; success = `code_str` plus a word such as `ok` (no check mark); text selection = `line` behind `text`; focus = `accent` outline.
- **Pairs to avoid:** on `line` use only `text`, `code_text`, `link` or bright syntax colors (never `muted`, `accent`, `code_kw`, `code_cm`); no `code_cm` on `raised` or `bar`. Reverse video is `desk` on `accent` (6.7:1).

## Type

- One monospace family, `--font-mono` (JetBrains Mono, from Google Fonts on the web; ship it as a bitmap or SDF atlas in game builds). Ligatures off: `!=` stays `!=`.
- Regular and bold only. Bold for titles and the current mode name; italic only for emphasis in prose.
- Styles: `h1` / `h2` / `h3` for headings with their Markdown marker in `accent`; `body` for reading (max 72 characters a line); `ui` for labels, menus and inputs; `grid` for anything laid out in cells; `code` for code in prose; `small` for status line, panel titles and tags.
- Nothing readable goes below 14px; content text never below 16px. Left-align everything; center only short single lines; never justify. Code never wraps.

## Grid, spacing and lines

- The unit is one cell: the font's advance by `cell-line-height` × size (16px × 1.2 = 19.2px). Text-mode widgets size and place themselves in whole cells. Panels are measured in characters (sidebar ≈ 30 cells, reading pane 72).
- Spacing steps `s1`–`s8` (2, 4, 6, 8, 14, 16, 24, 40 px): `s3` list rows, `s5` bar and panel sides, `s6` boxes and tabs, `s7` between sections, `s8` reading padding.
- Borders: `stroke-1` solid `line`. Separators inside a pane: `stroke-1` dashed `line`, 3 px on, 3 px off.
- Accent edges mark state, never decoration: `stroke-2` `accent` on top of the active tab and under the current menu item; `stroke-3` on the left of a callout (`muted` note, `accent` warning, `link` info).
- Snap every line to whole physical pixels. Scale the UI by integers (1x, 2x, 3x); with fractional DPI, round lines and cells and let only text scale smoothly.

## States

| State | Surface | Text | Marker |
| --- | --- | --- | --- |
| default | as the component | `text` | — |
| hover | `raised` (items), `bar` (buttons) | `text` or `link` | underline on links and tree items |
| active / current | `raised` | `accent` | `>` prefix, `stroke-2` `accent` edge |
| pressed | `bar` | `text` | label 1 px down |
| focused | unchanged | unchanged | `stroke-2` `accent` outline, 2 px offset (`stroke-1` inside dense editors) |
| selected (list) | `line` | `text` | — |
| disabled | unchanged | `muted` | no hover |
| unsaved | unchanged | unchanged | `[+]` in `accent` |
| error | unchanged | `accent` kind word | `error:` prefix |

Focus is always visible when the keyboard moves it.

## Motion

Only the cursor blinks: a `cursor-blink-ms` (1.06 s) cycle, half on, half off, hard step, first blink after 0.5 s, restarting on every move. Honor "reduce motion" by turning the blink off. The console opens and closes with the backtick or `~` key, over the top of the screen, with no slide. Show work as text updated in place (`loading 3/12`), never a spinner.

## Iconography

There are no icons and no icon fonts. Use characters: `▾` / `▸` to expand, `>` active, `[+]` dirty, `[x]` / `[ ]` checkbox, `(*)` / `( )` radio, `◂` / `▸` number steppers, `~` past the end of a buffer, `λ` prompt, `_` cursor, `x` to close a panel that really closes. Decorative characters (`#` markers, `λ`, `~`, the cursor) are hidden from screen readers.

## Layout of a window

Menu bar on `chrome` (app name in bold `text` followed by `_` in `accent`) → tab strip on `bar` → content (`editor` for reading, `code_bg` for editing or console) with a side panel on `chrome` → status line on `chrome` in `small` `muted`, mode name first, at least 9 cells wide → command line on `code_bg` starting with the `λ` prompt. Below about 900px the side panel moves under the content.

## Input

Keyboard first: everything the mouse can do, the keyboard can too. Editors use vim keys (`hjkl`, modes, `:` commands, `/` search); plain apps keep `Tab`, `Enter`, `Esc` and arrows. `Tab` from a vim-style widget in NORMAL mode leaves the widget. Errors open a quickfix-style panel with `file:line` links and the last good state stays on screen.

## Keyboard map

One focused panel at a time; its title bar is `line`. Keys below act on the focused panel. `Space` held opens WhichKey with the keys for that panel.

| Where | Keys |
| --- | --- |
| Everywhere | `Ctrl+h/j/k/l` move focus between panels by position · `Ctrl-w w` next panel · `Space` keys (WhichKey) · `Space 1`–`9` jump to a numbered panel · `:` command · `~` console · `Esc` back to Normal |
| Lists, trees, inspector | `j`/`k` row · `gg`/`G` first/last · `/` filter, `n`/`N` next/prev match · `Ctrl-d`/`Ctrl-u` half page |
| Trees | `l` open/expand · `h` collapse or parent · `-` parent folder · `za` toggle · `zM`/`zR` collapse/expand all |
| Values | `h`/`l` step · `H`/`L` step ×10 · `Ctrl-a`/`Ctrl-x` +1/−1 · counts (`5l`) · `0`/`$` min/max · `Enter` type a value · `u` reset · `.` repeat on another entity · `yy`/`p` copy/paste · `gd` source |
| Toggles | `x` or `Enter` flip a checkbox · `h`/`l` choose a radio option |
| Tabs | `gt`/`gT` next/previous · `3gt` or `Alt-3` · `Ctrl-6` last tab |
| Popups | `Ctrl-n`/`Ctrl-p` move · `Ctrl-y` accept · `Ctrl-e` close |
| Quickfix | `]q`/`[q` next/previous · `Enter` jump · `Ctrl-o` back |
| Game view | `hjkl` pan · `i` fly mode (mouse and WASD drive the camera, status reads `FLY`) · `Esc` back · `f` frame the selection |
| Console | `~` toggles it and returns focus to the panel you came from · `Ctrl-p`/`Ctrl-n` history |

- **Show keys where they act.** Buttons show their key after the label; panels can show their jump number before their name; the status line keeps three or four hints for the focused panel. Everything else lives in WhichKey, never in long hint lines.
- **The value under the cursor** shows in reverse (`desk` on `accent`) so it is clear `h`/`l` act on it.
- **No destructive single keys.** Quitting is `:q`. Removing something (`dd`) is undoable with `u` and says so on the command line (`removed jam-2026 · u undo`) instead of asking for confirmation.

## C++ implementation

- Keep every token in one theme struct (`ui::Palette` plus spacing, sizes and stroke widths) that widgets read; a widget never hardcodes a color or pixel size.
- Token hex values are sRGB. For an sRGB render target convert to linear before the shader; for a plain UNORM target pass them as they are. Check: `text` on `editor` must screenshot as `#E6E1D6`.
- One font atlas (regular and bold), no shaper ligatures, pixel-aligned baselines and cells. Every metric derives from the cell.
- Generate the embedded Neovim colorscheme from the same palette.

## Don'ts

Rounded corners, shadows, glows, gradients, blur; icons; animations other than the cursor blink; pure white or pure black text; red behind text blocks, panels or buttons; pixel fonts or a second family; centered or justified paragraphs; false labels; imitating a real product's name, logo or look.
