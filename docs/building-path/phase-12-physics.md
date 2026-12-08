# Phase 12 — Physics (1–2 months)

**Goal:** own collision + rigid bodies.

**Build:** collision world + shapes → broad phase (SAP or AABB tree) → narrow phase (sphere, box SAT, GJK) → raycasts/queries → rigid bodies (fixed step, velocity Verlet / semi-implicit Euler) → impulses + friction → constraints → sleeping. Debug-draw everything. [GEA2 ch14]

**Read:** GEA2 ch14, RTR ch22. Doc 12.

**Done when:** stack of 10 boxes rests stably; character controller walks on a mesh via queries.

---
[← phase-11-job-system.md](phase-11-job-system.md) · [Index](README.md) · [phase-13-animation.md →](phase-13-animation.md)
