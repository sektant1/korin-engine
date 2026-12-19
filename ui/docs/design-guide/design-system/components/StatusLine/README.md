# StatusLine

The line under the content: mode, file, type, position and other short facts in `small` `muted` on `chrome`.

**Provide:** the mode, the file path and dirty state, and the cells to show.

**Use:** the mode name comes first, bold, at least 9 cells wide so nothing shifts when it changes: NORMAL `muted`, INSERT `accent`, VISUAL `link`, COMMAND `text`. Cells are split by `stroke-1` `line` rules; one cell stretches, usually the file in `text`. `Ready`, `[build failed]` and `[saving]` show in `accent`.

**Don't:** show state with color alone, or use icons for git, errors or encoding.
