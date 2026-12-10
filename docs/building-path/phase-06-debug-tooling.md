# Phase 6 — Debug tooling (1 week)

> **Folders:** `core/debug`, `core/config`, `engine/debug`, `engine/render/imgui` · **Needs:** Phase 5 · **Unlocks:** sane development of everything after
> **Docs:** [05 debug/log/profile/config](../05-debug-log-profile.md)

## Goal
See inside the engine before it gets big: overlay, debug draw, profiler, console, memory stats.

## Why now
From here systems get complex (assets, ECS, physics). Without visibility you debug with printf. ImGui's backend is also a great second consumer of your RHI.

## Concepts — be able to explain
- [ ] Immediate-mode UI: how ImGui builds draw lists each frame; its RHI needs (vtx/idx buffers, scissor, one texture). 
- [ ] Debug draw as a queued, thread-safe, depth-tested/untested line list. [GEA1 §10.2]
- [ ] Instrumented vs sampling profilers; scoped markers; per-thread ring buffers. [GEA1 §10.8]
- [ ] GPU timestamp queries + latency (read N frames later). [RTR §18.3]
- [ ] CVars: typed, flags, registration without static-init problems. [GEA1 §6.5.3.1]
- [ ] CPU-bound vs GPU-bound and how to tell. [RTR §18.2]

## Tasks
**M1 — ImGui**
- [ ] ImGui integration with **own RHI backend** (font texture, dynamic buffers, scissor). 
- [ ] Input routing: if `WantCaptureMouse/Keyboard`, game input ignores it. [doc 07]
- [ ] Toggleable overlay (F1).

**M2 — debug draw**
- [ ] `drawLine/Cross/Sphere/AABB/Axes/Frustum/Text3D` with color, duration, depthTest. [GEA1 §10.2.1]
- [ ] Callable from any thread; one batched draw per frame.

**M3 — profiling**
- [ ] `KR_PROFILE_SCOPE("name")` → per-thread ring buffer of begin/end ticks. [GEA1 §10.8.1.1]
- [ ] Frame graph (last ~300 frames) + hierarchical scope table + timeline view.
- [ ] GPU timestamps per pass, read back with N-frame delay. [RTR §18.3]
- [ ] Freeze / capture frame button.

**M4 — console, CVars, stats**
- [ ] CVar registry (bool/int/float/string, flags: saved, cheat, read-only), load/save. [GEA1 §6.5.3.1]
- [ ] Console: commands by name, autocomplete, history. [GEA1 §10.4]
- [ ] Memory panel: per-tag current/peak/count from Phase 2. [GEA1 §10.9]
- [ ] Debug camera detached from game camera + pause/step buttons. [GEA1 §10.5]
- [ ] Screenshot (backbuffer readback → BMP/PNG). [GEA1 §10.7]

## Learn
**Read first (books):** GEA1 ch10, §6.5; RTR §18.1–18.3. Doc 05.

**Online**
- Dear ImGui wiki + `imgui_demo.cpp` (read the demo source — best docs). "Rendering backends" section for writing your own.
- Omar Cornut — "Dear ImGui" README FAQ (input capture, DPI).
- Casey Muratori — Handmade Hero debug-system episodes (instrumented profiler from scratch, ~days 176–250).
- Bartosz Taudul — *Tracy* profiler manual (PDF) — read design: lock-free per-thread queues, zones, GPU zones.
- *Quake III* source `qcommon/cvar.c` (id Software, GPL) — classic CVar design.
- Bruce Dawson — ETW / xperf articles (Windows); Brendan Gregg — `perf` examples (Linux).

**Code to read**
- *im3d* (John Chapman) — immediate-mode 3D debug draw / gizmos.
- *Remotery*, *microprofile*, *Tracy* client — how scoped markers are stored.

## Definition of Done
- [ ] Overlay shows frame-time graph, per-scope CPU ms, GPU ms per pass, memory per tag.
- [ ] Console changes a CVar live (e.g. `r.vsync 0`); saved CVars persist across runs.
- [ ] Debug draw visible from gameplay code and from a worker thread (once jobs exist; for now any thread).
- [ ] Debug camera + pause/step work while game camera stays put.
- [ ] Profiler overhead measured: < 0.1 ms/frame with ~200 scopes.
- [ ] ImGui renders through your RHI with zero validation errors.

## Verify
- Add a `sleep(5ms)` scope → shows ~5 ms in the table.
- Compare your GPU timings with RenderDoc/Nsight for one pass (same order of magnitude).

## Pitfalls
- ImGui calls scattered in engine core → keep debug UI in `engine/debug` / editor, behind a flag.
- Profiler storing strings per event → store pointer to static string / StringId.
- Reading GPU timestamps the same frame → stall.
- Debug draw allocating per call → use frame allocator.

## Stretch
- Remote profiler viewer (socket), or export to Chrome trace JSON (`chrome://tracing` / Perfetto).
- Live CVar tweak from config file watcher.
- Crash report with last N frames of profiler data.

## Notes / decisions log
- _Profiler output format: —_

---
[← phase-05-rhi-first-pixels.md](phase-05-rhi-first-pixels.md) · [Index](README.md) · [phase-07-resources-asset-pipeline.md →](phase-07-resources-asset-pipeline.md)
