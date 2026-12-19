# TreeView

A file or scene tree laid out in three columns: marker, name, meta.

**Provide:** the nodes (name, folder or file), which folders are open, the active node, the cursor row, and optional meta per row (a count, a scene name, the dirty marker).

**Markup:** `ul.ft-tree` > `li` > `a.ft-tree__row` holding `.ft-tree__twist`, `.ft-tree__name` and `.ft-tree__meta`; children go in a nested `ul`. Add `is-dir` to folder rows, `aria-current` to the active row and `is-cursor` to the row under the keyboard cursor.

**Use:**
- The marker column is 2 cells wide, so names line up whether a row has a marker or not: `▾` open, `▸` closed, `>` active, blank for a plain file.
- Each level indents 2 cells, with a `stroke-1` `line` guide down the left of its children.
- Folders are `link` with a trailing `/`; files are `text`. Hover gives a `raised` row with the name in `link`, underlined.
- The active row is `raised`, its marker and name `accent` and bold. The cursor row is `line` with everything in `text` (nothing in `accent` or `muted` reads on `line`).
- Meta sits right-aligned in `small` `muted`: counts like `24`, a scene name, or `[+]` in `accent` for unsaved.
- Long names end in an ellipsis; meta never wraps.

**Keys:** `j`/`k` move the cursor row, `l` expands a folder or opens a file, `h` collapses or goes to the parent, `-` goes to the parent folder, `za` toggles a folder, `zM`/`zR` collapse or expand everything, `/` filters and `n`/`N` jump between matches. The cursor row and the active row stay distinct: the cursor is the `line` row, the active item only its `accent` `>`.

**Don't:** use file-type icons, color folders other than `link`, or animate expand and collapse.
