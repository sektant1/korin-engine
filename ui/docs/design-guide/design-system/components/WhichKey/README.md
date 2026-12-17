# WhichKey

A popup that lists the keys you can press right now, opened by holding the leader (`Space`) for a moment. Drawn like the PopupMenu.

**Provide:** the focused panel's name, its keys with a short action each, groups that open a further level (`+fold…`), and the global keys reached from there.

**Markup:** `.ft-whichkey` holding `.ft-whichkey__title`, `.ft-whichkey__grid` of `.ft-whichkey__item` (a `.ft-whichkey__key` and a `.ft-whichkey__label`; add `is-group` for a group), and `.ft-whichkey__foot`.

**Use:**
- It opens after `Space` is held for about 300 ms, or at once on `Space ?`, at the bottom right of the focused panel. Quick typists who know the key never see it.
- Keys are `accent` and right-aligned in a 6-cell column so labels line up; labels are `text`; groups are `link` with a `+` prefix and open the next level in place.
- Columns fill left to right, as many as fit, each at least 22 cells.
- The title names the panel the keys belong to; the foot shows `Esc` close, `Backspace` up a level, `Space` global keys.
- It replaces long hint lines. A screen keeps at most three or four hints in the status line and leaves the rest here.

**Don't:** list more than about 24 keys on one level, or show keys that do nothing in the focused panel.
