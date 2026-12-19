# CodeBlock

Code on `code_bg` with a language tab, a relative-number gutter, syntax colors and the text cursor.

**Provide:** the code, its language, and for editor buffers the current line and cursor position.

**Use:** the language tab is `bar` with `stroke-1` `line` right and bottom edges, `small` `muted`. Gutter: `max(3, digits) + 1` cells; the current line shows its absolute number left-aligned in `text`, others their distance right-aligned in `muted`; past the end each line starts with `~` in `muted`. Syntax uses `code_kw`, `code_ty`, `code_fn`, `code_str`, `code_num`, `code_cm`, color only. Cursor: NORMAL/VISUAL a block (`accent` fill, glyph in `desk`), INSERT a 2 px `accent` bar, unfocused a hollow `stroke-1` `accent` block; blinks per `cursor-blink-ms`. Keep `scrolloff` lines around the cursor. Inline code is `raised` with 0.1 × 0.35 em padding (`editor` inside a `raised` box). Code scrolls horizontally and never wraps.

**Don't:** bold or italicize syntax, wrap lines, or fade the cursor.
