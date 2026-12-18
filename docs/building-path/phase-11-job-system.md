# Phase 11 — Job system (1–2 weeks, start when the profiler shows a full main thread)

> **Folders:** `core/jobs`, `core/platform` (threads, sync, fibers) · **Needs:** Phase 6 (profiler), 8 · **Unlocks:** parallel ECS, culling, command recording, physics
> **Docs:** [06 concurrency/jobs](../06-concurrency.md)

## Goal
Use all cores with a job system — measurable frame-time drop, TSan clean.

## Why now (and not earlier)
Parallelism without a profiler and real workloads is guesswork. Now there are real systems (ECS, culling, render) whose cost you can see on the timeline.

## Concepts — be able to explain
- [ ] Concurrency vs parallelism; task vs data parallelism. [GEA1 §4.1]
- [ ] Data races, atomicity, critical sections. [GEA1 §4.5]
- [ ] Memory ordering: relaxed / acquire / release / seq_cst; compiler vs CPU reordering. [GEA1 §4.9.3–4.9.4]
- [ ] Deadlock, livelock, starvation, priority inversion. [GEA1 §4.7]
- [ ] False sharing and cache-line padding.
- [ ] Thread pool vs job system vs fibers; counters instead of job handles. [GEA1 §8.6.4]
- [ ] Why an OS mutex inside a job is bad; job mutex. [GEA1 §8.6.4.7]
- [ ] Work stealing (Chase–Lev deque) vs single shared queue.

## Tasks
**M1 — primitives**
- [ ] `Atomic<T>` with explicit orders; `SpinLock` (TTAS + pause). [GEA1 §4.9.5–4.9.7]
- [ ] `Mutex`, `CondVar`, `Semaphore` in platform layer. [GEA1 §4.6]
- [ ] SPSC ring queue (lock-free) — move log writer / I/O thread onto it.
- [ ] MPMC queue — mutex version first.

**M2 — job system v1**
- [ ] Worker per core (minus main), affinity + names; profiler lanes per worker. [GEA1 §8.6.4.2]
- [ ] `kickJobs(Span<JobDecl>, Counter*)`, `waitForCounter` (helping: run other jobs while waiting).
- [ ] `parallelFor(count, batchSize, fn)`.
- [ ] Per-thread frame allocators / scratch.

**M3 — move work**
- [ ] ECS systems with declared reads/writes → run non-conflicting in parallel. [GEA2 §17.7.4]
- [ ] Frustum culling + render list build in `parallelFor`.
- [ ] Command list recording per pass/chunk on workers; submit on one thread. [RTR §18.5.4]
- [ ] Async asset loading uses jobs for decode.
- [ ] Voxel chunks: generation → light → mesh as jobs, priority by distance to player, cancel on unload. [doc 06]

**M4 — (later) fibers**
- [ ] Fiber pool, main thread → fiber, waiting job yields fiber. [GEA1 §8.6.4.5, §8.6.4.9]
- [ ] Job mutex (spin then yield fiber).

## Sketch
```cpp
Counter c{};
JobDecl jobs[64];
for (u32 i = 0; i < 64; ++i) jobs[i] = { cullChunk, &chunks[i] };
kickJobs(jobs, &c);
waitForCounter(&c); // helps run jobs while waiting
```

## Learn
**Read first (books):** GEA1 ch4 (§4.5–4.9), §8.6; GEA2 §17.7; RTR §18.5. Doc 06.

**Online**
- Christian Gyrling — "Parallelizing the Naughty Dog Engine Using Fibers" (GDC 2015). Core reference.
- Barry Genova — "Multithreading the Entire Destiny Engine" (GDC 2015).
- Stefan Reinalter — "Job System 2.0: Lock-Free Work Stealing" series (blog.molecular-matters.com).
- Jeff Preshing — preshing.com: "An Introduction to Lock-Free Programming", "Acquire and Release Semantics", "Memory Ordering at Compile Time".
- Herb Sutter — "atomic<> Weapons" (C++ and Beyond 2012, 2 parts).
- Anthony Williams — *C++ Concurrency in Action* (2nd ed., book).
- Dmitry Vyukov — 1024cores.net (bounded MPMC queue, lock-free algorithms).
- Clang docs — ThreadSanitizer.

**Code to read**
- *enkiTS* (Doug Binks) — small, readable task scheduler.
- *marl* (Google) — fiber-based scheduler.
- *FiberTaskingLib* (RichieSams) — Naughty Dog-style fibers, small.
- *Craft* (Michael Fogleman) — chunk gen + meshing on worker threads with a simple main-thread handoff (target game).

## Definition of Done
- [ ] Profiler timeline shows work spread across all workers.
- [ ] Frame time dropped (record before/after numbers in notes).
- [ ] TSan build runs the sandbox + tests for 5 min with zero reports.
- [ ] Every public API documented as thread-safe / main-thread-only / job-safe. [GEA1 §4.8.4]
- [ ] Stress test: 1M tiny jobs with nested dependencies completes, no deadlock.
- [ ] Result deterministic where it must be (e.g. same render list order).

## Verify
- `tsan` preset in CI for core tests.
- Bench `parallelFor` scaling: 1, 2, 4, N workers → speedup curve.

## Pitfalls
- Lock-free before a lock shows up in the profiler. [GEA1 §4.9]
- Jobs too small (overhead) or too big (imbalance) — tune batch size.
- Shared counters/stats on one cache line → false sharing.
- Using OS mutex inside jobs → whole worker sleeps.
- Non-deterministic order leaking into gameplay (e.g. events from parallel systems).

## Stretch
- Work-stealing deques per worker.
- Frame pipelining: game frame N while render N-1. [RTR §18.5.1]
- Priorities (high/normal/low) + IO-bound jobs on separate pool.

## Notes / decisions log
- _Before/after frame time: —_

---
[← phase-10-renderer-make-it-look-good.md](phase-10-renderer-make-it-look-good.md) · [Index](README.md) · [phase-12-physics.md →](phase-12-physics.md)
