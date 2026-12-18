# Building Path — Korin Engine Roadmap (hub)

Map from empty repo to a small editor-driven 3D engine — and a small game made with it: a Minecraft-like voxel sandbox
(procedurally generated, chunked 3D block world). Target game and what it asks of each system: [doc 00 "Target game"](../00-overview.md#target-game).
Use this page as the index: **what to do next, where to learn it, how to know it's done.**

Rules:
- Never start a phase until the previous **Definition of Done** is true. Never build a system nobody uses yet. [GEA1 §1.5 layering]
- Every phase ends with something visible in `sandbox`.
- Docs follow the engine: when a rule turns out wrong, change the doc.

Design docs = [`docs/00..14`](../00-overview.md). Book refs: **GEA1/GEA2** = Gregory, *Game Engine Architecture* 4e Vol I/II; **RTR** = *Real-Time Rendering* 4e.

---

## Progress tracker
Update the status column as you go (`todo` / `doing` / `done`).

| # | Phase | Est. | Status | Main output (DoD in one line) | Design docs |
|---|---|---|---|---|---|
| 0 | [Decide & set up](phase-00-decide-set-up.md) | 1–2 d | done | CI green on all configs, `sandbox` prints hello | 00, 01, 14 |
| 1 | [Platform + core basics](phase-01-platform-core-basics.md) | 1–2 w | todo | Window + FPS in title + log file + assert breaks | 02, 05, 07 |
| 2 | [Memory, containers, strings](phase-02-memory-containers-strings.md) | 1–2 w | todo | Allocators + containers tested under ASan, empty leak report | 03 |
| 3 | [Math](phase-03-math.md) | 1 w | todo | Every function tested, convention tests pass | 04 |
| 4 | [Game loop, clocks, input](phase-04-game-loop-clocks-input.md) | 1 w | todo | Input actions from config drive a value; pause/slow-mo | 07 |
| 5 | [RHI: first pixels](phase-05-rhi-first-pixels.md) | 2–4 w | todo | Textured spinning cube, free cam, zero validation errors | 09 |
| 6 | [Debug tooling](phase-06-debug-tooling.md) | 1 w | todo | Overlay: CPU/GPU timings, memory per tag, live CVars | 05 |
| 7 | [Resources & asset pipeline](phase-07-resources-asset-pipeline.md) | 2–3 w | todo | Sponza from cooked files; live texture reload | 08 |
| 8 | [World / ECS](phase-08-world-ecs.md) | 2–3 w | todo | 10k-entity scene load → render → save identical | 11 |
| 9 | [Editor shell](phase-09-editor-shell.md) | 2–4 w | todo | Build a level in editor, Play/Stop restores scene | 13 |
| 10 | [Renderer: make it look good](phase-10-renderer-make-it-look-good.md) | 1–3 m | todo | PBR + shadows + IBL + many lights + post, matched to references | 09, 10 |
| 11 | [Job system](phase-11-job-system.md) | 1–2 w | todo | Work spread over cores, TSan clean, frame time down | 06 |
| 12 | [Physics](phase-12-physics.md) | 1–2 m | todo | 10-box stack stable; character controller on mesh | 12 |
| 13 | [Animation](phase-13-animation.md) | 1–2 m | todo | Character walk/run/idle blended by input | 12 |
| 14 | [Audio](phase-14-audio.md) | 2–4 w | todo | 3D footsteps, streamed music, bus volumes | 12 |
| 15 | [Gameplay & polish](phase-15-gameplay-polish.md) | open | todo | Voxel sandbox playable; shipping build runs on a clean machine | 11, 08 |

Time estimates assume part-time solo work and are rough guesses, not from the books.

## Dependency graph
```
0 setup → 1 platform → 2 memory ──┐
                     → 3 math ────┴→ 4 loop/input → 5 RHI → 6 debug tools → 7 assets → 8 ECS → 9 editor
8/9 → 10 renderer polish | 11 jobs | 12 physics | 13 anim | 14 audio   (any order; see notes)
all → 15 game
```
Notes on the "any order" block:
- **11 jobs** — start when the profiler shows a full main thread. 14 audio wants its SPSC queue.
- **12 physics** before **13 anim** if you want foot IK on ground / ragdolls.
- **13 anim** before **14 audio** if footsteps come from anim events.
- Voxel target game: **11 jobs** tends to come early (chunk generation + meshing fill the main thread fast); **12 physics** can center on AABB-vs-voxel collision + character controller; **13 anim** stays small (mobs, first-person arm).

---

## How each phase file is laid out
Every `phase-XX-*.md` uses the same sections, so you can scan any of them the same way:

| Section | What it gives you |
|---|---|
| Header block | folders touched, what it needs, what it unlocks, linked design docs |
| **Goal** / **Why now** | the one-line outcome and why it sits at this point in the order |
| **Concepts — be able to explain** | self-check list; if you can't explain one, read its ref before coding |
| **Tasks** | ordered checklist split into milestones (M1, M2, …) with book refs |
| **Sketch** | small API shape to aim for (not final code) |
| **Learn** | books (read first) → online articles/talks → code to read (reference only) |
| **Definition of Done** | checkboxes; all must be true before moving on |
| **Verify** | concrete tests / commands / scenes that prove the DoD |
| **Pitfalls** | common traps for that system |
| **Stretch** | optional, after DoD or revisit later |
| **Notes / decisions log** | your space: choices, numbers (before/after), links found |

## Working loop per phase
1. Read the phase file top to bottom; tick **Concepts** you already know.
2. Read the **Read first** book sections + linked design doc; take notes in the phase's log.
3. Do **Tasks** milestone by milestone, one branch per milestone, `sandbox` runnable after each.
4. Run **Verify**; tick **Definition of Done**; update the tracker above.
5. Write what surprised you in **Notes**; fix design docs that turned out wrong.

## Habits for every phase
- Read the cited sections **before** coding; take your own notes.
- Tests for core code; sanitizers in CI (ASan/UBSan always, TSan from Phase 11).
- Profile before optimizing. [RTR §18.2]
- Small commits; one feature per branch.
- Keep `sandbox` runnable at all times.
- Record numbers (frame ms, memory, load times) before and after big changes.

---

## Library — sources used across phases
Bought/free books and sites that show up in many phases. Per-topic links live in each phase's **Learn** section.

**Books (core)**
- Jason Gregory — *Game Engine Architecture* 4e, Vol I & II (GEA1/GEA2). The spine of this roadmap.
- Akenine-Möller et al. — *Real-Time Rendering* 4e (RTR) + realtimerendering.com resources page.
- Christer Ericson — *Real-Time Collision Detection* (math, culling, physics).
- Robert Nystrom — *Game Programming Patterns* (free at gameprogrammingpatterns.com).
- Richard Fabian — *Data-Oriented Design* (free at dataorienteddesign.com/dodbook).

**Courses / series**
- Casey Muratori — *Handmade Hero* (platform layer, renderer, debug system, from scratch).
- *learnopengl.com*, *vkguide.dev* (graphics API side).
- Glenn Fiedler — gafferongames.com (timestep, physics, networking).

**Blogs worth following**
- Fabian Giesen (fgiesen), Arseny Kapoulkine (zeux.io), Matt Pettineo (therealmjp), Jeff Preshing (preshing.com), Andre Weissflog (floooh), Daniel Holden (theorangeduck), Erin Catto (box2d.org), Bruce Dawson (randomascii), Nathan Reed (reedbeta).

**Reference code to read (don't link, learn from)**
- *sokol* (floooh), *Dear ImGui*, *meshoptimizer*, *EnTT* / *flecs*, *Box2D* / *Jolt*, *ozz-animation*, *miniaudio*, *enkiTS*, *Wicked Engine*, id Software GPL releases (Quake, Doom 3).

**Voxel / target game** (doc 00 "Target game"; per-phase picks live in each **Learn**)
- Mikola Lysenko — 0fps.net: "Meshing in a Minecraft Game" (2012, + part 2), "Ambient occlusion for Minecraft-like worlds" (2013).
- Henrik Kniberg — "Reinventing Minecraft world generation" (JFokus 2022 talk, ~50 min): noise → splines → 3D density → caves → biomes.
- Ken Perlin — "Improving Noise" (SIGGRAPH 2002); Stefan Gustavson — "Simplex noise demystified" (2005).
- Amit Patel — "Making maps with noise functions" (redblobgames.com); Inigo Quilez — "fBm" and "domain warping" articles (iquilezles.org).
- Ben Arnold (Seed of Andromeda) — "Fast Flood Fill Lighting in a Blocky Voxel Game", pt 1–2 (original site gone → web archive).
- Amanatides & Woo — "A Fast Voxel Traversal Algorithm for Ray Tracing" (Eurographics 1987).
- Minecraft Wiki — "Chunk format", "Region file format", "Light" pages (data layouts, not code).
- Code to read: *Craft* (Michael Fogleman, small C voxel game), *Luanti* (ex-Minetest, full C++ voxel engine), *binary-greedy-meshing* (Erik Johansson, C), *FastNoiseLite* (Jordan Peck), *OpenSimplex2* (KdotJPG).

Link check: titles + authors are stable; if a URL moved, search the title.

---

## Related files
- [`../00-overview.md`](../00-overview.md) — layer map, allowlist, open decisions.
- [`../01-coding-rules.md`](../01-coding-rules.md), [`../14-cpp-style.md`](../14-cpp-style.md) — rules every phase follows.
- `../korin-docs/building-path.md` — older single-file version of this roadmap (kept for history; this folder is the source of truth).
