# TextInput

A one-line text field on `code_bg` with a `stroke-1` `line` border and a bar cursor.

**Provide:** a visible label, the value, an optional placeholder.

**Use:** text is `code_text`, the caret `accent`; a focused input turns its border `accent`; the placeholder is `muted`. The command and console inputs are the exception: no border, `]` prompt before and `_` cursor after (see CommandLine).

**Don't:** rely on the placeholder as the label, or round the field.
