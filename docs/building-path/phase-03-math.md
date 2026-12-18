# Phase 3 — Math (1 week)

> **Folders:** `core/math` · **Needs:** Phase 0 (can run parallel to Phase 2) · **Unlocks:** Phase 4, 5, culling, physics, anim
> **Docs:** [04 math](../04-math.md)

## Goal
A tested, header-only math lib with fixed, documented conventions.

## Why now
The renderer (Phase 5) needs camera matrices; culling, picking, physics and animation all reuse it. Convention bugs are the #1 math bug — kill them with tests before anything depends on them.

## Concepts — be able to explain
- [ ] Row vs column vectors; row- vs column-major storage — two separate choices. [GEA1 §5.3.4, §5.3.14]
- [ ] Handedness; up axis; why glTF is RH Y-up. [GEA1 §5.2.2]
- [ ] Model → world → view → clip → NDC; perspective divide. [GEA1 §5.3.11, RTR §4.7]
- [ ] Reversed-Z and why it improves depth precision. [RTR §4.7.2]
- [ ] Why normals use inverse-transpose. [RTR §4.1.7]
- [ ] Quaternions: unit, double cover, slerp vs nlerp, gimbal lock with Euler. [GEA1 §5.4–5.5, RTR §4.3]
- [ ] Float precision, epsilon compare, catastrophic cancellation. [GEA1 §3.3.1.4]
- [ ] Plane equation, half-space tests, slab test. [RTR §22.5–22.7]

## Tasks
**M1 — core types**
- [ ] Write conventions block at top of `math.h` (copy table from doc 04).
- [ ] `Vec2/3/4`: arithmetic, dot, cross, length, normalize, lerp, min/max, abs.
- [ ] `Mat3/Mat4`: mul, transpose, determinant, inverse (general + affine fast path).
- [ ] `Quat`: axis-angle, mul, rotate vec, to/from matrix, slerp, nlerp, conjugate.
- [ ] `Transform` (SRT) with compose/inverse, `toMat4`. [GEA1 §5.5.5]

**M2 — builders**
- [ ] `translate/rotate/scale`, `lookAt`, `perspectiveReversedZ` (infinite far variant), `ortho`.
- [ ] Euler ↔ quat for editor display only.

**M3 — geometry & tests**
- [ ] `AABB`, `Sphere`, `Plane`, `Ray`, `Frustum` (extract planes from view-proj), `OBB`.
- [ ] Intersections: ray/sphere, ray/AABB (slab), ray/triangle (Möller–Trumbore), AABB/AABB, sphere/sphere, frustum/AABB, frustum/sphere. [RTR §22.6–22.14]
- [ ] RNG: PCG32 or xorshift, seedable, `float01()`, `range()`. [GEA1 §5.7]
- [ ] `Color` (linear float) + sRGB ↔ linear helpers.
- [ ] `IVec2/IVec3` + `floorDiv`/`floorMod` correct for negatives (`floorDiv(-1, 16) == -1`) — voxel chunk addressing. [doc 04 noise & grid]

## Learn
**Read first (books):** GEA1 ch5; RTR ch4 + §22.1–22.14; RTR §1.2 (notation). Doc 04.
**Remember:** GEA = row vectors, RTR = column vectors. Transpose formulas when moving between them. [GEA1 §5.3.4]

**Online**
- *3D Math Primer for Graphics and Game Development* — Dunn & Parberry (free at gamemath.com).
- *Foundations of Game Engine Development, Vol 1: Mathematics* — Eric Lengyel (book; compact, engine-oriented).
- Nathan Reed — "Depth Precision Visualized" (reedbeta.com, 2015).
- Fabian Giesen — "Row major vs. column major, row vectors vs. column vectors" (fgiesen.wordpress.com, 2012).
- 3Blue1Brown + Ben Eater — interactive "Visualizing quaternions" (eater.net/quaternions).
- Bruce Dawson — "Comparing Floating Point Numbers, 2012 Edition" (randomascii).
- PCG family — pcg-random.org.
- Christer Ericson — *Real-Time Collision Detection* (book; ch4–5 for tests; also needed in Phase 12).
- Noise (stretch, target game): Ken Perlin — "Improving Noise" (SIGGRAPH 2002); Stefan Gustavson — "Simplex noise demystified" (2005); Amit Patel — "Making maps with noise functions" (redblobgames.com); Inigo Quilez — "fBm" (iquilezles.org).

**Code to read**
- *HandmadeMath.h*, *GLM* (`glm/gtc/matrix_transform.hpp` for projections), *DirectXMath* (SIMD layout ideas), *Jolt Physics* `Math/`.
- *FastNoiseLite* (Jordan Peck), *OpenSimplex2* (KdotJPG) — noise implementations.

## Definition of Done
- [ ] Every public function has a unit test vs hand-computed values.
- [ ] Convention tests pass: `cross(X,Y)==Z`; `lookAt` forward matches your handedness; reversed-Z maps near→1, far→0.
- [ ] `inverse(M)*M ≈ I` for random affine + perspective matrices (1000 seeds).
- [ ] `quat → mat → quat` round-trip within epsilon; slerp endpoints exact.
- [ ] Frustum/AABB test agrees with brute-force corner test on random boxes.
- [ ] Header-only, `constexpr` where possible, zero allocations.

## Verify
- Property tests with RNG: `|normalize(v)| ≈ 1`, `dot(cross(a,b), a) ≈ 0`.
- Compare `perspective` output with GLM's equivalent once (then delete the comparison).

## Pitfalls
- Mixing GEA formulas (row) with RTR (column) without transposing.
- Degrees in API. Radians everywhere.
- `normalize(0)` → NaN. Decide: assert or safe-normalize.
- Using Euler for interpolation → gimbal lock.
- `==` on floats in tests.

## Stretch
- SSE/NEON `Vec4`/`Mat4` path behind same API; batched SoA transforms. [GEA1 §4.10]
- Dual quaternions (for skinning in Phase 13). [RTR §4.4]
- Double-precision world positions / camera-relative rendering for big worlds.
- Coherent noise (Perlin → simplex, fBm), stateless and seedable — needed by voxel terrain gen; fine to wait for the first terrain scene. [doc 04]

## Notes / decisions log
- _Handedness picked: — why:_

---
[← phase-02-memory-containers-strings.md](phase-02-memory-containers-strings.md) · [Index](README.md) · [phase-04-game-loop-clocks-input.md →](phase-04-game-loop-clocks-input.md)
