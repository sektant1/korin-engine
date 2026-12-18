# ContextPanel

The right side panel of the editor: it shows the selected thing's fields, lets you edit them from the keyboard, and tells you where each value comes from and what command it runs.

**Provide:** the selection (title, breadcrumb path, id), its field groups (name, source `file:line`, fields), each field's value control, unit or type, whether it is changed but not applied, whether it is a live runtime value, the cursor row, and the command for the field under the cursor.

**Markup:** `aside.ft-ctx` holding `.ft-ctx__head` (`.ft-ctx__title`, `.ft-ctx__crumbs`), `.ft-ctx__filter`, `.ft-ctx__body` with `.ft-ctx__section` headers and `.ft-ctx__row` fields, then `pre.ft-ctx__expr`, `.ft-ctx__changes` and `.ft-ctx__keys`. Rows hold a marker cell, `.ft-ctx__name`, `.ft-ctx__value`, `.ft-ctx__num` and `.ft-ctx__meta`; in a vector's later rows the name's `.ft-ctx__base` takes `is-rep` to keep its place blank.

**Use:**
- **It follows the selection.** The head names what is shown (`Inspector · player`) and the path to it as links (`level_01 › player`). `[follows selection]` turns into `[pinned]` when `p` pins it, so selecting something else doesn't replace it.
- **Filter first.** `/` jumps to the filter; typing narrows the rows across all groups and opens the groups that still match.
- **Groups know their source.** Each `##` group header links to where its fields are defined (`player.lua:7`, or `engine` for built-in ones); `gd` on any row goes there. Folded groups show how many fields they hold. Groups are split by a `stroke-1` dashed `line`.
- **Rows are a grid of five columns:** a marker (`*` in `accent` when changed but not applied), the name in `text`, the control (slider bar or steppers), the number in its own right-aligned column with tabular figures and two decimals so every number in the panel lines up on the decimal point, and the unit or type (`m`, `deg`, `m/s`, `bool`). Vector fields take one row per axis: the field name on the first row only, then the axis letter (`pos x`, `y`, `z`), so axes line up under each other. Checkboxes and live structs span the control and number columns. Live runtime values read `live` in `code_str` and update in place; they can't be edited.
- **The cursor row** is `line` with everything in `text`, its value in reverse (`desk` on `accent`). Only the cursor row shows the `◂ ▸` steppers; they sit in the control column, so the number never moves. `Enter` edits it, `h`/`l` steps a number or slider, `u` resets it.
- **Show the command.** Under the rows, the expression for the cursor row is written as a console line (`λ player.transform.pos.x = 2.75 -- was 2.40`). `yy` copies the field path, so what you tweak here can go straight into a script or the console.
- **Changes wait to be applied.** The change bar counts unapplied edits in `accent`, with Apply (`:w`) and Revert (`u`). Hot reload applies on save.
- **Three or four keys** show at the bottom in `small` `muted`, keys in `text`, ending in `Space` more keys; the rest live in WhichKey.

**Don't:** apply edits on every keystroke, hide where a value comes from, use icons for types, or put more than one selection in the panel.
