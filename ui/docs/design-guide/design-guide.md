# UI design guide: the frame_time look for a C++ game engine UI library

This guide describes the visual language of the frame_time blog and its local vim
editor, written down so a C++ UI library for game engines (editor tools, debug
overlays, in-game consoles, menus) can reproduce it. Every value here comes from
the site's `static/style.css` and the editor page (`src/editor_page.cpp`). Where
the library needs something the site never had (sliders, checkboxes, success
states), the guide marks it as an **extension**.

---

## 1. The idea

The UI looks like a developer tool from the 90s and 2000s: an old IDE or vim in a
terminal, plus the Quake console. It is not a copy of any real product. It is built
from text, a character grid, 1 px lines and flat fills.

Four rules decide everything else:

- **Readability wins over theme.** The theme lives in the frame and the details:
  bars, markers, prompts, cursors. It never makes text harder to read. When the
  look and readability conflict, readability wins.
- **Text is the interface.** State is shown with characters before color: `>` for
  the active item, `[+]` for unsaved, `#` before headings, `λ` as the prompt, `_` as
  the cursor, `[x]` for checked. Color reinforces the characters and never replaces
  them.
- **Flat and square.** No shadows, gradients, rounded corners, blur, glow,
  transparency effects or icons. Surfaces are flat fills separated by 1 px lines.
- **Still.** Nothing moves except the text cursor blinking. No easing, no
  transitions, no fades. State changes are instant.

The red accent is used sparingly. On a typical screen, under 5% of the pixels
should be accent.

---

## 2. Color palette

A warm graphite (not the blue-gray of modern editors) with red accents. There is
one theme, dark. There is no light theme.

### 2.1 Surfaces (backgrounds), darkest to lightest

| Token     | Hex       | sRGB 0–1            | Linear 0–1             | Role |
|-----------|-----------|---------------------|------------------------|------|
| `desk`    | `#121110` | 0.071, 0.067, 0.063 | 0.0060, 0.0056, 0.0052 | Behind every window: the desktop or the game frame behind the UI |
| `code_bg` | `#141311` | 0.078, 0.075, 0.067 | 0.0070, 0.0065, 0.0056 | Code blocks, console output, command line, text input fields |
| `editor`  | `#1B1A18` | 0.106, 0.102, 0.094 | 0.0110, 0.0103, 0.0091 | Main content area of a window (reading or working pane) |
| `chrome`  | `#262421` | 0.149, 0.141, 0.129 | 0.0194, 0.0176, 0.0152 | Window frame: menu bar, side panels, status bar, popup menus |
| `raised`  | `#2E2B27` | 0.180, 0.169, 0.153 | 0.0273, 0.0242, 0.0203 | Inline code, zebra rows, hover, callout boxes, buttons |
| `bar`     | `#33302B` | 0.200, 0.188, 0.169 | 0.0331, 0.0296, 0.0242 | Panel title bars, table headers |
| `line`    | `#45413A` | 0.271, 0.255, 0.227 | 0.0595, 0.0529, 0.0423 | 1 px borders and separators; the selected item in a list, the current menu item and tab |

### 2.2 Foregrounds (text and marks)

| Token       | Hex       | sRGB 0–1            | Linear 0–1             | Role |
|-------------|-----------|---------------------|------------------------|------|
| `text`      | `#E6E1D6` | 0.902, 0.882, 0.839 | 0.7913, 0.7529, 0.6724 | Body text, titles, labels. The brightest color in the UI; there is no pure white |
| `muted`     | `#A9A294` | 0.663, 0.635, 0.580 | 0.3968, 0.3613, 0.2961 | Short metadata only: dates, counts, status bar text, hints, disabled labels |
| `accent`    | `#FF6A61` | 1.000, 0.416, 0.380 | 1.0000, 0.1441, 0.1195 | Active item, heading markers, prompt, cursor, "Ready", INSERT mode, errors and warnings |
| `link`      | `#F4978A` | 0.957, 0.592, 0.541 | 0.9047, 0.3095, 0.2542 | Links and folders; VISUAL mode; secondary emphasis |
| `code_text` | `#DDD8CD` | 0.867, 0.847, 0.804 | 0.7231, 0.6867, 0.6105 | Plain text inside code blocks and the console |

### 2.3 Syntax colors

These are the roles of the GitHub Dark theme, shifted to fit this palette. They are
used only on `code_bg`, `editor` or `chrome`.

| Token      | Hex       | Used for |
|------------|-----------|----------|
| `code_kw`  | `#FF7B72` | keywords, preprocessor |
| `code_ty`  | `#E8B04F` | types; also emphasis in Markdown |
| `code_fn`  | `#D2A8FF` | function names |
| `code_str` | `#A5D6FF` | strings |
| `code_num` | `#79C0FF` | numbers, math |
| `code_cm`  | `#968F83` | comments (only on `code_bg`, `editor`, `chrome`; see 2.5) |

Syntax highlighting is color only: no bold or italic. Every glyph keeps the same
width, so the grid stays intact.

### 2.4 Semantic roles (extension)

The site only needed `accent` for errors and warnings. A UI library also needs
info and success states. They reuse existing tokens so the palette doesn't grow:

| Role             | Token                               | Always paired with |
|------------------|-------------------------------------|--------------------|
| error            | `accent`                            | the word `error:` |
| warning          | `accent`                            | the word `warning:` |
| note / info      | `muted` (box border), `text` (label) | the word `note:` |
| success          | `code_str`                          | a word such as `ok` or `done` (no check-mark glyph) |
| selection (text) | `line` background, `text` foreground | — |
| focus            | `accent` outline                    | — |

Errors and warnings share a color because the word in front of them already tells
them apart, as in compiler output. Never show a state with color alone.

### 2.5 Contrast

The minimum is WCAG AA, 4.5:1 for text. The table gives the ratio of each
foreground on each surface.

| fg \ bg                         | desk | code_bg | editor | chrome | raised | bar  | line |
|---------------------------------|-----:|--------:|-------:|-------:|-------:|-----:|-----:|
| `text`                          | 14.5 | 14.2    | 13.3   | 11.9   | 10.8   | 10.1 | 7.8  |
| `code_text`                     | 13.3 | 13.1    | 12.2   | 10.9   | 9.9    | 9.2  | 7.1  |
| `link`                          | 8.7  | 8.5     | 8.0    | 7.1    | 6.5    | 6.0  | 4.7  |
| `muted`                         | 7.4  | 7.3     | 6.9    | 6.1    | 5.6    | 5.2  | 4.0  |
| `accent`                        | 6.7  | 6.6     | 6.2    | 5.5    | 5.0    | 4.7  | 3.6  |
| `code_kw`                       | 7.5  | 7.4     | 6.9    | 6.1    | 5.6    | 5.2  | 4.0  |
| `code_ty` / `code_fn` / `code_num` | 9.7 | 9.5  | 8.9    | 7.9    | 7.2    | 6.7  | 5.2  |
| `code_str`                      | 12.3 | 12.1    | 11.3   | 10.1   | 9.2    | 8.5  | 6.6  |
| `code_cm`                       | 5.9  | 5.8     | 5.4    | 4.8    | 4.4    | 4.1  | 3.2  |

Combinations to avoid:

- On `line` (the selected-row color), use only `text`, `code_text`, `link` or the
  bright syntax colors. Never put `muted`, `accent`, `code_kw` or `code_cm` on it.
- Don't put `code_cm` on `raised` or `bar`.
- `accent` on `bar` (4.7) is the tightest pair that is allowed.

For reverse video (the block cursor, an inverted badge), use `desk` on `accent`,
which gives 6.7:1.

### 2.6 Color rules

- Red is only an accent. Never use it as the background of a text block, a panel
  or a button. The block cursor is the one exception: a single filled cell.
- Titles are `text`. Only the marker in front of a title (`#`, `##`, `>`) gets `accent`.
- `muted` is for short labels. Never use it for paragraphs.
- Do not dim text to "soften" it. Body text is always `text`.
- All colors come from the token set. No hardcoded colors in widgets.

---

## 3. Typography

### 3.1 One monospace family

Everything uses one monospace family: text, titles, labels, code and numbers. The
UI is a character grid, and a proportional font breaks it.

- **Game builds:** ship one open-licensed monospace font, such as JetBrains Mono,
  DejaVu Sans Mono or Cascadia Mono (check each license), as a bitmap or SDF atlas.
  Don't depend on system fonts.
- **Fallback stack (web and tools):** `ui-monospace, "SF Mono", "Cascadia Mono",
  "JetBrains Mono", Consolas, "DejaVu Sans Mono", "Liberation Mono", monospace`.
- **Ligatures off.** `!=` must render as `!=`, not `≠`. The screen shows the
  characters the text contains.
- **Weights:** regular and bold only. Bold is for titles and the current mode name.
  Italic is only for emphasis in prose.
- Pixel or "retro" fonts are only for small decorative elements, such as an 88x31
  badge or a fake hit counter. Never use them for text, labels, titles or code.

### 3.2 Sizes

Sizes are in logical pixels at 1x scale (section 4.4).

| Use                                     | Size                              | Line height |
|-----------------------------------------|-----------------------------------|-------------|
| Body text, long reading                 | 17 px (16 px on small screens)    | 1.6–1.7 |
| UI labels, menus, panels, inputs        | 16 px                             | 1.5 |
| Small chrome: status bar, panel titles, tags | 14 px                        | 1.5 |
| Text editor / console / grid cells      | 16 px                             | 1.2 (one terminal cell) |
| Headings h1 / h2 / h3                   | 1.6 / 1.3 / 1.1 × body            | 1.25–1.3 |
| Code inside prose                       | 0.95 × body, never below 14 px    | 1.45–1.5 |
| ASCII diagrams                          | same as code                      | 1.2 (vertical lines join up) |

Nothing that is meant to be read goes below 14 px. Content text never goes below 16 px.

### 3.3 Text layout

- Align text left. Never justify it, and center only short single lines.
- Reading columns are at most 72 characters wide. Code and tables can go to 84
  characters and scroll horizontally beyond that. Code never wraps.
- Leave more space above a heading than below it, so the heading groups with its section.

### 3.4 Heading markers

Headings show their Markdown marker in `accent`, followed by the title in `text`:

```
# Window title
## Section
### Subsection
```

Screen readers and accessibility labels skip the marker.

---

## 4. Grid, spacing and lines

### 4.1 The cell

The basic unit is one character cell of the monospace font: its advance width by
its line height (16 px × 1.2 = 19.2 px at 1x). Text-mode widgets such as the
editor, console, lists, tree and status bar size and place themselves in whole
cells. This is what makes the UI read as a terminal.

Panels are measured in characters. The site's sidebar is 18 rem at a 16 px root
(≈ 30 cells), and reading panes are 72 characters wide.

### 4.2 Spacing scale

These come from the site's paddings, rounded to logical pixels:

| Token | px | Typical uses |
|-------|---:|--------------|
| `s1`  | 2  | gap between progress segments |
| `s2`  | 4  | gap between badges, tight icon-free gaps |
| `s3`  | 6  | list item padding, popup row padding (0.6 ch) |
| `s4`  | 8  | inline gaps |
| `s5`  | 14 | horizontal padding of bars and panels (0.9 rem) |
| `s6`  | 16 | box padding, minimum screen margin |
| `s7`  | 24 | gap between sections |
| `s8`  | 40 | editor content padding (2.5 rem) |

### 4.3 Lines

- **Borders:** 1 px `line`, solid. They separate panes, frame windows and box tables.
- **Separators:** 1 px `line`, dashed. They divide content inside a pane: list rows,
  front matter blocks, footnotes. Use a 3 px on, 3 px off pattern.
- **Accent edges mark state, never decoration:** 3 px on the left of a callout box:
  `muted` for a note, `accent` for a warning, `link` for a series or info box. The
  menu bar and the tab strip have no accent edges: their current item is drawn like a
  selected popup row (see 5).

Snap every line to whole physical pixels. A 1 px line that falls on a half pixel
turns into a blurry 2 px gray line and ruins the look.

### 4.4 Scaling

Scale the whole UI by integer factors (1x, 2x, 3x) when you can. With a fractional
DPI scale, round sizes to whole physical pixels for lines and cells, and let text be
the only thing that scales smoothly. Zooming to 200% must not cut text or break the
layout.

---

## 5. Anatomy of a window

The site and the editor share one window layout:

```
┌──────────────────────────────────────────────────────────────────┐
│ frame_time_ Home Series Tags About RSS                 [tagline] │  ← menu bar (chrome), one cell tall
├─────────────────┬────────────────────────────────────────────────┤
│ Explorer        │ 1 posts/astar.md 2 about.md                    │  ← tab strip (chrome); active tab on line
│ ▾ posts/        ├────────────────────────────────────────────────┤
│   > astar.md    │   3 │ ---                                      │
│ ▾ game-engine/  │   2 │ title: A* pathfinding                    │  ← editor (editor / code_bg)
│   01-intro.md   │ 4   │ tags: [c++, algorithms]█                 │    gutter numbers muted, current line text
│ about.md        │   1 │ ---                                      │
│ Tags            │ ~   │                                          │  ← "~" past end of buffer (muted)
│ c++           4 │ ~   │                                          │
├─────────────────┴────────────────────────────────────────────────┤
│ NORMAL │ content/posts/astar.md [+] │ markdown │ 4:24 │ 3% │ 834w │  ← status line (chrome, 14 px, muted)
│ λ saved, built in 6 ms                                           │  ← command line (code_bg), Quake prompt
└──────────────────────────────────────────────────────────────────┘
```

- **Menu bar:** drawn like a PopupMenu laid on its side. One grid cell tall (1 px of
  padding above and below the row), `chrome` background with a 1 px `line` bottom
  border and `s2` side padding. The app name is bold `text` followed by a `_` in
  `accent`, then `s4` of space. Items sit side by side with `s3` side padding and no
  gaps. Each item's key letter is `accent`, like a matched letter in a popup, and
  `Alt` plus that letter opens it. The current item is `text` on `line`, like the
  selected popup row, with its key letter in `text` and underlined; hovering gives
  `raised`. The context label sits at the right in brackets, in `muted`, like a popup
  row's kind: `[sandbox · vulkan · debug]`. No accent underlines or second row.
- **Side panel (explorer):** `chrome` background with a 1 px `line` border on the
  side facing the content. It holds stacked sections, each with a title bar (see 6.2).
- **Tab strip:** drawn like the menu bar: one cell tall on `chrome` with a 1 px
  `line` bottom border, tabs side by side with `s3` side padding and no gaps. Each tab
  starts with its number in `accent` (`1gt`…`9gt` or `Alt` plus the number jumps
  there). The selected tab is `text` on `line` with its number underlined in `text`
  and its `[+]` in `text`; hovering gives `raised`. Unsaved files show `[+]` in
  `accent` after the name. Long names end in an ellipsis. No close icons, top accent
  edges or a fill that joins the content.
- **Context panel (inspector):** the right side panel; see 6.14.
- **Content area:** `editor` for reading and `code_bg` for editing or console text.
  Generous padding (`s8`) for reading, tight padding (`s5`) for editing.
- **Status line:** `chrome` background with a 1 px `line` top border, in 14 px
  `muted`. Cells are separated by 1 px `line` vertical rules. One cell may stretch,
  usually the file name in `text`. States in `accent` are `Ready`, `[build failed]`
  and `[saving]`.
- **Command line:** `code_bg`, starting with the Quake prompt `λ` in `accent`. It
  shows the last message, the mode (`-- INSERT --` in bold `text`, with no prompt before it) or the command
  being typed followed by a `_` cursor in `accent`. Errors are in `accent`; a key
  sequence still being typed appears on the right in `muted`.
- **Narrow screens:** below about 56 rem (≈ 900 px), the side panel moves under the
  content instead of squeezing it.

---

## 6. Components

### 6.1 Text cursor

| Mode                          | Shape                                  | Color |
|-------------------------------|----------------------------------------|-------|
| NORMAL / VISUAL (navigation)  | block: 1 cell wide, full line height   | `accent` fill, the character under it drawn in `desk` (reverse video) |
| INSERT (typing)               | bar: 1–2 px wide, full line height     | `accent` |
| Unfocused                     | hollow block, 1 px `accent` outline    | the character in `code_text` |

- **Blink:** a 1.06 s cycle, on for half and off for half, with a hard step and no
  fade. The first blink comes after 0.5 s. Each cursor move restarts the cycle, so a
  moving cursor is always visible. This is the only animation in the whole UI.
- **Wide characters:** the block covers a glyph's real width, so CJK and emoji take 2 cells.
- **Prompt cursor:** the static `_` after the command line or console prompt is the
  same `accent`.

### 6.2 Panels and panel titles

- **Title bar:** `bar` background, 14 px bold `muted`, padding `s1`–`s5`, no icons
  and no close glyph unless the panel can really be closed. If it can, use a plain
  `x` in `muted` that turns `text` on hover.
- Vim-style panels (help, quickfix) take their buffer name in brackets: `[help]`,
  `[Quickfix List]`.
- A panel inside content, such as a table of contents or the series box, uses
  `chrome` with a 1 px `line` border.

### 6.3 Tree view (explorer)

Three columns per row: marker (2 cells), name, meta (right-aligned).

```
▾ scenes/
│ > level_01.scene        ← active: raised row, marker + name accent, bold
│   menu.scene
▾ scripts/                ← folders: link color, trailing "/"
│   player.lua       [+]  ← meta: small muted; [+] dirty in accent
│   camera.lua            ← cursor row: line background, everything text
▸ shaders/             6
```

- The marker column is 2 cells wide so names line up whether a row has a marker or
  not: `▾` open, `▸` closed, `>` active, blank for a plain file. Markers are text,
  not icons; `>` is hidden from accessibility labels.
- Each nested level indents 2 cells, with a 1 px `line` guide down the left of its
  children.
- Folders are `link` with a trailing `/`; files are `text`. Hover gives a `raised`
  row with the name in `link`, underlined.
- The **active** row is `raised`, its marker and name `accent` and bold. The
  **cursor** row (keyboard position) is `line` with everything in `text`, since
  nothing in `accent` or `muted` reads on `line`.
- Meta sits right-aligned in 14 px `muted`: counts like `24` (no parentheses), a
  scene name, or `[+]` in `accent` for unsaved. Long names end in an ellipsis;
  meta never wraps.
- The file explorer (`kr::ui::FileTree`) is drawn with this widget.

### 6.4 Lists and popup menus (completion, dropdowns, context menus)

```
┌────────────────────────────────────────┐
│ img/astar-cover.png             [path] │  ← selected: line bg, text fg
│ img/astar-thumb.png             [path] │
│ note                            [snip] │
└────────────────────────────────────────┘
```

- The popup is `chrome` with a 1 px `line` border, no shadow, at least 24 characters
  and at most 60 characters wide, and at most 10 rows. A scrollbar appears only when
  there are more than 10 items.
- Rows have `s3` horizontal padding and the cell line height (1.2). The label is on
  the left. Characters matched by the filter are in `accent`. The source or kind goes
  on the right in brackets, in `muted`: `[path]`, `[fm]`, `[buf]`.
- The selected row has a `line` background and `text`.
- It opens under the anchor text and flips above it when there is no room below. It
  never covers the line being typed.
- Keys:
  - `Tab` / `Shift+Tab` and `Up` / `Down` move the selection;
  - `Enter` accepts the selected row and `Ctrl+Y` accepts the first;
  - `Ctrl+E` or `Esc` closes.

### 6.5 Buttons and inputs

- **Button:** `raised` background, 1 px `line` border, `text` label, padding
  1 px × `s4`, square corners. Hover gives `bar`. Pressed is also `bar`, with the
  label moved 1 px down; no inset shadow. A focused button gets a 1 px `accent`
  outline. A disabled button keeps the `raised` background with a `muted` label and
  does not react to hover.
- **Text button** in a toolbar or menu: plain `text` that gets a `raised` background on hover.
- **Text input:** `code_bg` background, 1 px `line` border and a bar cursor. A focused
  input turns its border `accent`. Placeholder text is `muted`.
- **Command / console input:** no border. It starts with the `λ` prompt and ends with
  the `_` cursor.

### 6.6 Toggles, choices and values (extension)

These are text-mode conventions that fit the grid:

| Widget                  | Look                          | Notes |
|-------------------------|-------------------------------|-------|
| Checkbox                | `[x] Label` / `[ ] Label`     | the `x` in `accent`, the brackets in `muted` |
| Radio                   | `(*) Option` / `( ) Option`   | same coloring |
| Slider                  | `[======\|-----] 0.55`        | filled part in `muted`, handle `\|` in `accent`, rest in `line`, value in `text` |
| Progress (determinate)  | a row of segments with a 4 px gap, as the series track on the site | done ones filled `muted`, the current one filled `accent`, the rest hollow with a 1 px `muted` border |
| Progress (open-ended)   | the same row plus a short dashed segment at the end | "more to come"; never a spinner |
| Number field            | `◂ 60 ▸` or a plain input     | arrows are text in `muted` and turn `text` on hover |

There are no spinners and no animated progress. Show the work as text instead
(`loading 3/12`) and update it in place.

### 6.7 Tables

- Tables have a 1 px `line` border on every cell and cell padding of 0.4 × 0.75 em.
- The header row is bold on `bar`. Body rows alternate with `raised` zebra stripes.
- Text is left-aligned, and numbers are right-aligned with tabular figures.

### 6.8 Code and console output

- **Code blocks** are `code_bg` with a 1 px `line` border. The language label sits in
  a tab in the top-left corner: `bar` background with a 1 px `line` border on the
  right and bottom, in 14 px `muted`.
- Code scrolls horizontally and never wraps.
- **Inline code** uses a `raised` background with 0.1 × 0.35 em padding. Inside a
  `raised` box it uses `editor` instead.
- **Console log (Quake):** `code_bg`, with lines in `code_text` or `muted`. Input
  lines start with `λ` in `accent`. Engine errors read like the Quake host log:
  `Host_Error: couldn't load page: no such file`.
- **Boot line:** one line of real counts at startup, in `muted`:
  `loaded 4 posts, 1 series, 4 tags`. Every number in it must be true.

### 6.9 Diagnostics and callouts

Diagnostics are written like compiler output: lowercase, monospace, with the kind
first. In a list (quickfix, build errors, console) each one is a row of three
columns: kind (9 cells, so messages line up), location and message, flag.

```
error:   grid_overlay.frag:19:16 'uv' undeclared identifier      ← cursor row: line bg
         19 │   vec2 g = fract(uv * 8.0);                         ← excerpt on code_bg
            │                  ^~                                 ← caret in accent
- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ← 1 px dashed line
warning: rock_n.png has no mipmaps                     [-Wassets]
note:    player.lua:11 get("animator") may return nil     [-Wnil]
ok       player.lua reloaded in 3 ms
──────────────────────────────────────────────────────────────────
1 error · 1 warning · 1 note                   Enter jump · ]q next
```

- The kind word is `accent` for `error:` and `warning:`, `text` for `note:`, and
  success is `ok` or `done` in `code_str`. Never color alone.
- The location `file:line[:col]` is a `link` that jumps there; the message is
  `code_text`; the flag in brackets is right-aligned `muted` and never wraps.
- Rows are split by 1 px dashed `line`. The selected (cursor) row is `line`, with
  its kind and flag in `text`.
- The optional source excerpt runs under the message on `code_bg`: line number and
  `│` in `muted`, code in `code_text`, a `^~` caret in `accent` under the column. It
  scrolls sideways and never wraps.
- A summary under the rows gives counts in `muted` (`1 error · 1 warning`) and the
  keys on the right.
- **Callout box** (a single message inside prose or a panel): `raised` background,
  a 3 px left border (`muted` for a note, `accent` for a warning, `link` for info),
  padding 0.75 × 1.1 em.

### 6.10 Mode indicator (vim)

The mode name sits in the first cell of the status line, in bold, at least 9
characters wide so the layout doesn't shift when it changes:

| Mode           | Color    | Command-line message |
|----------------|----------|----------------------|
| NORMAL         | `muted`  | — |
| INSERT         | `accent` | `-- INSERT --` |
| VISUAL / V-LINE | `link`  | `-- VISUAL --` / `-- VISUAL LINE --` |
| COMMAND        | `text`   | the command, as typed |

### 6.11 Gutter and buffer end

- Line numbers are `number` + `relativenumber`: the current line shows its absolute
  number, left-aligned in `text`, and the others show their distance to it,
  right-aligned in `muted`.
- The gutter is `max(3, digits) + 1` cells wide.
- Lines past the end of the buffer start with `~` in `muted`. A file's final newline
  ends the last line and does not start a new one.

### 6.12 Scrollbars

- The thumb is `line` on a track that matches its surface (`desk`, `code_bg` or
  `chrome`), with no arrows and no rounding.
- When content scrolls under a cursor, keep the cursor 4 lines from either edge
  (`scrolloff = 4`). Half-page jumps move the view and the cursor together, so the
  cursor stays on the same screen row.

### 6.13 Decoration (optional)

- 88x31 badges go only outside the main window, in a single row. Each one must say
  something true about the product.
- A fake visitor counter or a webring line can sit at the bottom as a console line:
  `λ visitors 004217`.
- The app's own badge is animated: its name typed out like a console command, next
  to a small frame-time graph.

### 6.14 Context panel (inspector)

```
┌ player                         [follows selection] ┐  ← head on `bar`: title bold,
│ Inspector · level_01 › player · #12                │    crumbs 14 px `muted`, links `link`
│ / filter fields                                    │  ← TextInput, `/` jumps here
│ ▾ ## Transform                              engine │  ← group: source link at the right
│ * pos x                          ◂▸     2.75     m │  ← cursor row: `line`, all `text`
│       y                                 0.00     m │  ← vectors: one row per axis
│       z                                -1.20     m │
│ ▾ ## Player                           player.lua:7 │
│ * speed              [=======|----]     5.00   m/s │  ← `*` in `accent`: changed, not applied
│   vel                { x = 1.2, y = 0 }       live │  ← live values: `live` in `code_str`
├────────────────────────────────────────────────────┤
│ λ player.transform.pos.x = 2.75 -- was 2.40        │  ← `code_bg`, 14 px: the command
│ 2 changes  Apply :w  Revert u                      │  ← dashed top edge, count in `accent`
│ j k move · Enter edit · h l step · / filter · p pin│  ← keys 14 px `muted`, keys in `text`
└────────────────────────────────────────────────────┘
```

- **It follows the selection.** The head names what is shown and the path to it as
  links. `[follows selection]` turns into `[pinned]` when `p` pins it.
- **Filter first.** `/` jumps to the filter; typing narrows the rows across all
  groups and opens the groups that still match.
- **Groups know their source.** Each `##` group header links to where its fields are
  defined (`player.lua:7`, or `engine` for built-in ones); `gd` on a row goes there.
  Folded groups show how many fields they hold.
- **Rows are five columns:** a marker (`*` in `accent` when changed but not applied),
  the name in `muted`, the control (slider bar or steppers), the number in its own
  right-aligned column with tabular figures and two decimals so every number in the
  panel lines up on the decimal point, and the unit or type in 14 px `muted` (`m`,
  `deg`, `m/s`, `bool`). Vector fields take one row per axis: the field name on the
  first row only, then the axis letter (`pos x`, `y`, `z`), so axes line up under each
  other. Checkboxes and live structs span the control and number columns. Live runtime
  values read `live` in `code_str` and can't be edited.
- **The cursor row** is `line` with everything in `text`, its value in reverse (`desk`
  on `accent`). Only the cursor row shows the `◂ ▸` steppers; they sit in the control
  column, so the number never moves. `Enter` edits it, `h`/`l` steps a number or
  slider, `u` resets it.
- **Show the command:** under the rows, the expression for the cursor row as a
  console line. `yy` copies the field path.
- **Changes wait to be applied:** the change bar counts unapplied edits in `accent`,
  with Apply (`:w`) and Revert (`u`). Hot reload applies on save.
- **Keys are always shown** at the bottom in 14 px `muted`, keys in `text`.
- Don't apply edits on every keystroke, hide where a value comes from, use icons for
  types, or show more than one selection.

---

## 7. Interaction states

| State              | Surface                              | Text                     | Marker |
|--------------------|--------------------------------------|--------------------------|--------|
| default            | as the component                     | `text`                   | — |
| hover              | `raised` (items) / `bar` (buttons)   | `text` or `link`         | underline on links and tree items |
| active / current   | `raised`                             | `accent`                 | `>` prefix |
| current menu item / tab | `line`                          | `text`                   | key letter or number underlined |
| pressed            | `bar`                                | `text`                   | label 1 px down |
| focused (keyboard) | unchanged                            | unchanged                | 2 px `accent` outline, 2 px offset (1 px inside dense editors) |
| selected (list)    | `line`                               | `text`                   | — |
| selected (text)    | `line` behind the glyphs             | `text`                   | — |
| disabled           | unchanged                            | `muted`                  | no hover |
| unsaved / dirty    | unchanged                            | unchanged                | `[+]` in `accent` |
| error              | unchanged                            | `accent` for the kind word | `error:` prefix |

Focus must always be visible when the keyboard moves it, and the focus outline is
never removed.

---

## 8. Input and behavior

- **Keyboard first.** Everything the mouse can do, the keyboard can too. Editors use
  vim keys: `hjkl`, modes, `:` commands, `/` search. Plain apps keep standard keys
  (`Tab`, `Enter`, `Esc`, arrows).
- **Never trap focus.** `Tab` from a vim-style widget in NORMAL mode leaves the widget.
- **Console toggle:** the backtick or `~` key opens and closes the console, as in
  Quake. It opens over the top of the screen with no slide animation.
- **Feedback is text.** Write the result to the command line or status line: `saved`,
  `built in 6 ms`, `E486: Pattern not found: foo`. Don't use toasts.
- **Report errors in place.** A build or validation error opens a quickfix-style
  panel with `file:line` links. The last good state stays on screen.

### 8.1 Keyboard map

One focused panel at a time; its title bar is `line`. Keys below act on the focused
panel. `Space` held opens WhichKey with the keys for that panel.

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

- **Show keys where they act.** Buttons show their key after the label; panels can show
  their jump number before their name; the status line keeps three or four hints for
  the focused panel. Everything else lives in WhichKey, never in long hint lines.
- **The value under the cursor** shows in reverse (`desk` on `accent`) so it is clear
  `h`/`l` act on it.
- **No destructive single keys.** Quitting is `:q`. Removing something (`dd`) is
  undoable with `u` and says so on the command line (`removed jam-2026 · u undo`)
  instead of asking for confirmation.

---

## 9. Accessibility

- Text contrast is at least 4.5:1 (section 2.5).
- State never depends on color alone; it also has a character (`>`, `[+]`, `[x]`,
  `error:`). `accent` and `link` are both reddish and hard to tell apart for some
  color-blind users, so links also get an underline and active items a `>`.
- Decorative characters (`#` markers, `λ` prompts, `~` lines, the cursor) are hidden
  from screen readers and accessibility labels.
- Respect a "reduce motion" setting by turning the cursor blink off.
- Integer UI scaling up to 3x, and 200% zoom in web builds, must leave all text readable.

---

## 10. Don'ts

- Rounded corners, drop shadows, glows, gradients, blur, glassmorphism.
- Icons and icon fonts. Use text or a character instead.
- Animations, transitions, fades, spinners, bouncing, marquees. The only exception
  is the cursor blink.
- Pure white (`#FFFFFF`) or pure black text.
- Red backgrounds behind text blocks, panels or buttons.
- Pixel fonts, Comic Sans or more than one font family for UI or body text.
- Centered or justified paragraphs.
- Badges or labels that state something false ("800x600", "HTML 4.01").
- Copying a real product's name, logo or look. The style is "old dev tool", not a
  clone of a specific one.

---

## 11. Notes for the C++ implementation

### 11.1 Tokens

Keep all colors in one place, as sRGB bytes, and convert once:

```cpp
#include <array>
#include <cmath>
#include <cstdint>

namespace ui {

struct Rgb8 { std::uint8_t r, g, b; };

// The frame_time palette. Hex values are sRGB.
struct Palette {
    Rgb8 desk      {0x12, 0x11, 0x10};
    Rgb8 code_bg   {0x14, 0x13, 0x11};
    Rgb8 editor    {0x1B, 0x1A, 0x18};
    Rgb8 chrome    {0x26, 0x24, 0x21};
    Rgb8 raised    {0x2E, 0x2B, 0x27};
    Rgb8 bar       {0x33, 0x30, 0x2B};
    Rgb8 line      {0x45, 0x41, 0x3A};
    Rgb8 text      {0xE6, 0xE1, 0xD6};
    Rgb8 muted     {0xA9, 0xA2, 0x94};
    Rgb8 accent    {0xFF, 0x6A, 0x61};
    Rgb8 link      {0xF4, 0x97, 0x8A};
    Rgb8 code_text {0xDD, 0xD8, 0xCD};
    Rgb8 code_kw   {0xFF, 0x7B, 0x72};
    Rgb8 code_ty   {0xE8, 0xB0, 0x4F};
    Rgb8 code_fn   {0xD2, 0xA8, 0xFF};
    Rgb8 code_str  {0xA5, 0xD6, 0xFF};
    Rgb8 code_num  {0x79, 0xC0, 0xFF};
    Rgb8 code_cm   {0x96, 0x8F, 0x83};
};

inline float srgb_to_linear(std::uint8_t c) {
    const float x = c / 255.0f;
    return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

} // namespace ui
```

### 11.2 Color space

The hex values are sRGB, and the look depends on them landing on screen exactly.

- **sRGB render target** (`GL_FRAMEBUFFER_SRGB`, `*_SRGB` swapchain formats): convert
  the tokens to linear before you pass them to shaders, and blend in linear.
- **Plain UNORM target:** pass the sRGB values as they are.
- **Check:** render a `text` swatch on `editor` and pick its color from a screenshot.
  It must read `#E6E1D6`.

UI blending is limited to text antialiasing. Nothing in the style uses alpha, so a
gamma mistake shows up only as thin or heavy text.

### 11.3 Text rendering

- One font atlas: regular and bold of the one monospace family, at the sizes in 3.2.
  Ligatures are off in the shaper (or don't use a shaper for UI text).
- Pixel-aligned baselines and cell positions. Smooth subpixel positioning breaks the grid look.
- Every metric from one constant. The cell size comes from the font's advance and the
  line height (1.2 × size for grid widgets). Gutters, cursors, popups and selections
  all use it.

### 11.4 Theme as data

Keep the tokens, spacing scale (4.2), font sizes (3.2) and line widths (1, 2, 3 px)
in one theme struct that widgets read from. A widget never hardcodes a color or a
pixel size. That makes the 2x and 3x scales and any future variant a data change.

### 11.5 Checklist before shipping a widget

- [ ] Colors come only from the theme; every text/background pair passes 2.5.
- [ ] Its state reads without color: there is a marker character.
- [ ] It has no animation, and the cursor blink restarts when the cursor moves.
- [ ] Lines are crisp at 1x, 2x and 3x, with no half pixels.
- [ ] It works from the keyboard alone, and focus is visible.
- [ ] Text is left-aligned, monospace, and no smaller than 14 px.
