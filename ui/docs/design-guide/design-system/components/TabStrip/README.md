# TabStrip

A row of buffer tabs drawn like the MenuBar and the PopupMenu: one cell tall on `chrome`, with a `stroke-1` `line` edge under it.

**Provide:** the tab labels in order, which one is selected, and the dirty state per tab.

**Markup:** `div.ft-tabs[role=tablist]` holding `button.ft-tab[role=tab]` items. Start each tab with its number in `.ft-tab__key`; put `[+]` in `.ft-tab__dirty`.

**Use:**
- Tabs sit side by side with `s3` side padding and no gaps, like popup rows.
- Each tab starts with its number in `accent`, like a matched letter in a popup; `1gt`…`9gt` or `Alt` plus the number jumps there.
- The selected tab is `text` on `line`, like the selected popup row, with its number underlined in `text` and `[+]` in `text`. Hover gives `raised`.
- Unsaved buffers show `[+]` in `accent` after the name. Long names end in an ellipsis.

**Don't:** use close icons, rounded tabs, top accent edges or a fill that joins the content.
