# TabStrip

A row of buffer tabs on `bar`; the active tab joins the content below it.

**Provide:** the tab labels, which one is selected, and the dirty state per tab.

**Use:** the active tab takes the content background (`editor` or `code_bg`), a `stroke-2` `accent` top edge and a `stroke-1` `line` right edge, and overlaps the strip's bottom border by 1 px. Long names end in an ellipsis. Unsaved buffers show `[+]` in `accent`.

**Don't:** use close icons, rounded tabs or a colored fill for the active tab.
