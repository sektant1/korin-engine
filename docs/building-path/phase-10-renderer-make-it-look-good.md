# Phase 10 — Renderer: make it look good (ongoing, 1–3 months)

> **Folders:** `engine/render/*`, shaders in `engine/shaders` (or `data/shaders`) · **Needs:** Phase 5–9 · **Unlocks:** the visual quality of the game
> **Docs:** [09 renderer](../09-renderer.md), [10 lighting/shading/post](../10-lighting-shading.md)

## Goal
The "artcraft" phase. Each step: reference image → implement → compare side by side → measure GPU time.

## Why now
You have assets, a scene and an editor to build test scenes fast. Each step below is independently visible and testable.

## Concepts — be able to explain
- [ ] Linear vs sRGB; HDR; exposure; tonemapping operators. [RTR §5.6, §8.2]
- [ ] Radiometry basics; rendering equation; BRDF; microfacet theory (D, G, F). [RTR ch8–9, GEA2 §12.2–12.4]
- [ ] Shadow map aliasing, acne, peter-panning; cascades split schemes. [RTR §7.4–7.5]
- [ ] Image-based lighting: split-sum approximation; SH irradiance. [RTR §10.3–10.6]
- [ ] Tangent space; MikkTSpace. [RTR §6.7]
- [ ] Forward vs deferred vs clustered; cost model. [RTR ch20]
- [ ] Temporal techniques: jitter, reprojection, history rejection. [RTR §5.4.2, §12.2]
- [ ] Render graph: passes, resources, barriers, aliasing.

## Tasks (in order — each step = one DoD)
| # | Step | Refs | Reference to compare |
|---|---|---|---|
| 1 | Linear color + sRGB textures + HDR target + tonemap (Reinhard → ACES fit / AgX) | RTR §5.6, GEA2 §12.7.1 | gradient ramps, Macbeth chart |
| 2 | Frustum culling + sort keys + instancing | RTR §19.4, §18.4.5 | draw count in overlay |
| 3 | PBR: GGX + Smith + Schlick, metal/roughness (α = r²) | RTR ch9, GEA2 §12.4 | glTF Sample Viewer, sphere grid |
| 4 | Directional shadow map → PCF → cascades | RTR §7.4–7.5 | Sponza at noon |
| 5 | IBL: prefiltered cubemap + BRDF LUT + SH irradiance | RTR §10.3–10.6 | glTF Sample Viewer (same HDRI) |
| 6 | Normal mapping (MikkTSpace in cooker) | RTR §6.7 | NormalTangentMirrorTest (glTF samples) |
| 7 | Many lights: clustered forward | RTR §20.3–20.4 | 1k point lights in Sponza |
| 8 | SSAO/GTAO, bloom, TAA, color grading LUT | RTR §11.3, §12.2–12.3 | toggle on/off screenshots |
| 9 | Particles, decals, sky/atmosphere, fog | RTR §13.8, §20.2, ch14 | — |
| 10 | Render graph refactor once pass count hurts | — | same image, less code |

Checklist:
- [ ] 1 color pipeline · [ ] 2 culling/sorting · [ ] 3 PBR · [ ] 4 shadows · [ ] 5 IBL · [ ] 6 normal maps · [ ] 7 clustered · [ ] 8 post · [ ] 9 extras · [ ] 10 render graph
- [ ] Debug views (CVar): albedo, normals, roughness, metallic, AO, shadow cascades, light clusters, overdraw.

**Voxel terrain track (target game)** — interleave with the steps above. [doc 09, doc 10 voxel sections]
- [ ] Chunk mesher in a job: culled faces → greedy meshing; packed vertex; block texture array.
- [ ] Per-vertex AO (3-neighbor rule, diagonal flip).
- [ ] Sky light + block light (BFS flood fill) baked into vertices; day/night via sky-light scale.
- [ ] Cutout (leaves) + transparent (water) passes; distance fog matched to view distance.
- [ ] Debug views: chunk borders, per-chunk mesh time + vertex count, light levels.

## Learn
**Read first (books):** RTR ch5–12, ch14, ch18–20; GEA2 ch11–12. Doc 09, 10.

**Online — PBR & color**
- *LearnOpenGL* — PBR Theory, Lighting, IBL (Diffuse irradiance, Specular IBL). Best step-by-step.
- Google *Filament* — "Physically Based Rendering in Filament" (google.github.io/filament). Deep and precise.
- Brian Karis — "Real Shading in Unreal Engine 4" (SIGGRAPH 2013 course notes).
- Lagarde & de Rousiers — "Moving Frostbite to Physically Based Rendering" (SIGGRAPH 2014).
- SIGGRAPH "Physically Based Shading in Theory and Practice" course (Naty Hoffman, yearly) — selfshadow.com.
- *The Hitchhiker's Guide to Digital Colour* (hg2dc.com). Krzysztof Narkowicz — "ACES Filmic Tone Mapping Curve" (blog).

**Online — shadows, AO, post, lights**
- Matt Pettineo (MJP) — "A Sampling of Shadow Techniques" (therealmjp.github.io).
- Microsoft Learn — "Cascaded Shadow Maps" + "Common Techniques to Improve Shadow Depth Maps".
- Jimenez et al. — "Practical Realtime Strategies for Accurate Indirect Occlusion" (GTAO, 2016).
- Jorge Jimenez — "Next Generation Post Processing in Call of Duty: Advanced Warfare" (SIGGRAPH 2014) — bloom, DOF, motion blur.
- Brian Karis — "High Quality Temporal Supersampling" (SIGGRAPH 2014).
- Ángel Ortiz — "A Primer on Efficient Rendering Algorithms & Clustered Shading" (aortiz.me).
- Sébastien Hillaire — "A Scalable and Production Ready Sky and Atmosphere Rendering Technique" (EGSR 2020).
- Yuriy O'Donnell — "FrameGraph: Extensible Rendering Architecture in Frostbite" (GDC 2017); Hans-Kristian Arntzen — "Render graphs and Vulkan — a deep dive" (themaister.net).
- realtimerendering.com — "Resources" page (curated links per chapter).

**Online — voxel terrain track (target game)**
- Mikola Lysenko — "Meshing in a Minecraft Game" (0fps.net, 2012, + part 2): culled vs greedy vs monotone meshing, with timings.
- Mikola Lysenko — "Ambient occlusion for Minecraft-like worlds" (0fps.net, 2013): 3-neighbor AO + quad flip.
- Ben Arnold — "Fast Flood Fill Lighting in a Blocky Voxel Game", pt 1–2 (Seed of Andromeda blog, now web archive): BFS sky/block light, removal pass.
- Minecraft Wiki — "Light" page: light levels, sky vs block light rules.

**Code to read**
- *glTF-Sample-Viewer* shaders (reference PBR), *Filament* shaders, *Wicked Engine*, *Falcor* (NVIDIA), *bgfx* examples.
- Voxel: *binary-greedy-meshing* (Erik Johansson — bitmask greedy mesher, packed 32-bit vertex), *Craft* (Michael Fogleman — small, complete), *Luanti* mesh generator (`mapblock_mesh`, big real-world engine).

## Definition of Done (per step)
- [ ] Side-by-side with reference looks right (screenshot pair saved in `docs/screens/` or similar).
- [ ] GPU time per pass known and shown in overlay.
- [ ] Debug view exists for the new feature.
- [ ] Zero validation errors; works at window resize and different resolutions.
- [ ] Feature can be toggled via CVar for A/B.

**Phase-level DoD:** Sponza with PBR, cascaded shadows, IBL, 256+ point lights, TAA + bloom + tonemap at target frame time on your GPU.

## Verify
- Sphere grid (metallic × roughness) vs glTF Sample Viewer, same HDRI and exposure.
- White furnace test for IBL energy conservation.
- RenderDoc / Nsight capture per step; note top 3 costly passes.

## Pitfalls
- Wrong color space anywhere → everything after looks wrong. Do step 1 first, properly.
- Tuning by eye without reference images.
- Shadow bias tweaking forever → use slope-scaled + normal offset.
- TAA ghosting from bad history rejection / missing motion vectors for animated objects.
- Building the render graph before you have ~8 passes.

## Stretch
- Visibility buffer, GPU-driven culling (mesh shaders / indirect draws), HZB occlusion. [RTR ch19]
- Area lights (LTC), volumetric fog, SSR, ray-traced shadows/GI. [RTR §10.1, ch11]
- Auto exposure (histogram).

## Notes / decisions log
- _Tonemapper picked: —_

---
[← phase-09-editor-shell.md](phase-09-editor-shell.md) · [Index](README.md) · [phase-11-job-system.md →](phase-11-job-system.md)
