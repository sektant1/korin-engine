# Phase 12 — Physics (1–2 months)

> **Folders:** `engine/physics` · **Needs:** Phase 3, 4 (fixed step), 6 (debug draw), 8 · **Unlocks:** character controller, gameplay queries, ragdolls (with Phase 13)
> **Docs:** [12 physics/anim/audio](../12-physics-animation-audio.md), [04 math](../04-math.md)

## Goal
Own collision detection + rigid-body dynamics, stable enough for stacks and a character controller.

## Why now
Gameplay needs queries (raycast, overlap) and things that fall. Math, fixed timestep, debug draw and ECS are in place.

## Concepts — be able to explain
- [ ] Collision-only vs full dynamics — what the game needs. [GEA2 §14.1]
- [ ] Broad → mid → narrow phase; SAP and dynamic AABB tree. [GEA2 §14.3.6]
- [ ] SAT for boxes/convex; GJK distance; EPA for penetration depth. [GEA2 §14.3.5]
- [ ] Contact manifolds, contact points, persistent contacts / warm starting.
- [ ] Integrators: explicit Euler, semi-implicit Euler, velocity Verlet; stability. [GEA2 §14.4.4]
- [ ] Inertia tensor, angular velocity, quaternion integration. [GEA2 §14.4.5–14.4.6]
- [ ] Impulse-based response, restitution, Coulomb friction. [GEA2 §14.4.7]
- [ ] Sequential impulses / PGS solver; Baumgarte vs split impulses.
- [ ] Islands + sleeping. [GEA2 §14.4.7.7]
- [ ] Tunneling and CCD (swept tests). [GEA2 §14.3.5.7]

## Tasks
**M1 — collision world**
- [ ] Shapes: sphere, capsule, box, convex hull, static triangle mesh. [GEA2 §14.3.4]
- [ ] Collision world separate from ECS, linked by handle; layers + masks. [GEA2 §14.3.8, §14.5.1]
- [ ] Broad phase: SAP or dynamic AABB tree (fat AABBs).
- [ ] Narrow phase: sphere/sphere, sphere/box, capsule tests, box/box SAT, GJK+EPA for convex.
- [ ] Contact manifold generation (clipping for box/box).

**M2 — queries**
- [ ] Raycast, shape cast (sweep), overlap; closest-hit and all-hits. [GEA2 §14.3.7]
- [ ] Triangle mesh BVH for static level geometry.
- [ ] Voxel grid queries (target game): 3D DDA raycast → hit block + face (pick/place); swept AABB vs solid voxels, per-axis resolve. [doc 12 voxel collision]

**M3 — dynamics**
- [ ] Rigid body: mass, inertia, velocities; semi-implicit Euler at fixed dt. [GEA2 §14.4]
- [ ] Sequential impulse solver: normal + friction, warm starting, N iterations.
- [ ] Sleeping + islands.
- [ ] Kinematic vs dynamic vs static bodies; sync with ECS transforms (+ interpolation). [GEA2 §14.5]

**M4 — constraints & character**
- [ ] Constraints: ball-socket, hinge, distance. [GEA2 §14.4.8]
- [ ] Kinematic character controller: capsule sweep + slide, step-up, slope limit, ground snap.

**Debug:** debug-draw shapes, AABBs, contacts, normals, islands; pause + step physics.

## Learn
**Read first (books):** GEA2 ch14; RTR ch22; Ericson *Real-Time Collision Detection* (ch4–9). Doc 12.

**Online**
- Erin Catto — GDC talks + slides at box2d.org/publications: "Iterative Dynamics with Temporal Coherence" (2005), "Fast and Simple Physics using Sequential Impulses" (2006), "Understanding Constraints" (2014). Also box2d.org blog ("Solver2D", "Simulation Islands").
- Dirk Gregorius — "The Separating Axis Test between Convex Polyhedra" (GDC 2013); "Robust Contact Creation for Physics Simulations" (GDC 2015).
- Casey Muratori — "Implementing GJK" (2006 video).
- Allen Chou — GJK, EPA, contact generation posts (allenchou.net).
- Glenn Fiedler — "Game Physics" series (gafferongames.com): integration basics, physics in 3D.
- Ian Millington — *Game Physics Engine Development* (book, builds an engine step by step).
- Jorrit Rouwe — "Architecting Jolt Physics for Horizon Forbidden West" (GDC 2022).
- Randy Gaul — "How to Create a Custom Physics Engine" (Tuts+ series) and blog.
- Voxel (target game): Amanatides & Woo — "A Fast Voxel Traversal Algorithm for Ray Tracing" (Eurographics 1987) — the DDA used for block picking; Ericson ch5 (AABB tests) for entity vs voxel overlap.

**Code to read**
- *Box2D v3* (2D but cleanest solver code), *Jolt Physics* (modern 3D), *qu3e* (Randy Gaul — tiny 3D box engine), *Bullet* (older, broad).
- *Craft* (Michael Fogleman) — player AABB vs voxel collision + block hit raycast in a few hundred lines.

## Definition of Done
- [ ] Stack of 10 boxes rests stably (no jitter, sleeps) for 60 s.
- [ ] Pyramid of 50+ boxes stable; spheres roll, friction stops them.
- [ ] Character controller walks on a mesh level via queries: slopes, steps, no falling through.
- [ ] Raycasts from gameplay return correct entity + normal + distance.
- [ ] Fast projectile doesn't tunnel through thin wall (CCD or sweep).
- [ ] Physics step time shown in profiler; 500 bodies within budget.
- [ ] Deterministic replay: same inputs → same final positions (same build/machine).

## Verify
- Unit tests for each narrow-phase pair vs analytic answers.
- Scenario scenes in editor: stacking, dominos, ramp + friction, hinge door.

## Pitfalls
- Variable dt in physics → instability. Fixed step only.
- No warm starting → stacks jitter and sink.
- Contact normal sign conventions inconsistent across shape pairs.
- Scale in transforms baked into shapes inconsistently.
- Trying GJK+EPA before simple analytic pairs work.

## Stretch
- Parallel solver via islands + job system.
- Ragdolls (with Phase 13 skeletons). [GEA2 §14.4.8.6]
- Vehicles (raycast wheels); soft constraints; triggers/sensors with enter/exit events.

## Notes / decisions log
- _Broad phase: SAP or AABB tree? —_

---
[← phase-11-job-system.md](phase-11-job-system.md) · [Index](README.md) · [phase-13-animation.md →](phase-13-animation.md)
