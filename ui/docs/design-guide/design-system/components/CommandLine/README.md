# CommandLine

The Quake-style prompt line under the status line, and the console log that grows from it.

**Provide:** the last message or the command being typed, the mode message, any pending key sequence, and for the console the log lines.

**Use:** `code_bg`, starting with `]` in `accent`. It shows the last message (`saved, built in 6 ms`), the mode (`-- INSERT --` in bold `text`) or the typed command followed by a static `_` in `accent`. Errors are in `accent`; a key sequence still being typed sits at the right in `muted`. The console opens with backtick or `~`, over the top of the screen, with no slide; input lines start with `]`, log lines are `code_text` or `muted`.

**Don't:** use toasts, a bordered input or a blinking prompt cursor.
