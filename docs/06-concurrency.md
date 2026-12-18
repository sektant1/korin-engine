# 06 — Concurrency & Job System (`core/jobs`)

Refs: GEA1 ch4 (all), GEA1 §8.6 (multiprocessor game loops), GEA2 §17.7, RTR §18.5.

## Concepts to know first
- Concurrency ≠ parallelism; task vs data parallelism. [GEA1 §4.1]
- Race conditions, atomicity, critical sections. [GEA1 §4.5.3–4.5.4]
- Memory ordering: compiler + CPU reorder; acquire/release semantics; fences. [GEA1 §4.9.3–4.9.4]
- Lock problems: deadlock, livelock, starvation, priority inversion. [GEA1 §4.7]

## Primitives to write (on top of platform layer)
| Primitive | Note | Ref |
|---|---|---|
| `Atomic<T>` | thin wrapper on `std::atomic`, explicit memory order | GEA1 §4.9.5 |
| `SpinLock` | test-and-test-and-set + pause instr; short sections only | GEA1 §4.9.7 |
| `Mutex`, `CondVar`, `Semaphore` | OS-backed | GEA1 §4.6 |
| SPSC ring queue | lock-free, for log/audio/IO threads | GEA1 §4.9 (atomics + memory order); queue design is yours |
| MPMC queue | job queue; start with mutex version, lock-free later | GEA1 §4.9.8–4.9.9 (lock-free transactions, lock-free list) |

## Rules of thumb [GEA1 §4.8]
1. Global lock ordering → no deadlock. [GEA1 §4.8.1]
2. Minimize shared mutable state; prefer message passing / per-thread data. [GEA1 §4.8.3]
3. Document thread-safety of every public API (thread-safe / main-thread-only / job-safe). [GEA1 §4.8.4]
4. Don't write lock-free code until a profiler says the lock is the problem. Lock-free is hard to get right. [GEA1 §4.9]
5. Always test with TSan.

## Game loop threading options [GEA1 §8.6]
| Model | Idea | Verdict |
|---|---|---|
| One thread per subsystem | render thread, audio thread, ... | doesn't scale with cores [GEA1 §8.6.2] |
| Scatter/gather | fork N workers for a batch, join | good for data-parallel loops [GEA1 §8.6.3] |
| **Job system** | small jobs on worker pool, dependencies via counters | target design [GEA1 §8.6.4] |

## Job system design [GEA1 §8.6.4]
```cpp
struct JobDecl { void (*fn)(void* arg); void* arg; };
void kickJobs(Span<JobDecl>, Counter* outCounter);
void waitForCounter(Counter*, u32 value = 0);
```
- Stage 1: thread pool, one worker per core (pinned via affinity), shared job queue. [GEA1 §8.6.4.2] My addition: while waiting, a worker can run other jobs ("help") to soften the stage-1 limit.
- Problem: a job that waits blocks its thread. [GEA1 §8.6.4.3]
- Stage 2: jobs as **fibers**: a waiting job yields its fiber, worker picks up another. Naughty Dog model: main thread converts to a fiber, one worker thread per core locked by affinity, pre-spawned fiber pool with stacks, job queue, counters. [GEA1 §8.6.4.5, §8.6.4.9] (Coroutines are the other option: GEA1 §8.6.4.4.)
- Counters (atomic int decremented on job end) replace "wait on job handle". [GEA1 §8.6.4.6]
- Job-friendly sync: OS mutex would put the whole worker thread to sleep. Use spinlocks for short sections, plus a job mutex that busy-waits briefly then yields the fiber. [GEA1 §8.6.4.7]
- Visualize: per-worker timeline in profiler. [GEA1 §8.6.4.8]

## Using it
- Game object update as jobs, batched by type; snapshot data to avoid read/write races. [GEA2 §17.7.4]
- Async request now, read result next frame (double-buffered frame allocator). [GEA2 §17.7.2]
- Render: build command lists in parallel per pass/chunk; submit from one thread. [RTR §18.5.4, GEA2 §11.4.8.3]
- Pipelining: frame N game logic while frame N-1 renders. [RTR §18.5.1]
- Voxel world (target game, doc 00): chunk generation and chunk meshing are the main data-parallel load. One job per chunk, prioritized by distance to the player, cancellable when the chunk leaves view distance. A meshing job copies the border voxels of its 6 neighbors into its input → no reads of live chunk data while the main thread edits blocks.
