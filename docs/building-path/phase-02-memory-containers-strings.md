# Phase 2 — Memory, containers, strings (1–2 weeks)

**Goal:** stop using `new`/`std::vector` in engine code.

**Build (in order):** allocator interface → linear/stack → pool → aligned → frame + double-buffered frame → general heap (start: wrap malloc with tags, replace later) → `Array`, `Span`, `FixedArray`, `HashMap`, `RingBuffer`, `SlotMap` → `String`, `StringView`, `StringId` (consteval hash). [GEA1 §6.2–6.4]
- Memory tags + leak report at shutdown. [GEA1 §10.9]

**Read:** GEA1 §3.3, §3.5, ch6. Doc 03.

**Done when:** unit tests pass under ASan; leak report empty; micro-bench HashMap vs `std::unordered_map`.

**Pitfall:** don't over-engineer the general heap now. Tagged malloc wrapper is fine until profiling says otherwise.

---
[← phase-01-platform-core-basics.md](phase-01-platform-core-basics.md) · [Index](README.md) · [phase-03-math.md →](phase-03-math.md)
