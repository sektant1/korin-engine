# Diagnostic

Compiler-style messages laid out in rows: kind, location and message, flag. Never color alone.

**Provide:** for each item the kind (error, warning, note, success), the message, an optional `file:line[:col]`, an optional flag, and optionally the source line with the column to mark; plus the totals for the summary.

**Markup:** `.ft-diags` holding `.ft-diag-row` items and an `.ft-diag-summary`. Each row has `.ft-diag__kind`, a body with an `a.ft-diag__where` and the message, and `.ft-diag__flag`; a `pre.ft-diag__src` inside the row adds the excerpt. Add `is-cursor` to the selected row.

**Use:**
- The kind column is 9 cells wide so messages line up: `error:` and `warning:` in `accent`, `note:` in `text` (`is-note`), success as `ok` or `done` in `code_str` (`is-ok`).
- The location is a `link` that jumps there; the message is `code_text`; the flag in brackets sits right-aligned in `muted` and never wraps.
- Rows are split by `stroke-1` dashed `line`. The selected row is `line`, with its kind and flag in `text`.
- The excerpt runs under the message on `code_bg`: line number and `│` in `muted`, the code in `code_text`, a `^~` caret in `accent` under the column. It scrolls sideways and never wraps.
- The summary under the rows gives counts in `muted` (`1 error · 1 warning`) and the keys on the right.
- For a single message inside prose or a panel, use a callout: a `raised` box with a `stroke-3` left edge, `muted` for a note, `accent` for a warning, `link` for info.

**Don't:** use toasts, check marks, red fills or icons.
