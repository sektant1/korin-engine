# 13 — Editor & Tools (`editor/`, `tools/`)

Refs: GEA1 §1.6, GEA2 §16.4, GEA2 §12.9, GEA1 ch10.

## Tool architecture options [GEA1 §1.6.5]
| Option | Idea |
|---|---|
| Separate standalone tools | editor is its own app talking to files |
| Tools built on the engine | editor links the runtime libs (Unreal-style) |
| Editor inside the game | toggle editor mode in running game |
Suggestion: editor = separate executable linking `core` + `engine`, using ImGui. Sandbox links the same libs without editor code. Runtime never depends on editor.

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

