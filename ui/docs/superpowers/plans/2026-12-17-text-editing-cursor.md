# File Editing and Text Cursors Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use
> superpowers:executing-plans or superpowers:subagent-driven-development to
> implement this plan task-by-task. Track progress with the checkboxes below.

**Goal:** Make sandbox text panels real file editors with steady Normal blocks and
blinking Insert blocks.

**Architecture:** Core owns text presentation, cursor timing, and the backend
interface. An optional Neovim module owns one embedded process, its RPC connection,
and external views mapped to host windows. Host layout and command registry remain
authoritative.

**Tech Stack:** C++20, existing CMake/doctest infrastructure, embedded Neovim,
MessagePack C++ privately linked into the new module.

**Spec:** [Approved design](../specs/2026-12-17-text-editing-cursor-design.md).

## Status (2026-12-17)

Tasks 1-4 were done by the first implementer (commits e79137c, 67784ab, 0385ccb,
837153e); tasks 5-6 were finished afterwards (14f6ef4 and the commit that adds this
note). The step checkboxes below were not ticked as work went; this is the record.

Changes from the plan found while finishing:

- `grid_resize` must keep the overlapping cells: Neovim resends only changed lines.
- Neovim starts with `shortmess+=I` so no intro screen reaches the first view.
- The bundled config shows the guide's gutter (6.11): `number` + `relativenumber`.
- The file explorer is vim-korin's own `FileTree` + TreeView, not oil.nvim (user
  decision); it is not wired into the sandbox yet.
- `--keys` waits for Neovim to settle before a `--screenshot`.
- When `nvim` is missing, CMake says the integration tests are skipped.

## Global Constraints

- Linux first. No SDL, Vulkan, or MessagePack headers in core.
- Bundled configuration; no personal startup files or plugins.
- Normal/Visual: steady accent block with reverse-video desk glyph.
- Insert: blinking accent block with reverse-video desk glyph.
- Unfocused: steady hollow accent block. Reduce-motion disables blinking.
- Blink starts with 500 ms visible, then 530 ms off and 530 ms on, repeating.
  Read these durations from `Theme::cursor`, not widget constants.
- Shared document content across splits; independent view cursors and scroll.
- Theme-only colors and dimensions; generated Neovim palette.
- File replacement and last-view close protect unsaved changes unless forced.
- Keep existing user-modified design artifacts intact.

## Review Focus

- An operator followed by a host-reserved key must not strand input or swallow a
  count: test route selection and cancellation in Task 4.
- Paths containing spaces, quotes, Unicode, and command separators must be treated
  as file names: test actual disk round trips in Task 3.
- A broken child process or full pipe must not hang the UI or leave a zombie:
  test bounded startup/request/shutdown and stderr draining in Task 2.
- Wide and combining text at a clipped edge must not shift adjacent cells or leak
  across splits: test draw data and renderer clipping in Tasks 1 and 5.
- Closing several windows must not partially mutate the layout before discovering
  a dirty document: test preflight close/only/quit in Task 5.

## File map and public interfaces

- `core/include/vimkorin/text_buffer.hpp`: backend-neutral text state and interface.
- `core/include/vimkorin/text_view.hpp`, `core/src/text_view.cpp`: drawing and blink.
- `neovim/include/vimkorin/neovim/session.hpp`: public PImpl implementation.
- `neovim/src/rpc.hpp`, `rpc.cpp`: private transport and MessagePack framing.
- `neovim/src/grid.hpp`, `grid.cpp`: private redraw-event reducer.
- `neovim/src/session.cpp`: view/document lifecycle and API operations.
- `neovim/src/config.hpp`, `config.cpp`: bundled settings and generated colorscheme.
- Existing `ModalInput`, `KeySequencer`, and `CommandRegistry`: routing extensions.
- `sandbox/editor.hpp`, `editor.cpp`: extract application editor from `main.cpp`,
  integrate text sessions, commands, and view lifecycle.
- Existing canvas/draw-list/Vulkan renderer: optional per-text-command clipping
  and cell-cluster placement where required.
- Tests follow existing `test_*.cpp` naming; new module tests live in
  `neovim/tests/` and link a separate test executable.

Use these core types consistently:

- `TextCell`: UTF-8 cluster string, foreground/background tokens, bold flag, and
  occupied cell width (zero for continuation).
- `TextGrid`: column/row dimensions and row-major cells.
- `TextCursor`: row/column and occupied width.
- `TextState`: grid, cursor, `Mode`, document identity, path, modified flag,
  one-based document line/column, revision counter.
- `TextPrompt`: visible flag, prompt prefix, UTF-8 content, cursor position.
- `TextPopup`: visibility, entries, selected index, anchor row/column.
- `TextBuffer`: virtual destructor and `state() const -> const TextState&`,
  `key(const KeyEvent&) -> CommandResult`,
  `resize(int cols, int rows) -> CommandResult`,
  `edit(std::string_view path, bool force) -> CommandResult`,
  `write(std::string_view path, bool force) -> CommandResult`,
  `command(std::string_view line) -> CommandResult`.
- `neovim::Session`: `create_view() -> std::shared_ptr<TextBuffer>`,
  `split_view(const TextBuffer&) -> std::shared_ptr<TextBuffer>`,
  `focus(TextBuffer&) -> CommandResult`,
  `close(TextBuffer&, bool force) -> CommandResult`,
  `poll() -> bool`, `prompt() const -> const TextPrompt&`,
  `popup() const -> const TextPopup&`.

View ownership belongs to the host; session retains backend mappings until close.
Destroying the session invalidates backend operations safely instead of leaving
dangling pointers. Expose failure as `CommandResult` or constructor exception;
never as a silent success.

## Task 1: Text presentation and cursor timing

**Files:** new core text headers/source, `core/CMakeLists.txt`,
`tests/test_text_view.cpp`, `tests/CMakeLists.txt`.

**Produces:** state types above; `CursorBlink::reset(std::int64_t now_ms)`,
`visible(const Theme&, Mode, bool focused, std::int64_t now_ms) const -> bool`,
`next_deadline(const Theme&, Mode, bool focused, std::int64_t now_ms) const
-> std::int64_t`; `draw_text_view(Canvas&, const TextState&, Rect, bool focused,
bool cursor_visible)`.

- [ ] Write failing timing tests: reset at 0; Insert visible at 499, hidden at
  500 and 1029, visible at 1030, hidden at 1560. Normal, Visual, unfocused and
  reduce-motion stay visible with no blink deadline. Reset restarts visible time.
- [ ] Write failing draw tests for reverse-video blocks, unfocused outlines,
  two-cell glyphs, empty files, continuation cells, and clipped bounds.
- [ ] Run `cmake --preset tests-only`, build, and run the new test filter; confirm
  failure comes from missing implementation.
- [ ] Implement state types, pure clock-based timing, and cell-positioned drawing.
  Every glyph cluster is positioned using its grid column, not accumulated bytes.
- [ ] Run `cmake --build --preset tests-only` and
  `ctest --preset tests-only --output-on-failure`; require all tests pass.
- [ ] Commit only Task 1 files.

## Task 2: Optional embedded process and RPC transport

**Files:** new `neovim/CMakeLists.txt`, `neovim/src/rpc.*`,
`neovim/tests/test_rpc.cpp`; root and tests CMake files, package config.

**Produces:** private RPC connection with request IDs, response/error correlation,
notification callback, nonblocking pump, bounded requests, and deterministic
cleanup. No transport types escape the module.

- [ ] Write failing tests for fragmented and concatenated MessagePack frames,
  interleaved notifications/responses, RPC error response, malformed frames,
  executable-not-found, early exit, stderr overflow, and request timeout.
- [ ] Build and run these tests; confirm expected failure.
- [ ] Add `VIMKORIN_NEOVIM` and `vimkorin::neovim`, Linux-gated. Use pinned
  MessagePack C++ dependency privately; preserve install/export behavior.
- [ ] Implement pipe ownership, child launch with isolated startup flags,
  nonblocking buffered reads/writes, bounded stderr tail, and process reaping.
  Configure timeouts via session options. Do not globally alter host signal policy.
- [ ] Run transport tests and core-only configuration with Neovim module disabled.
  Require no hangs, leaked descriptors, or installed-executable dependency.
- [ ] Commit only Task 2 files.

## Task 3: Grid reducer and real editing backend

**Files:** new session public header, `neovim/src/{grid,session,config}.*`,
`neovim/tests/test_grid.cpp`, `neovim/tests/test_session.cpp`.

**Consumes:** Task 1 state types and Task 2 connection.
**Produces:** concrete `TextBuffer` and `Session` interfaces listed above.

- [ ] Write reducer tests for repeated cells, inherited highlights, clear/resize,
  rectangular scroll in both directions, grid destroy, cursor/mode updates,
  external-window/grid association, and publish-on-flush behavior.
- [ ] Write real-session tests for scratch editing, undo/redo, Visual selection,
  search, open/save/reopen, failed writes, forced/nonforced replacement,
  shared splits with independent cursor/scroll, and safe view invalidation.
- [ ] Add file round-trip cases with spaces, apostrophes, Unicode, and `|` in
  names. Assert exact contents and absence of unintended side effects.
- [ ] Run reducer/session tests and confirm missing behavior fails.
- [ ] Attach linegrid/multigrid plus external command-line and popup UI. Create
  external Neovim windows for host views and size them independently. Decode
  extension handles internally. Ignore the unused root grid for presentation.
- [ ] Generate highlight groups from `Palette`; configure isolated editor,
  syntax, scrolloff, and host-managed cursor rendering. Use structured API
  arguments or escaped filenames, never raw path interpolation.
- [ ] Implement `nvim_input` forwarding, consume mode/grid/prompt/popup events,
  and synchronize path/dirty/document cursor metadata. Handle partial accepted
  input and input-ordering barriers in integration tests.
- [ ] Enforce Neovim API requirements from capability/version metadata and
  report unsupported versions clearly.
- [ ] Run integration tests against installed Neovim. Register an explicit
  skipped integration test when executable is absent; reducer tests still run.
- [ ] Commit only Task 3 files.

## Task 4: Host mappings, commands, and editing input

**Files:** existing `modal_input.*`, `keymap.*`, `command_registry.*`,
`command_line.*`; corresponding existing tests.

**Produces:** `ModalInput::set_text_buffer(TextBuffer*)`,
`sync_text_mode(Mode)`, and command-registry fallback callback for unmatched
commands. Backend prompt presentation remains separate from host line editing.

- [ ] Write fake-backend tests: `3j`, `d2w`, `0`, Escape cancellation, Insert
  literal `~`/backtick, mapped `jk`, window mappings, Visual mode, and console
  capture. Assert no duplicated or missing forwarded keys.
- [ ] Test Normal console reservations, operator-pending input, and host focus
  changes without leaving backend operator state stuck.
- [ ] Test registered host command precedence and unknown-command fallback for
  both command line and console; errors from known commands must not delegate.
- [ ] Run tests and confirm expected routing failures.
- [ ] Preserve raw unmapped counts and sequence tails; backend owns editing
  state, while host mappings and command/console capture keep priority.
  Add per-backend input context if mode alone cannot distinguish operator-pending.
- [ ] Implement mode synchronization without resetting an active host mapping
  on every poll. Focus changes explicitly flush/cancel pending routing state.
- [ ] Run all core and Lua tests, including existing mapping timeouts and counts.
- [ ] Commit only Task 4 files.

## Task 5: Sandbox file lifecycle and rendered text

**Files:** new `sandbox/editor.*`, existing `sandbox/main.cpp` and CMake file,
canvas/draw-list/Vulkan renderer as needed, `tests/test_canvas.cpp`,
new sandbox controller tests registered in tests CMake.

**Consumes:** Tasks 1, 3, and 4 interfaces.
**Produces:** editable sandbox startup, file argument, shared-view splits, commands,
status/prompt/popup rendering, and event-loop integration.

- [ ] Write controller tests for open/write/saveas/wq, bang handling, split focus,
  last-view dirty close, atomic `only` preflight, and dirty application quit.
  Failed operations must leave layout, view mapping, and dirty state unchanged.
- [ ] Test per-command clipping and grid-cluster placement before changing draw
  data. Preserve default behavior for existing widgets and render checks.
- [ ] Run tests to establish missing behavior.
- [ ] Extract sandbox controller, replace static panels with text views, and add
  structured file commands to the shared registry. Show name, `[+]`, mode, and
  document position. Keep host Lua mappings/config reload working.
- [ ] Render external search/command prompts and completion popup using theme
  tokens and grid bounds; retain static underscore prompt cursor.
- [ ] Integrate nonblocking session polling and cursor deadlines into the event
  loop. Ensure idle Insert blinks, Normal stays steady, and background redraws
  arrive without requiring keypresses. Reset blink on motion/mode/focus changes.
- [ ] Apply close protection to the window-manager quit event as well as `:q`.
- [ ] Run controller/core/Lua/integration tests and manually exercise sandbox.
- [ ] Commit only Task 5 files.

## Task 6: End-to-end verification and usage documentation

**Files:** `README.md`, render-check fixtures/tool, new integration regressions
where findings require them; approved spec and this progress tracker.

- [ ] Build `debug`, run `ctest --preset debug`, and run tests-only configuration.
- [ ] Capture Normal, Insert, unfocused and selection states at 1x/2x/3x; verify
  clipping, wide-cell position, reverse-video contrast and crisp borders.
- [ ] Verify actual file editing with host split shortcuts, search, undo, save,
  console, Lua mappings, and deliberate process failure.
- [ ] Verify install/export consumer with optional module both enabled and
  disabled; document verified minimum Neovim version and executable option.
- [ ] Document bundled config, opening/saving files, cursor overrides, reserved
  console keys, optional build module, and integration-test requirements.
- [ ] Apply guide checklist 11.5 and report any environment-blocked checks
  explicitly. Update spec/plan completion markers.
- [ ] Commit only Task 6 files and request whole-change review.

## Documentation checked during planning

- Neovim API docs via Context7: external windows with `external=true`,
  `nvim_ui_try_resize_grid`, `win_external_pos`, `nvim_ui_attach`,
  `nvim_exec_lua`, and input versus feedkeys.
- MessagePack C++ docs via Context7: streaming unpacker and package naming.

Fetch exact event schemas and any additional API documentation before implementing
calls not already covered. Use repository build/test commands for verification.
