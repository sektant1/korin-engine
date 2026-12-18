# Phase 15 — Gameplay & polish (open-ended)

> **Folders:** `sandbox/` (the game), `engine/world` (scripting, flow, streaming), `tools/` (packaging) · **Needs:** all previous · **Unlocks:** a shippable small game
> **Docs:** [11 gameplay/world](../11-gameplay-world.md), [08 world data/saves](../08-resource-assets.md)

## Goal
Make the target game — a small Minecraft-like voxel sandbox — in `sandbox`: the real test of the engine. Ship a build someone else can run.

## Why now
Only a real game finds the missing features, wrong abstractions and slow paths. Engine work from here is driven by game needs.

## Concepts — be able to explain
- [ ] Data-definition vs runtime scripting; binding native functions safely. [GEA2 §17.9]
- [ ] Game flow as a top-level state machine. [GEA2 §17.10]
- [ ] Level loading styles: single load, air locks, full streaming. [GEA2 §17.4.1–17.4.3]
- [ ] Save games: checkpoint vs save-anywhere; serialize only dynamic state; versioning. [GEA2 §17.4.5]
- [ ] Pack files, shipping config, startup without dev tooling. [GEA1 §7.1.1.3]
- [ ] Game feel: input latency, juice, feedback loops.

## Tasks
**M1 — scope the game**
- [ ] One-page design of the voxel sandbox (doc 00 "Target game"): core loop (explore → break → collect → place), world gen features for v1 (terrain, caves, trees, a few biomes), first-playable scope ≤ 4 weeks. Write it in `sandbox/DESIGN.md`.
- [ ] List engine features it needs; anything missing becomes a task here.

**M2 — gameplay foundation**
- [ ] Game flow state machine: boot → menu → load → play → pause → unload. [GEA2 §17.10]
- [ ] Scripting: pick **one** — Lua (3rd-party exception), own small VM, or hot-reloaded C++ DLL. [GEA2 §17.9.3–17.9.4]
- [ ] Bindings: entity handles, spawn/destroy, events send/receive, timers. [GEA2 §17.9.5]
- [ ] Gameplay systems: block break/place, inventory + hotbar, item drops/pickups, health/damage, simple mob AI (state machine + voxel raycasts).

**M3 — world & saves**
- [ ] Chunk streaming around the player: generate/load/unload by radius, no hitches when flying. [GEA2 §17.4.3, doc 11]
- [ ] Save/load world (versioned): seed + modified chunks in region files + player state; periodic autosave. [GEA2 §17.4.5, doc 08]

**M4 — UI & polish**
- [ ] Game UI (not ImGui): text (SDF fonts), menus, HUD. [RTR §15.5]
- [ ] Settings menu (resolution, vsync, volume, bindings) → CVars.
- [ ] Juice: camera shake, hit-stop, particles, sound feedback.

**M5 — ship**
- [ ] Shipping config: no asserts/logs/profiler, pack file, no editor deps.
- [ ] Packaging script: exe + pack + license files → zip.
- [ ] Test on a clean machine / clean user; crash reporter writes a file.
- [ ] Startup time and memory budget measured.

## Learn
**Read first (books):** GEA2 §17.4, §17.9–17.10; GEA1 §7.1.1.3. Doc 11.

**Online**
- Robert Nystrom — *Crafting Interpreters* (craftinginterpreters.com) — build a scripting language + VM (clox).
- Roberto Ierusalimschy — *Programming in Lua* + Lua C API reference manual (if Lua).
- Robert Nystrom — *Game Programming Patterns*: "State", "Type Object", "Bytecode", "Subclass Sandbox".
- Steve Swink — *Game Feel* (book). Martin Jonasson & Petri Purho — "Juice it or lose it" (talk, 2012).
- Jan Willem Nijman — "The art of screenshake" (Vlambeer talk, 2013).
- Valve — Steamworks docs (if you ever ship on Steam): depots, builds.
- Insomniac / Naughty Dog GDC talks on streaming (search "GDC open world streaming").
- Henrik Kniberg — "Reinventing Minecraft world generation" (JFokus 2022 talk): terrain shaping with splines, 3D density, cheese/spaghetti caves, multi-noise biomes.
- Minecraft Wiki — "Chunk format" + "Region file format": palette + bit-packed block storage, region header with chunk offsets (save design reference).

**Code to read**
- *Quake* / *Doom 3* source (id Software, GPL) — game flow, save games, scripting.
- *Lua* source (small, clean C) — if building your own VM, compare with it.
- *Luanti* (ex-Minetest, C++) — full voxel game engine: map storage, chunk streaming, mapgen, Lua modding. *Craft* (Michael Fogleman) — minimal complete voxel game in C.

## Definition of Done
- [ ] A small game is playable start → finish with menu, one level, win/lose, save/load.
- [ ] Shipping build runs on a machine without dev tools; only cooked + packed data.
- [ ] Stable frame time at target on your hardware; no leaks after 30 min.
- [ ] Someone else played it and you wrote down their feedback.
- [ ] List of engine pain points → issues for the next iteration.

## Verify
- Clean-machine test (VM or other PC). Run the 30-min soak with memory stats.
- Save in v1, load in v1+ (version migration).

## Pitfalls
- Scope creep: the game is a test harness, not a magnum opus.
- Writing a scripting language before the game needs one — C++ gameplay first is fine.
- Engine refactors mid-game without need. Note it, finish the game, refactor after.
- Save format with no version field.

## Stretch
- Networking (client/server, snapshot interpolation — Glenn Fiedler's networking series).
- Mod support via scripts + pack mounting.
- Second game in a different genre to stress other systems.

## Notes / decisions log
- _Game idea: —_
- _Scripting choice: —_

---
[← phase-14-audio.md](phase-14-audio.md) · [Index](README.md)
