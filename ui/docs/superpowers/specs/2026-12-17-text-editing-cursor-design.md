# File editing and text cursors

Status: approved by the user.

## Intent and decisions

Replace the sandbox's static text with usable file editing and visible editing
cursors. The user requested file/text editing and cursor features and selected
an isolated bundled Neovim configuration. They explicitly require a block cursor
in Insert mode, steady in Normal and blinking in Insert. This overrides the
design guide's Insert bar and Normal blink behavior for this feature.

The repository already requires embedded Neovim for text editing, behind a small
`TextBuffer` interface. The host continues to own layout and GPU resources.

## Approaches

- Embedded Neovim with bundled configuration: follows the existing architecture,
  gives reproducible input and appearance, and is the selected direction.
- Embedded Neovim with personal configuration: offers personal plugins but makes
  behavior dependent on external configuration. The user selected bundled instead.
- A native miniature editor: rejected by the repository's explicit decision not
  to reimplement Vim editing.

## Goals

- Open existing files, create new files, save, save as, and report failures.
- Normal and Insert editing, character/line Visual selection, motions with counts,
  deletion, yank/paste, undo/redo, and forward/backward search.
- Shared documents across splits with independent viewport and cursor state.
- File name, dirty marker, mode, and cursor position in the status line.
- Render text grids, selection and syntax highlights through existing draw data.
- Theme-driven block and hollow unfocused cursors with deterministic blinking.
- Keep host commands, Lua mappings, window navigation, and console usable.

## Boundaries

This implementation targets Linux, matching the current repository.
The bundled configuration does not load personal plugins or personal startup files.
Its colorscheme is generated from the palette rather than maintained separately.

File explorer (now vim-korin's own FileTree, not oil.nvim), asset RPC, LSP configuration, mouse selection, persistent
sessions, and platform-native IME composition are later work. Keyboard-driven file
opening and editing must be usable without these.

Do not duplicate editing algorithms in core, add platform headers there, or let
Neovim own the application's outer split layout.

## Components

### Text document and views

Add a backend-neutral text interface and presentation state usable by the host.
Documents have stable identity, path, and modified state. Views bind a document to
a host window and expose grid cells, cursor location, mode, and viewport updates.
Splitting a text window shares its document; editing either view updates both.
Closing a view must not discard a document still shown elsewhere.

An optional Neovim module implements the interface. Protocol and process details
stay inside this module; core tests can use a fake implementation.

One embedded session per editor is the proposed implementation choice. The bridge
maps host text views to Neovim views and keeps host focus and dimensions authoritative.
Exact attachment extensions and view placement must be checked against current
documentation before implementation.

### Process and protocol

Start the embedded process with bundled configuration and communicate over pipes.
Handle partial reads/writes, asynchronous redraws, responses, and process exit.
The UI must not block indefinitely on startup, input, shutdown, or RPC failure.
Accumulate redraw updates and publish coherent frame state.

Missing executable or process failure produces a command-line error, while host
layout and console remain usable. Bound diagnostic buffering, clean up descriptors,
and reap the child on shutdown.

### Input and commands

The host handles console capture, window shortcuts, and registered mappings first.
Unconsumed text keys reach the focused text view without losing counts or operator
sequences. Neovim editing mode is authoritative for text; host mode presentation
tracks it. Host command/console mode temporarily captures input.

Preserve the existing Normal-mode backtick/tilde console shortcuts as deliberate
host reservations. In Insert mode these characters insert literal text.

The existing command registry remains the shared entry point for host command
line and console. Add file operations such as edit, write, and write-and-quit.
Registered host commands win; unrecognized commands from a text view can delegate
to its editor backend. Search and backend command-line prompts must render through
the host command-line presentation. Completion popup data must be handled if the
bridge enables external popup rendering.

Reject file replacement or last-view close when it would discard unsaved changes,
unless explicitly forced. Support spaces and non-ASCII paths without interpolating
unescaped paths into commands. Saving failures retain the dirty state and document.

### Rendering and cursor

Use the existing canvas and cell metrics, clipped to each view's content rectangle.
Interpret grid continuation cells and Unicode text without byte-based cursor math.
Render selection and supported highlight attributes using theme-derived colors.

Cursor behavior follows the user's override of design guide section 6.1:

- Normal/Visual: steady accent block with the underlying character in desk color.
- Insert: blinking accent block with the underlying character in desk color.
- Unfocused: steady hollow accent outline with normal text underneath.
- Wide glyphs: block spans their occupied cells.
- Motion, mode, and focus changes restart visible time.
- Reduce-motion disables blink.
- Prompt underscore remains static.

Use the theme's cursor timing fields and an injected monotonic clock.
Resolve the guide's first-blink delay and subsequent cycle explicitly in tests.
Keep cursor rendering within bounds, including empty files and line ends.
Schedule repaint deadlines so blink works while idle.

### Sandbox and build

Show an editable scratch document on startup and allow opening a path from the
command line and host command prompt. Existing splits and host Lua config remain
functional. Text functionality is an optional library module, exposed consistently
with other repository modules.

Keep core-only builds independent of an installed Neovim executable. Add separate
integration tests that exercise the real executable when available and report an
explicit skip when it is absent.

## Verification

- Core tests: cursor timing/shapes/focus, clipping, view state, key routing and
  counts, Unicode cell handling, and command dispatch using a fake backend.
- Protocol tests: fragmented messages, redraw batches, RPC errors and process exit.
- Real-editor tests: open/edit/save/reopen, Unicode and spaced paths, undo/redo,
  Visual selection, search, split sharing, independent view cursors, and dirty
  close protection.
- Render checks at 1x/2x/3x: steady/blinking/hollow block cursor, reverse-video glyph, selection,
  wide-cell placement, and focus visibility.
- Existing core and Lua tests remain passing; check install/build integration.
- Apply design guide section 11.5 before completion.

## Builder discretion

Choose the MessagePack dependency, concrete public types, polling implementation,
and test fixtures after checking current documentation and repository conventions.
Document required Neovim version based on APIs actually used.
Do not expand the scope to plugins or other buffer types.

## Workflow

- [x] Inspect existing input, sandbox, theme rules, and project decisions.
- [x] Resolve bundled versus personal configuration.
- [x] Describe the architecture and write this proposal.
- [x] Review the proposal for implementation-blocking gaps; reviewer found none.
- [x] Obtain user approval.
- [x] Write the implementation plan.
- [x] Implement, verify, and report results (see the plan's Status section).
