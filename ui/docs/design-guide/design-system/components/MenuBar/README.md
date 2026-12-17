# MenuBar

The top bar of a window: app name, top-level items and a muted tagline on `chrome`.

**Provide:** the app name (bold `text`, then `_` in `accent`, hidden from screen readers), the items as links or buttons, `aria-current` on the current one, and an optional short tagline.

**Use:** one per window. The current item gets `raised` and a `stroke-2` `accent` underline; hover gives `raised`. The tagline sits at the right in `small` `muted`.

**Don't:** add icons, dropdown arrows or a second accent color; put long text in the tagline.
