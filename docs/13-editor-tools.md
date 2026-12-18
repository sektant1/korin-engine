# 13 — Editor & Tools (`editor/`, `tools/`)

Refs: GEA1 §1.6, GEA2 §16.4, GEA2 §12.9, GEA1 ch10.

## Tool architecture options [GEA1 §1.6.5]
| Option | Idea |
|---|---|
| Separate standalone tools | editor is its own app talking to files |
| Tools built on the engine | editor links the runtime libs (Unreal-style) |
| Editor inside the game | toggle editor mode in running game |
Suggestion: editor = separate executable linking `core` + `engine`. Sandbox links the same libs without editor code. Runtime never depends on editor.

## Editor UI (`ui/`, decided 2026-12-18)
The editor's interface is `korin::ui` ([`ui/README.md`](../ui/README.md)): a vim-modal, text-grid UI in the
frame_time look ([`ui/docs/design-guide/design-guide.md`](../ui/docs/design-guide/design-guide.md)) — split
windows, modal keys, one `:` command registry shared with the `~` console, Lua config, embedded Neovim
for text panels. It is consumed like Dear ImGui: the editor owns window, device and swapchain; `ui/`
returns draw data. Dear ImGui is still used, but only inside inspector panels (`korin::ui_imgui`),
never for layout.
- Every editor action is a `ui` command (`:` + console + menu + keymap share one registry), which is
  also the hook for undo and scripting (rule below).
- Until `core/platform` and `engine/rhi` exist, `korin::ui_app` (SDL3 + Vulkan) hosts both the standalone
  `korin_ui_sandbox` and `korin_editor`, with `korin::ui_imgui_host` for the inspector's Dear ImGui.
  Phase 9 replaces it with Korin's own window and RHI behind the same backends.
- `korin_editor` follows the engine rules (no exceptions, no RTTI) though `ui/` modules it links use
  exceptions inside: a window or GPU startup failure in `korin::ui_app` ends the process with its
  message. Without the UI modules it builds a stub that says which options to turn on.

## Editor features (in rough build order) [GEA2 §16.4.1]
1. Viewport rendering the world into a texture shown in ImGui window; editor camera (fly/orbit). [GEA2 §16.4.1.2–16.4.1.3]
2. Scene hierarchy panel + selection (GPU picking via ID buffer or ray vs AABB). [GEA2 §16.4.1.4, RTR §22.1]
3. Property grid driven by component reflection. [GEA2 §16.4.1.6]
4. Gizmos: translate/rotate/scale, snapping, align. [GEA2 §16.4.1.7]
5. Save/load world chunks (JSON in dev, cooked binary for runtime). [GEA2 §16.4.1.9]
6. Undo/redo: command pattern, every edit is a reversible command.
7. Asset browser + import settings + reimport button. [GEA2 §16.4.2]
8. Play-in-editor: snapshot world → run → restore. [GEA2 §16.4.1.10]
9. Layers, special object types (lights, triggers, spawn points). [GEA2 §16.4.1.5, §16.4.1.8]
10. Material editor (later). [GEA2 §12.9.2]
11. World-gen panel (target game, doc 00): seed + noise/biome params as live CVars, regenerate chunks around the camera on change, 2D height/biome map preview. The world is generated, so this matters more than level placement.

## Cooker (`tools/cooker`)
Command-line, deterministic, incremental. See doc 08. Editor calls it in-process or as subprocess.

## Rules
- Editor-only data never leaks into runtime formats.
- Every editor action goes through the same commands (undo + scripting + tests).
- Rapid iteration = top priority: hot reload assets, shaders, and later game code. [GEA2 §16.4.1.10]

