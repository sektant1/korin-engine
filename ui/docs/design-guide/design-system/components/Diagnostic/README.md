# Diagnostic

Compiler-style messages and callout boxes: lowercase, kind first, never color alone.

**Provide:** the kind (error, warning, note, success), the message, an optional flag and `file:line`.

**Use:** `error:` and `warning:` in `accent`, `note:` in `text`, success as `code_str` plus a word (`ok`, `done`). A flag in brackets is `muted`; a `file:line` is a `link` that jumps there. A callout is a `raised` box with a `stroke-3` left edge: `muted` note, `accent` warning, `link` info, padding 0.75 × 1.1 em. Build errors open a quickfix panel of these.

**Don't:** use toasts, check marks, red fills or icons.
