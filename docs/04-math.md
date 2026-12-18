# 04 — Math Library (`core/math`)

Primary refs: GEA1 ch5; RTR ch4 (transforms), ch22 (intersection), §1.2 (notation).

## Conventions — decide once, write at top of `math.h`
| Choice | Options | Pick? |
|---|---|---|
| Handedness | LH / RH [GEA1 §5.2.2] | **RH** (decided Phase 0; matches glTF, Vulkan/GL math habits) |
| Vectors | row or column [GEA1 §5.3.4] | column vectors, `M * v` |
| Storage | row-major / column-major [GEA1 §5.3.14] | column-major (GPU-friendly), document it |
| Up axis | Y-up / Z-up | Y-up (glTF) |
| Clip depth | 0..1 (D3D/Vulkan) or -1..1 (GL) | 0..1, reversed-Z for precision [RTR §4.7.2] |
| Angles | radians in API | always |

Mixing conventions = most math bugs. Put a test per convention.

**Watch out:** GEA uses **row vectors** (`v * M`, read left→right); RTR uses **column vectors** (`M * v`). The choice is arbitrary but formulas from one book must be transposed for the other. [GEA1 §5.3.4, RTR §1.2]

## Types
`Vec2/3/4`, `Mat3`, `Mat4`, `Quat`, `Transform` (SRT: scale, rot quat, translation) [GEA1 §5.5.5], `Plane`, `Ray`, `AABB`, `OBB`, `Sphere`, `Frustum` [GEA1 §5.6], `Color` (linear float).

## Operations (minimum)
- Vector: dot, cross, length, normalize, lerp, project/reject. [GEA1 §5.2.4–5.2.5]
- Matrix: mul, transpose, inverse (general + affine fast path), determinant. [GEA1 §5.3.1–5.3.7]
- Builders: translate, rotate, scale, lookAt, perspective, ortho. [GEA1 §5.3.9, RTR §4.1, §4.7]
- Normals transform by inverse-transpose of upper 3×3. [GEA1 §5.3.13, RTR §4.1.7]
- Quat: from axis-angle, to/from matrix, mul, rotate vec, slerp + nlerp. [GEA1 §5.4, RTR §4.3]
- Change of basis / coordinate spaces: model → world → view → clip. [GEA1 §5.3.11–5.3.12]
- Euler angles only for UI/editor display (gimbal lock). [GEA1 §5.5.1]
- Dual quats later for skinning. [GEA1 §5.5.7, RTR §4.4]

## Intersection & geometry (feeds culling, picking, physics)
Ray/sphere, ray/AABB (slab), ray/triangle (Möller–Trumbore), plane/AABB, frustum/AABB, frustum/sphere, AABB/AABB, sphere/sphere. [RTR §22.6–22.14]
Rules of thumb: early-out cheap tests first, avoid sqrt/div when comparing, test with epsilon. [RTR §22.5]

## RNG [GEA1 §5.7]
Hand-write xorshift / PCG / splitmix. Seedable, deterministic, per-system instances (no global rand). Mersenne Twister optional.

## Noise & grid math (voxel world gen — see doc 00 "Target game")
- Coherent noise: value → gradient (Perlin, "improved" 2002) → simplex / OpenSimplex2. Layer octaves as fBm; ridged and domain-warped variants for mountains/caves.
- Noise is a **pure function** of `(seed, x, y, z)` — no hidden state. Same seed → same world, in any chunk order, on any thread.
- Per-position random choices (tree here? ore here?): hash `(seed, chunkX, chunkZ, salt)` → seed a local RNG. Never one RNG stream walked across chunks (order-dependent).
- Block/chunk coords are integers (`IVec3`, `i32`). C++ `/` and `%` truncate toward zero → wrong chunk for negative coords. Use `floorDiv`/`floorMod`; with power-of-two chunk sizes, `x >> 4` and `x & 15` (arithmetic shift is defined since C++20).
- Far from origin, `f32` positions lose precision → camera-relative rendering, chunk-local vertex positions.
Refs: Ken Perlin — "Improving Noise" (SIGGRAPH 2002); Stefan Gustavson — "Simplex noise demystified" (2005).

## SIMD [GEA1 §4.10]
- Start scalar + tests. Add SSE/NEON path behind same API later (`Vec4` 16-byte aligned).
- Batch SoA functions (transform N points) are where SIMD pays, not single dot products. [GEA1 §4.10.2–4.10.6]

## Rules
- Header-only, `constexpr` where possible, no allocations.
- Float compare with epsilon helpers. Know float precision issues. [GEA1 §3.3.1.4]
- Unit-test every function against hand-computed values. Convention tests (cross(x,y)==z, perspective maps near plane→1 and far→0 with reversed-Z).
