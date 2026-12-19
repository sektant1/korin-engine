# Syncing the design system

The design is made in Claude Design, outside this repo. The copies under
`docs/design-guide/` are snapshots. When the user says "sync with the design system",
pull the remote changes into these copies and carry them into the guide.

## Sources (Claude artifacts, owner-only)

| Remote artifact | Slug | Local copy |
|---|---|---|
| **frame_time UI** (Design System) | `9e23ad37-5746-459a-b733-e2707b4e6d4f` | `design-system/` (remote `project/` → local root) |
| **Engine editor demo** (Design) | `a2c9c587-61ac-4e6c-a910-75562e1b21d3` | `editor-demo/` (remote `project/` → local root) |

Use the `claude-artifacts` MCP tools: `list_files` returns a sha256 per file;
`read_file` with `paths` saves files to the scratchpad. Ignore files marked
`of_type` (the artifact type's runtime) and `index.html`/`SKILL.md`.

## Steps

1. `list_files` on both slugs and `sha256sum` the local copies. Only files whose
   hashes differ need work.
2. Download the differing files and `diff` each against the local copy. Copy them in,
   with the exceptions below.
3. Carry every visual change into `design-guide.md` (the guide wins over CLAUDE.md
   on visuals) and, if it touches a design rule, into the CLAUDE.md summary.
   Also check `editor-demo/README.md` and `editor-demo/screen-spec.md`.
4. If a component's one-line summary changed, update it in
   `design-system/manifest.json` and `design-system/api/components/<Name>.md`.
5. Update the "Last synced" table below and commit as `Sync design system: <what>`.

## Local differences to keep

- `design-system/tokens.css` keeps a comment per token and the `--text-*` type
  tokens. The remote file has the same values without them. Copy only value changes.
- `design-system/api/` and `design-system/manifest.json` are generated summaries
  (the remote has `design-system.json` instead). Edit the summaries by hand.
- `editor-demo/ds/frametimeui/` is the DS copy the boards were built against; it
  takes the remote's `tokens.css` and `components/bundle.css` as they are.

## Where the design reaches code

Token values live in `ui/core/src/theme.cpp` (`kr::ui::Palette` and friends). A
changed color, spacing value or size there must match `tokens.json`. Component
layout changes (columns, markers, which surface a row uses) apply to the widget
that draws that component in `core/`, when one exists.

## Last synced

| Artifact | Version | Date | What changed |
|---|---|---|---|
| frame_time UI | `1797534758-7a89` | 2026-12-18 | Keyboard map (guide 8.1); ContextPanel rows in five columns (number column, one row per vector axis), drawn by the ImGui Inspector (`ui/imgui/src/inspector.cpp`); token values unchanged |
| frame_time UI (previous) | `1797534642-d2cb` | 2026-12-17 | New WhichKey (implemented in core); TreeView keys `-`, `za`, `zM`/`zR`, `/`, `n`/`N`; Button, Slider, Toggle, Panel, ContextPanel, PopupMenu docs |
| Engine editor demo | `1797534591-534c` | 2026-12-17 | Boards refreshed for the new components (WhichKey on the Components board) |
