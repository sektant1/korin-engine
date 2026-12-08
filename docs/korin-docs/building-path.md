# Building Path — Korin Engine Roadmap

Map from empty repo to a small editor-driven 3D engine. Each phase:
**Goal** → **Build** → **Read first** → **Done when** (a visible result in `sandbox`).
Rule: never start a phase until the previous "Done when" is true. Never build a system nobody uses yet. [GEA1 §1.5 layering]

Docs = `docs/00..13`. Book refs: GEA1/GEA2 = Gregory Vol I/II, RTR = Real-Time Rendering 4e.

---

## Phase 0 — Decide & set up (1–2 days)
**Goal:** repo builds an empty exe on your OS, with rules locked in.
**Build:**
- Decide: target OS (doc 02), graphics API (doc 09), math conventions (doc 04). Write the choices into `docs/00-overview.md`.
- CMake skeleton: `core/`, `engine/`, `editor/`, `sandbox/`, `tools/cooker/`, `tests/`, `third_party/`.
- Build configs Debug / Dev / Profile / Shipping + `KR_BUILD_*` macros. [GEA1 §2.2.4]
- Compiler flags: warnings as errors, `-fno-exceptions -fno-rtti`, ASan/UBSan build. [GEA1 §3.2.3.2, §2.4]
- clang-format, clang-tidy, CI (GitHub Actions) building all configs.
- Tiny test runner (own `KR_TEST` macro, ~100 lines).
**Read:** GEA1 ch1 (esp. §1.5), ch2, §3.1–3.3. Doc 00, 01.
**Done when:** CI green on all configs; `sandbox` prints "hello".

## Phase 1 — Platform + core basics (1–2 weeks)
**Goal:** a window that opens, measures time, logs, and asserts.
**Build:**
- Types + platform detect. [doc 02]
- Hi-res timer (u64 ticks). [GEA1 §8.5.3–8.5.4]
- Window + event pump (Win32 and/or X11/Wayland). [GEA1 §8.3.1]
- Log (channels, verbosity, file mirror) + `KR_ASSERT` + `debugBreak`. [GEA1 §10.1, §3.2.3.3]
- Explicit `startUp()/shutDown()` per subsystem, ordered in `main`. [GEA1 §6.1.2]
- File read/write (sync) + path utils. [GEA1 §7.1.1–7.1.2]
**Read:** GEA1 §1.5.5, §7.1, §8.1–8.5, §10.1. Doc 02, 05, 07.
**Done when:** window opens/closes cleanly, title shows FPS + frame ms, log file written, assert breaks in debugger.

## Phase 2 — Memory, containers, strings (1–2 weeks)
**Goal:** stop using `new`/`std::vector` in engine code.
**Build (in order):** allocator interface → linear/stack → pool → aligned → frame + double-buffered frame → general heap (start: wrap malloc with tags, replace later) → `Array`, `Span`, `FixedArray`, `HashMap`, `RingBuffer`, `SlotMap` → `String`, `StringView`, `StringId` (consteval hash). [GEA1 §6.2–6.4]
- Memory tags + leak report at shutdown. [GEA1 §10.9]
**Read:** GEA1 §3.3, §3.5, ch6. Doc 03.
**Done when:** unit tests pass under ASan; leak report empty; micro-bench HashMap vs `std::unordered_map`.
**Pitfall:** don't over-engineer the general heap now. Tagged malloc wrapper is fine until profiling says otherwise.

## Phase 3 — Math (1 week)
**Goal:** tested math lib with fixed conventions.
**Build:** Vec2/3/4, Mat3/4, Quat, Transform, AABB, Sphere, Plane, Ray, Frustum; builders (lookAt, perspective reversed-Z); intersection tests; RNG. [GEA1 ch5, RTR ch4, §22.5–22.14]
**Read:** GEA1 ch5, RTR ch4 + §22.1–22.14. Doc 04. **Remember:** GEA = row vectors, RTR = column vectors. [GEA1 §5.3.4]
**Done when:** every function has tests; convention tests pass (cross(x,y)==z, near→1/far→0).

## Phase 4 — Game loop, clocks, input (1 week)
**Goal:** a proper frame loop driving something interactive.
**Build:** game loop with phases; game clock (pause/scale/step); dt clamp after breakpoints [GEA1 §8.5.5]; fixed-step accumulator; input layers raw → device state → actions → contexts. [GEA1 §8.4–8.5, ch9]
**Read:** GEA1 ch8, ch9. Doc 07.
**Done when:** pressing keys/gamepad drives a value printed on screen title; pause/slow-mo works; mapping comes from a config file (JSON lib allowed). [GEA1 §6.5]

## Phase 5 — RHI: first pixels (2–4 weeks)
**Goal:** GPU draws through your own RHI, not raw API calls in game code.
**Build (milestones):** device + swapchain → clear color → triangle → vertex/index buffers + depth (reversed-Z) → uniform/constant buffer + camera → texture + sampler (load via stb_image *temporarily*, move to cooker in Phase 7) → PSO cache → frames-in-flight + fences. [GEA2 §11.4.7–11.4.9]
- GPU debug: validation layers / debug layer always on in Debug; RenderDoc capture works. [RTR §18.1, GEA2 §12.9.4]
**Read:** RTR ch2–3, GEA2 §11.3–11.4, RTR §4.7. Doc 09.
**Done when:** spinning textured cube with free-fly camera at stable frame time, zero validation errors.
**Pitfall:** don't design the "perfect" RHI first. Write the triangle raw, then extract the abstraction from working code.

## Phase 6 — Debug tooling (1 week)
**Goal:** see inside the engine before it gets big.
**Build:** ImGui integration (own RHI backend for ImGui = good RHI test); debug draw (lines, boxes, spheres, text) [GEA1 §10.2]; CPU profiler scopes + timeline [GEA1 §10.8]; GPU timestamps [RTR §18.3]; console + CVars [GEA1 §10.4, §6.5.3.1]; memory stats panel [GEA1 §10.9]; debug camera + pause [GEA1 §10.5].
**Read:** GEA1 ch10. Doc 05.
**Done when:** overlay shows frame graph, per-scope CPU ms, GPU pass ms, memory per tag; console can change a CVar live.

## Phase 7 — Resources & asset pipeline (2–3 weeks)
**Goal:** runtime loads only cooked binaries; source assets go through a cooker.
**Build:**
- `tools/cooker`: glTF/FBX via assimp or cgltf → own mesh format (tangents, vertex cache order, AABB); PNG → mips → BCn (own encoder or simple first) → own texture format; shaders → SPIR-V/DXIL offline. [GEA1 §7.2.1.4, RTR §16.3–16.6, §6.2]
- Formats: header (magic, version), aligned blobs, load-in-place. [GEA1 §7.2.2.3]
- Resource manager: GUIDs, registry, handles, refcount, post-load GPU upload. [GEA1 §7.2.2]
- Async file I/O thread. [GEA1 §7.1.3]
- Hot reload of textures/shaders in Dev.
**Read:** GEA1 ch7, §1.6, RTR ch16. Doc 08.
**Done when:** sandbox loads a glTF scene (e.g. Sponza) from cooked files; editing a texture on disk updates it live.

## Phase 8 — World / ECS (2–3 weeks)
**Goal:** scene is data: entities, components, systems.
**Build:** entity handles (index + generation) [GEA2 §17.5.3]; component storage (sparse set or archetype); queries; deferred structural changes; Transform hierarchy system; component reflection (fields/offsets/types); world serialization to JSON (dev) and binary (cooked) [GEA2 §17.3]; queued event system [GEA2 §17.8.9].
- Renderer reads `MeshRenderer + WorldTransform` components → render list.
**Read:** GEA2 ch16, ch17 (§17.2, §17.5, §17.6, §17.8). Doc 11.
**Done when:** scene file with 10k entities loads, renders, saves back identical; a system moves objects; events fire between systems.

## Phase 9 — Editor shell (2–4 weeks)
**Goal:** build scenes without editing JSON by hand.
**Build (order):** viewport in ImGui → hierarchy panel → selection (ID-buffer picking [RTR §22.1]) → property grid from reflection → gizmos → undo/redo (command pattern) → save/load → asset browser + reimport → play-in-editor (snapshot/restore). [GEA2 §16.4.1]
**Read:** GEA2 §16.4, GEA1 §1.6.5. Doc 13.
**Done when:** you can make a small level from scratch in the editor, press Play, Stop, and get the original scene back.

## Phase 10 — Renderer: make it look good (ongoing, 1–3 months)
**Goal:** the "artcraft" phase. Each step: reference image, then implement, then compare.
**Build (order):**
1. Linear color + sRGB textures + HDR target + tonemap. [RTR §5.6, GEA2 §12.7.1]
2. Frustum culling + sort keys + instancing. [RTR §19.4, §18.4.5]
3. PBR: GGX + Smith + Schlick, metal/roughness (α = r²). [RTR ch9, GEA2 §12.4]
4. Directional shadow map → PCF → cascades. [RTR §7.4–7.5]
5. IBL: prefiltered cubemap + BRDF LUT + SH irradiance. [RTR §10.3–10.6]
6. Normal mapping (MikkTSpace in cooker). [RTR §6.7]
7. Many lights: clustered forward. [RTR §20.3–20.4]
8. SSAO, bloom, TAA, color grading. [RTR §11.3, §12.2–12.3]
9. Particles, decals, sky/fog. [RTR §13.8, §20.2, ch14]
10. Render graph refactor once pass count hurts.
**Read:** RTR ch5–12, ch18–20; GEA2 ch11–12. Doc 09, 10.
**Done when (per step):** side-by-side with reference (e.g. glTF sample viewer for PBR) looks right; GPU time per pass known.

## Phase 11 — Job system (1–2 weeks, start when the profiler shows a full main thread)
**Goal:** use all cores.
**Build:** atomics + spinlock → thread pool with counters → parallel-for → move ECS systems, culling, command recording to jobs → (later) fibers + job mutex. [GEA1 ch4, §8.6.4]
**Read:** GEA1 ch4 (§4.5–4.9), §8.6, GEA2 §17.7, RTR §18.5. Doc 06.
**Done when:** profiler timeline shows work spread across cores; TSan clean; frame time dropped.

## Phase 12 — Physics (1–2 months)
**Goal:** own collision + rigid bodies.
**Build:** collision world + shapes → broad phase (SAP or AABB tree) → narrow phase (sphere, box SAT, GJK) → raycasts/queries → rigid bodies (fixed step, velocity Verlet / semi-implicit Euler) → impulses + friction → constraints → sleeping. Debug-draw everything. [GEA2 ch14]
**Read:** GEA2 ch14, RTR ch22. Doc 12.
**Done when:** stack of 10 boxes rests stably; character controller walks on a mesh via queries.

## Phase 13 — Animation (1–2 months)
**Build:** skeleton + clip import in cooker → sampling + lerp → GPU skinning → blending (cross-fade, 1D/2D blend) → additive → state machine → two-bone IK → compression. [GEA2 ch13]
**Read:** GEA2 ch13, RTR §4.4. Doc 12.
**Done when:** character walks/runs/idles with smooth blends driven by input.

## Phase 14 — Audio (2–4 weeks)
**Build:** platform output thread + ring buffer → WAV decode → voices + mixer + buses → 3D attenuation/pan → streaming music. [GEA2 ch15]
**Read:** GEA2 ch15. Doc 12.
**Done when:** footsteps positioned in 3D, music streams, volume per bus in ImGui.

## Phase 15 — Gameplay & polish (open-ended)
Scripting (own VM or Lua) [GEA2 §17.9], game flow state machine [GEA2 §17.10], world streaming [GEA2 §17.4.3], save games [GEA2 §17.4.5], shipping build + pack files [GEA1 §7.1.1.3]. Make a small game in `sandbox` — that is the real test of the engine.

---

## Dependency graph (short)
```
0 setup → 1 platform → 2 memory → 3 math → 4 loop/input → 5 RHI
5 → 6 debug tools → 7 assets → 8 ECS → 9 editor
8 → 10 renderer polish | 11 jobs | 12 physics | 13 anim | 14 audio  (any order)
all → 15 game
```

## Habits for every phase
- Read the cited sections **before** coding; take your own notes.
- Tests for core code; sanitizers in CI.
- Profile before optimizing. [RTR §18.2]
- Small commits; one feature per branch.
- Keep `sandbox` runnable at all times.
- When a doc rule turns out wrong for you, change the doc — docs follow the engine, not the other way around.

Time estimates assume part-time solo work and are rough guesses, not from the books.
