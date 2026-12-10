# Phase 13 — Animation (1–2 months)

> **Folders:** `engine/anim`, cooker skeleton/clip export, skinning shaders · **Needs:** Phase 3, 5, 7, 8 · **Unlocks:** characters, ragdolls (with Phase 12)
> **Docs:** [12 physics/anim/audio](../12-physics-animation-audio.md), [04 math](../04-math.md)

## Goal
A skinned character that walks, runs and idles with smooth blends driven by input.

## Why now
Assets, renderer, ECS and input exist. Animation ties them together and is the first system where content (clips) drives runtime behavior heavily.

## Concepts — be able to explain
- [ ] Skeleton as flat joint array, parent index, parents-first ordering. [GEA2 §13.2]
- [ ] Local pose (SRT per joint) → global pose; bind pose; inverse bind matrices. [GEA2 §13.3]
- [ ] Clips: sampling, keyframes, local timeline, looping, rate. [GEA2 §13.4]
- [ ] Linear blend skinning; matrix palette; artifacts (candy wrapper); dual quaternions. [GEA2 §13.5, RTR §4.4]
- [ ] Blending: lerp/nlerp, cross-fade (smooth vs frozen), 1D/2D blend spaces, additive. [GEA2 §13.6]
- [ ] Root motion vs in-place animation. [GEA2 §13.7]
- [ ] State machines with transitions + parameters. [GEA2 §13.10]
- [ ] Two-bone IK (law of cosines), pole vector. [GEA2 §13.7.2]
- [ ] Compression: constant channel removal, quantization, key reduction. [GEA2 §13.8]

## Tasks
**M1 — data**
- [ ] Cooker: glTF skins + animations → engine `Skeleton` + `AnimClip` formats. [GEA2 §13.9]
- [ ] Skinned mesh vertex format: 4 joint indices (u8/u16) + 4 weights (normalized).

**M2 — playback**
- [ ] Sample clip at time t (per-joint T/R/S, nlerp rotations).
- [ ] Local → model space pose; palette = global × inverseBind.
- [ ] GPU skinning in vertex shader (or compute pre-pass).
- [ ] Debug draw skeleton + joint axes; timeline scrubber in ImGui.

**M3 — blending**
- [ ] Cross-fade between two clips (time-synced for locomotion).
- [ ] 1D blend space (idle → walk → run by speed), then 2D (direction).
- [ ] Additive layers (e.g. breathing, aim offset); partial-skeleton masks (upper body).

**M4 — control**
- [ ] Anim state machine (states, transitions, conditions on params) data-driven (JSON). [GEA2 §13.10]
- [ ] Anim events (footstep markers) → event bus (used by audio in Phase 14).
- [ ] Root motion option.
- [ ] Two-bone IK for feet on ground (using physics raycasts) / hand targets.

**M5 — performance**
- [ ] Clip compression (quantized quats, drop constant tracks); measure size + error.
- [ ] Animate many characters in parallel jobs.

## Learn
**Read first (books):** GEA2 ch13; RTR §4.4. Doc 12.

**Online**
- Khronos *glTF-Tutorials* — "Skins" chapter (joint matrices explained).
- Daniel Holden — theorangeduck.com: "Simple Two Joint IK", "Joint Limits", "Spring-It-On" (springs for smoothing), "Code vs Data Driven Displacement".
- Nicholas Frechette — *Animation Compression Library* blog (nfrechette.github.io) — compression in depth.
- Kavan et al. — "Skinning with Dual Quaternions" (2007 paper).
- Simon Clavet — "Motion Matching and The Road to Next-Gen Animation" (GDC 2016) — for later.
- David Rosen — "Animation Bootcamp: An Indie Approach to Procedural Animation" (GDC 2014).
- Guillaume Blanc — *ozz-animation* docs (samples page explains each feature).

**Code to read**
- *ozz-animation* (runtime: sampling, blending, IK, SoA), *ACL* (compression), *cgltf* skin parsing.

## Definition of Done
- [ ] Character walks/runs/idles with smooth blends driven by gamepad stick magnitude.
- [ ] No foot sliding on locomotion blend (time-synced) — visual check.
- [ ] Feet IK keeps feet on uneven ground.
- [ ] Footstep events fire at correct frames (debug log / sound in Phase 14).
- [ ] 100 animated characters within budget (profiler number in notes).
- [ ] Compressed clips: size reduced ≥ 3×, max joint error under threshold you set.
- [ ] Tests: sampling at keys exact; blend weights sum to 1; pose round-trip.

## Verify
- Compare your skinned result with glTF Sample Viewer on `CesiumMan` / `Fox` sample models.
- Scrub timeline; toggle bind pose; draw skeleton over mesh.

## Pitfalls
- Wrong multiplication order for inverse bind matrices (row vs column again).
- Quaternion hemisphere: blend `q` and `-q` → long path. Flip sign by dot product.
- Joint order not parents-first → wrong global pose.
- Scale in skeletons (non-uniform) breaking normal transforms.
- Building a huge blend-tree editor before one cross-fade works.

## Stretch
- Dual-quaternion skinning toggle. [RTR §4.4]
- Ragdoll blend with Phase 12 physics.
- Motion matching. [GEA2 §13.12]
- Morph targets (blend shapes) for faces.

## Notes / decisions log
- _Skinning: VS or compute? —_

---
[← phase-12-physics.md](phase-12-physics.md) · [Index](README.md) · [phase-14-audio.md →](phase-14-audio.md)
