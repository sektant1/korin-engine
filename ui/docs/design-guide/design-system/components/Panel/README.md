# Panel

A section of a side panel or a box inside content: a title bar on `bar` over a `chrome` body.

**Provide:** the title, the body, and a close handler only if the panel really closes.

**Use:** the title is `small` bold `muted`. Vim-style panels take their buffer name in brackets (`[help]`, `[Quickfix List]`). A closable panel shows a plain `x` in `muted` that turns `text` on hover. A side panel has a `stroke-1` `line` border on the side facing the content.

**Don't:** put icons in the title bar or a close glyph on a panel that can't close.
