# PopupMenu

Completion lists, dropdowns and context menus: a `chrome` box with a `stroke-1` `line` border and no shadow.

**Provide:** the rows (label, kind), the selected row, the filter text, and an anchor position.

**Use:** 24 to 60 characters wide, at most 10 rows; a scrollbar appears only past 10. Rows use `s3` side padding and the cell line height. Matched characters are `accent`; the kind sits at the right in brackets, `muted` (`[path]`, `[fm]`, `[buf]`). The selected row is `text` on `line` (matches there are underlined `text`, kinds `text`, since `accent` and `muted` don't read on `line`). Opens under the anchor, flips above when there's no room, never covers the line being typed. Keys: `Ctrl-n`/`Ctrl-p` move (hands stay on the home row in Insert), as do `Tab`/`Shift+Tab` and arrows, `Enter` accepts, `Ctrl+Y` accepts the first, `Ctrl+E` or `Esc` closes. The embedded Neovim's completion menu (`ext_popupmenu`) is drawn with this component.

**Don't:** add icons, shadows or rounded corners.
