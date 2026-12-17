# MenuBar

The top bar of a window, drawn like a PopupMenu laid on its side: one row of plain items on `chrome` with a `stroke-1` `line` edge under it.

**Provide:** the app name, the items with their key letter, `aria-current` on the current item, and an optional short context label.

**Markup:** `nav.ft-menubar` holding `.ft-menubar__name`, `.ft-menubar__items` with `a.ft-menubar__item` links, and `.ft-menubar__tagline`. Wrap each item's key letter in `.ft-menubar__key`.

**Use:**
- One cell tall, like a popup row: `s3` side padding, the cell line height, no gaps between items.
- The app name is bold `text` followed by `_` in `accent`, hidden from screen readers.
- Each item's key letter is `accent`, like a matched letter in a popup; `Alt` plus that letter opens it.
- The current item is `text` on `line`, like the selected popup row, with its key letter underlined in `text`. Hover gives `raised`.
- The context label sits at the right in brackets, `muted`, like a popup row's kind: `[sandbox · vulkan · debug]`.

**Don't:** add icons, dropdown arrows, accent underlines or a second row.
