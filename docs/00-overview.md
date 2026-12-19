# 00 — Engine Overview & Layer Map

Refs: GEA1 = *Game Engine Architecture 4e, Vol I*; GEA2 = *Vol II*; RTR = *Real-Time Rendering 4e*.
Docs are summaries + rules in my own words. Go read the cited section before writing each module.

## Target game
Korin is a general 3D engine, but its feature priorities come from **one game**: a Minecraft-like voxel sandbox —
3D block world, procedurally generated from a seed, unbounded in X/Z, built from chunks, editable by the player.
When two designs are otherwise equal, pick the one that serves this game. What it asks of each layer:

| Need | Where | Doc |
|---|---|---|
| Seedable stateless noise (Perlin/simplex, fBm), integer grid math (`floorDiv`/`floorMod` for negative coords) | `core/math` | 04 |
| Chunk generation + chunk meshing as jobs — the main parallel workload | `core/jobs` | 06 |
| Save = seed + player-modified chunks only, compressed into region files; block registry as cooked data | `engine/resource` | 08 |
| Chunk meshing (culled faces → greedy), packed vertices, block texture array, per-chunk culling | `engine/render` | 09 |
| Voxel light (sky + block light flood fill), per-vertex AO, distance fog | `engine/render` | 10 |
| Terrain = chunk grid in its own module, not ECS entities; chunk streaming around the player | `engine/world` | 11 |
| Entity AABB vs voxel grid collision; voxel raycast (DDA) for block pick/place | `engine/physics` | 12 |

## The one rule
Layers depend **downward only**. Lower layer never includes/calls a higher one. Cycle = bug in the design, not in the code. [GEA1 §1.5]
Callbacks/events/interfaces are how a lower layer talks "up" without knowing who listens.

## Layers (bottom → top)

| # | Layer | Folder | Contents | Doc |
|---|-------|--------|----------|-----|
| 0 | Platform/OS/drivers | (external) | Win32/X11/Wayland/Cocoa, GPU driver, 3rd-party SDKs | 02 |
| 1 | Platform independence | `core/platform` | window, file I/O, timer, threads, atomics, dynlib, platform detect | 02 |
| 2 | Core systems | `core/` | asserts, log, memory/allocators, containers, strings/ids, math, RNG, config, profiling | 01,03,04,05 |
| 3 | Concurrency | `core/jobs` | thread pool, job system, sync primitives | 06 |
| 4 | Runtime services | `engine/` | game loop, clocks, input, resource manager, file streaming | 07,08 |
| 5 | Low-level renderer (RHI) | `engine/rhi` | device, buffers, textures, pipelines, command lists | 09 |
| 6 | Scene renderer | `engine/render` | culling, sorting, render passes, materials, lighting, post | 09,10 |
| 7 | Simulation systems | `engine/physics`, `anim`, `audio` | collision, rigid bodies, skeletons/skinning, mixer | 12 |
| 8 | Gameplay foundation | `engine/world` | ECS / object model, handles, events, world chunks, serialization, scripting | 11 |
| 9 | Tools | `ui/`, `editor/` | editor UI library (`korin::ui*`), world editor, asset browser, asset cooker | 13 |
| 10 | Game | `sandbox/` | game-specific code, test scenes | — |

Mapping source: runtime component diagram and walk-through [GEA1 §1.5.1–1.5.16], tool side [GEA1 §1.6].

## Third-party allowlist (everything else hand-written)
- Dear ImGui (editor + in-game debug UI)
- JSON parser (e.g. nlohmann/json, simdjson) — config + editor-side asset metadata
- Model import (assimp / cgltf / tinygltf) — **offline cooker only**, never in runtime
- Image decode (stb_image) — cooker only
- Graphics API headers/loaders (Vulkan SDK / volk, D3D12 headers, GL loader like glad)
- OS SDKs
- **Editor UI only (`ui/`, tools side, never linked by runtime targets):** FreeType (glyph rasterizing),
  SDL3 and GLFW (platform backends + standalone app helper), Lua 5.4 + sol2 (`init.lua` config),
  msgpack-c (embedded Neovim RPC), doctest (ui unit tests), stb_image_write (screenshots),
  JetBrains Mono NL font (OFL). Each sits in one `ui/` module behind its own header.
Rule: wrap every 3rd-party lib behind an engine header so swap is one file. [GEA1 §1.5.5]

## Decisions (Phase 0, 2026-12-11)
| Decision | Pick | Why / notes | Doc |
|---|---|---|---|
| Target OS | **Linux + Windows** | Dev box is Linux; two backends keep the platform layer honest. CI builds both. | 02 |
| Graphics API | **Vulkan 1.3** | Runs on both targets; dynamic rendering + sync2 + descriptor indexing. Used from Phase 5. | 09 |
| Math conventions | **RH, column vectors (`M * v`), column-major storage, Y-up, clip depth 0..1 with reversed-Z, radians** | Matches glTF + Vulkan; doc 04 defaults. Formulas from GEA (row vectors) must be transposed. | 04 |
| Compilers | **clang 18 + gcc 13 (Linux), MSVC 2022 (Windows)** | Three front-ends catch more bugs; clang is the daily driver (clangd, sanitizers). | 01 |
| Build system | **CMake ≥ 3.25 + Ninja, `CMakePresets.json`** | One preset per OS × compiler × config, e.g. `linux-clang-debug`. | 01 |
| Build configs | **Debug / Dev / Profile / Shipping** → `KR_BUILD_DEBUG/DEV/PROFILE/SHIPPING` | Shipping uses LTO when the toolchain supports it. | 01 |
| Exceptions / RTTI | **Off** everywhere in Korin targets | Set by the `korin_build_settings` interface target. | 01 |
| Third-party folder | **`vendor/`** | Allowlist below; never gets Korin's warning flags. | 00 |
| Editor UI (2026-12-18) | **`ui/`: the vim-modal frame_time UI (ex vim-korin), history merged** | Editor panels, console and commands come from `korin::ui`; Dear ImGui is confined to inspector panels inside it. Exceptions only in modules wrapping throwing 3rd-party code; RTTI off everywhere. See `ui/README.md`. | 13 |

## Open decisions (not picked yet)
- **Object model**: ECS vs component-on-object. See `11-gameplay-world.md`.
- **Chunk shape**: cubic sections (e.g. 16³/32³, vertical streaming) vs columns (16×H×16, fixed world height). Drives storage, meshing and streaming. See `11-gameplay-world.md`.

## Build order (suggested)
1. `01` rules → `02` platform (window + timer + file) → `05` log/assert
2. `03` memory + containers → `04` math
3. `07` game loop + input → `09` RHI: clear screen, triangle
4. `08` resources + cooker → mesh/texture load → camera
5. `11` world/ECS → `13` editor shell (ImGui)
6. `06` job system (once there is work to parallelize)
7. `10` lighting/PBR/shadows/post → `12` physics, anim, audio

Each step ends with something visible in `sandbox`. Don't build a layer nobody uses yet.

## Reading map
| Topic | GEA | RTR |
|---|---|---|
| Architecture | V1 ch1 | ch2 |
| C++/data/HW | V1 ch3 | ch23 |
| Concurrency | V1 ch4, §8.6 | §18.5 |
| Math | V1 ch5 | ch4, ch22 |
| Support systems | V1 ch6, ch10 | — |
| Resources | V1 ch7 | ch16 |
| Loop/time/input | V1 ch8–9 | — |
| Rendering | V2 ch11–12 | ch2–3, 5–7, 9–12, 18–20 |
| Anim/Physics/Audio | V2 ch13–15 | — |
| Gameplay/world | V2 ch16–17 | — |
