# Slider

Value controls drawn as text: a bracket slider `[======|-----] 0.55` and a stepper number field `◂ 60 ▸`.

**Provide:** the label, value, range and step; a real slider role or input with keyboard support.

**Use:** slider fill in `muted`, handle `|` in `accent`, the rest in `line`, the value in `text`. Number-field arrows are `muted` and turn `text` on hover; the value can also be a plain TextInput.

**Keys:** when its row has the cursor the value shows in reverse (`desk` on `accent`, `.ft-rev`) to say that `h`/`l` act on it. `h`/`l` step, `H`/`L` step ten times, `Ctrl-a`/`Ctrl-x` add or remove one, a count repeats (`5l`), `0`/`$` jump to the minimum or maximum, `Enter` types a value.

**Don't:** draw a round thumb or a filled track.
