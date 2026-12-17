# Button

A square button on `raised` with a `stroke-1` `line` border and a `text` label.

**Provide:** the label and the action; `disabled` when it can't act.

**Use:** padding 1 px × `s4`. Hover and pressed give `bar`; pressed also moves the label 1 px down. Keyboard focus is a `stroke-1` `accent` outline. Disabled keeps `raised` with a `muted` label and ignores hover. In toolbars and menus use the text button: plain `text` that gets `raised` on hover.

**Keys:** a button that has a key shows it after the label in `muted` (`Apply :w`, `Revert u`, `Retry r`). Show the focus outline only when focus is really on the button; never as decoration.

**Don't:** fill a button with `accent`, round it, add an inset shadow or an icon.
