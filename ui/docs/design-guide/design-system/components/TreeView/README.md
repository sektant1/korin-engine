# TreeView

A file or scene tree: folders in `link` with a trailing `/`, the active item marked `>`.

**Provide:** the nodes, which are expanded, the active node, and optional counts.

**Use:** expand markers are the characters `▾` and `▸`. Each nested level indents about 1.3 cells with a `stroke-1` `line` guide on its left. Items are `text` with no underline; hover gives `link` and an underline. The active item is `accent`, bold, with a `> ` prefix hidden from screen readers. Counts follow the name in `muted`: `props (24)`. This is also how the embedded oil.nvim explorer is highlighted.

**Don't:** use file-type icons, colored folders other than `link`, or animated expand.
