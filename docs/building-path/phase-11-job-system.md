# Phase 11 — Job system (1–2 weeks, start when the profiler shows a full main thread)

**Goal:** use all cores.

**Build:** atomics + spinlock → thread pool with counters → parallel-for → move ECS systems, culling, command recording to jobs → (later) fibers + job mutex. [GEA1 ch4, §8.6.4]

**Read:** GEA1 ch4 (§4.5–4.9), §8.6, GEA2 §17.7, RTR §18.5. Doc 06.

**Done when:** profiler timeline shows work spread across cores; TSan clean; frame time dropped.

---
[← phase-10-renderer-make-it-look-good.md](phase-10-renderer-make-it-look-good.md) · [Index](README.md) · [phase-12-physics.md →](phase-12-physics.md)
