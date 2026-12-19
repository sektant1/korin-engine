# Phase 9 — Editor shell (2–4 weeks)

> **Folders:** `editor/` · **Needs:** Phase 6, 7, 8 · **Unlocks:** fast content iteration for Phase 10–15
> **Docs:** [13 editor/tools](../13-editor-tools.md), [11 world](../11-gameplay-world.md)

## Goal
Build scenes without editing JSON by hand; press Play, Stop, get the original scene back.

## Why now
From Phase 10 on you need many test scenes (lighting, physics stacks, anim). A minimal editor pays for itself fast — and it stress-tests reflection, serialization and RHI.

## Concepts — be able to explain
- [ ] Tool architectures: standalone, built on engine, in-game. [GEA1 §1.6.5]
- [ ] Render-to-texture viewport inside ImGui (docking).
- [ ] Picking: GPU ID buffer vs CPU ray vs AABB. [RTR §22.1, GEA2 §16.4.1.4]
- [ ] Gizmo math: ray vs axis/plane, screen-space scale, snapping. [GEA2 §16.4.1.7]
- [ ] Command pattern for undo/redo; merging continuous edits (drag).
- [ ] Play-in-editor: snapshot via serializer, run, restore. [GEA2 §16.4.1.10]
- [ ] Editor-only data must never leak into runtime formats. [doc 13 rules]

## Tasks (in order)
- [ ] **M1** (shell done 2026-12-18; viewport and camera wait for Phase 5) Editor exe links `core` + `engine` + `korin::ui_editor` (doc 13 "Editor UI"); `ui` split layout instead of ImGui docking; viewport renders world to a texture shown in the ui GameView; fly/orbit camera. [GEA2 §16.4.1.2–16.4.1.3]
- [ ] **M2** Hierarchy panel (tree from `Parent`), create/delete/reparent entities.
- [ ] **M3** Selection: ID-buffer picking (render entity index to R32_UINT target, read back pixel). Outline/highlight selected.
- [ ] **M4** Property grid generated from reflection (Vec3, Quat as Euler, Color, enums, asset refs). [GEA2 §16.4.1.6]
- [ ] **M5** Gizmos translate/rotate/scale, local/world, snapping. [GEA2 §16.4.1.7]
- [ ] **M6** Undo/redo: every edit is a command; drag merges into one command.
- [ ] **M7** Save/load scene (JSON); dirty flag + "unsaved changes" prompt in UI (not OS dialog).
- [ ] **M8** Asset browser: list by type, thumbnails (later), drag into scene, reimport button → cooker. [GEA2 §16.4.2]
- [ ] **M9** Play-in-editor: snapshot → run game systems → Stop restores.

## Learn
**Read first (books):** GEA2 §16.4, GEA1 §1.6. Doc 13.

**Online**
- Dear ImGui wiki: "Docking", "Multi-viewports", "Image loading and displaying" (for render-to-texture).
- Robert Nystrom — *Game Programming Patterns*: "Command" (undo/redo).
- *ImGuizmo* README (Cedric Guillemet) — gizmo UX reference.
- Niklas Gray — "The Story behind The Truth: Designing a Data Model" (Our Machinery blog; may need web archive) — undo, prefabs, data model for editors.
- Sean Barrett / misc — "Editor tooling" talks: e.g. "Insomniac's editor" GDC talks (search Insomniac Games GDC tools).
- World-gen panel (target game): Amit Patel — "Making maps with noise functions" (redblobgames.com) — interactive param tweaking; Henrik Kniberg — "Reinventing Minecraft world generation" (JFokus 2022) — which knobs a world generator exposes.

**Code to read**
- *Hazel* (TheCherno) editor panels; *Wicked Engine* editor; *Lumix Engine* editor (ImGui-based, compact, undo commands).
- *ImGuizmo* `ImGuizmo.cpp` (math of gizmos).

## Definition of Done
- [ ] Build a small level from scratch in the editor (≥ 20 entities, hierarchy, materials) without touching JSON.
- [ ] Undo/redo every operation, including gizmo drags and reparenting, 50 levels deep.
- [ ] Play → move things → Stop → scene identical to before Play (diff serialized output).
- [ ] Picking selects the correct entity for overlapping objects.
- [ ] Reimport changes an asset live in the viewport.
- [ ] Sandbox still builds and runs **without** linking any editor code.

## Verify
- Automated: script that executes N random commands, undoes all, compares with original serialization.
- Grep runtime targets for editor includes (should be none).

## Pitfalls
- Editor state stored inside components → leaks into runtime/saves.
- Edits that bypass the command system → undo breaks silently.
- Reading back the ID buffer synchronously → stall; read 1–2 frames later.
- ImGui IDs colliding in property grid (use `PushID` per field/entity).

## Stretch
- Multi-select + multi-edit; copy/paste entities.
- Prefabs; scene templates.
- Material editor / graph. [GEA2 §12.9.2]
- Game-code hot reload (DLL) while editor runs.
- World-gen panel (target game): seed + noise params as CVars, live chunk regeneration around the camera, height/biome map preview. [doc 13]

## Notes / decisions log
- 2026-12-18: editor UI = `ui/` (ex vim-korin, history merged). Hierarchy, inspector, console, file explorer, keymaps and layouts already exist there; M1–M2 wire them to the engine instead of building them in ImGui.
- 2026-12-18: M1 shell. `korin_editor` = engine + `korin::ui_editor` on `korin::ui_app`, layout hierarchy
  | game view | inspector (Dear ImGui via `korin::ui_imgui_host`), `--screenshot` test labelled `gpu`.
  Stand-ins until their phases: `editor/src/scene.h` (Phase 8 World) and a CPU ground-grid image in
  the game view (Phase 5 renderer). Still to do for M1: render the world to the texture, fly/orbit
  camera.
- _Picking: ID buffer or CPU ray? —_

---
[← phase-08-world-ecs.md](phase-08-world-ecs.md) · [Index](README.md) · [phase-10-renderer-make-it-look-good.md →](phase-10-renderer-make-it-look-good.md)
