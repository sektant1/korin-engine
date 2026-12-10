# Phase 2 — Memory, containers, strings (1–2 weeks)

> **Folders:** `core/memory`, `core/containers`, `core/string` · **Needs:** Phase 1 · **Unlocks:** everything (all engine code allocates through this)
> **Docs:** [03 memory/containers](../03-memory-containers.md), [01 rules](../01-coding-rules.md), [14 style](../14-cpp-style.md)

## Goal
Stop using `new`/`std::vector` in engine code. Every allocation goes through an allocator you can name and track.

## Why now
Containers + allocators are used by every later system. Swapping them in later = touching every file. Tags + leak report from day one make memory bugs cheap.

## Concepts — be able to explain
- [ ] Why `malloc` is slow + fragments; what virtual memory reserve/commit gives you. [GEA1 §6.2.1–6.2.2, §3.5.2]
- [ ] Cache lines, spatial/temporal locality, why contiguous beats linked. [GEA1 §3.5.3–3.5.4]
- [ ] Alignment rules; how aligned alloc stores the offset. [GEA1 §6.2.1.3]
- [ ] Lifetime-based allocation (arena/frame) vs individual free.
- [ ] Open addressing: linear probing, Robin Hood, load factor, tombstones. [GEA1 §6.3.6]
- [ ] Handles (index + generation) vs pointers; why stale handles are detectable. [GEA2 §17.5.3]
- [ ] String hashing, collisions, `consteval` hashing. [GEA1 §6.4.3]
- [ ] Move semantics + trivially relocatable types (for `memcpy` growth).

## Tasks (in order)
**M1 — allocators**
- [ ] `Allocator` interface (`alloc(size, align)`, `free`), `kr::alignUp`, `isPow2`.
- [ ] Linear / stack (markers), double-ended stack. [GEA1 §6.2.1.1]
- [ ] Pool (free list inside free blocks). [GEA1 §6.2.1.2]
- [ ] Aligned wrapper. [GEA1 §6.2.1.3]
- [ ] Frame + double-buffered frame allocator. [GEA1 §6.2.1.4]
- [ ] General heap: tagged `malloc` wrapper first (replace with TLSF later). [doc 03]
- [ ] Debug: guard bytes, `0xCD` on alloc / `0xDD` on free, per-tag stats, leak list at shutdown. [GEA1 §10.9]

**M2 — containers**
- [ ] `Span<T>`, `Array<T>` (allocator-aware, ×1.5–2 growth, swap-remove), `FixedArray<T,N>`.
- [ ] `HashMap<K,V>` + `HashSet<K>` (open addressing, pow-2 capacity), FNV-1a / xxHash-like hash.
- [ ] `RingBuffer<T>`, `SlotMap<T>` (generational handles), `BitSet`.
- [ ] `Result<T,E>` / `Optional<T>` (no exceptions).

**M3 — strings**
- [ ] `StringView`, `String` (allocator-aware), `FixedString<N>`.
- [ ] `StringId` (64-bit hash, `consteval` from literals) + debug table id→string.
- [ ] Minimal formatter (`format(buf, "...", args)`) used by log (replace Phase 1 temp code).

## Sketch
```cpp
struct LinearAllocator final : Allocator {
  void* alloc(usize size, usize align) override; // bump
  void  free(void*) override {}                  // no-op
  Marker mark() const; void rewind(Marker);
};
template<class T> struct Handle { u32 index; u32 gen; };
constexpr StringId operator""_sid(const char* s, usize n); // consteval hash
```

## Learn
**Read first (books):** GEA1 §3.3, §3.5, ch6 (§6.2–6.4), §10.9. Doc 03.

**Online**
- *Memory Allocation Strategies* series — Ginger Bill (gingerbill.org): linear, stack, pool, free list, buddy. Very hands-on.
- *Untangling Lifetimes: The Arena Allocator* — Ryan Fleury (rfleury.com).
- Molecular Musings blog (Stefan Reinalter) — "Memory allocation strategies" + "Memory system" series.
- *Handles are the better pointers* — Andre Weissflog (floooh.github.io, 2018).
- *What Every Programmer Should Know About Memory* — Ulrich Drepper (PDF; read §3, §6).
- Matt Kulukundis — "Designing a Fast, Efficient, Cache-friendly Hash Table, Step by Step" (CppCon 2017).
- Malte Skarupke — "I Wrote The Fastest Hashtable" (probablydance.com).
- Mike Acton — "Data-Oriented Design and C++" (CppCon 2014).
- TLSF paper — Masmano et al. 2004 (for the general heap later).

**Code to read**
- *EASTL* (EA) — engine-style STL replacement with allocators.
- *stb_ds.h*, *Abseil* `flat_hash_map` (design, not to copy).
- *rpmalloc* / *TLSF* implementations (small, readable).

## Definition of Done
- [ ] Unit tests for every allocator + container pass under ASan + UBSan.
- [ ] Leak report at shutdown is empty; an intentional leak shows tag + size.
- [ ] Memory stats per tag (current/peak/count) queryable (UI comes in Phase 6).
- [ ] Micro-bench: `HashMap` insert/find vs `std::unordered_map` printed; yours wins on find.
- [ ] `grep` finds no `new`/`delete`/`std::vector` in `core/` except allocator internals.
- [ ] Stale `SlotMap` handle returns null / asserts.

## Verify
- Fuzz-ish test: random insert/erase on `HashMap` vs `std::unordered_map`, compare contents.
- Run tests in `asan` preset; run bench in `Profile` config only.

## Pitfalls
- Over-engineering the general heap. Tagged malloc wrapper is fine until profiling says otherwise.
- Forgetting alignment for `T` in `Array<T>` growth.
- Non-trivially-copyable `T` moved with `memcpy` → UB.
- Hash tables with tombstones never cleaned → find slows down over time.
- `StringId` collisions silent — assert on collision in the debug table.

## Stretch
- Virtual-memory-backed growing arena (reserve big, commit on demand).
- TLSF general heap; relocatable heap + defrag. [GEA1 §6.2.2.2]
- SIMD-probed (SwissTable-style) hash map.

## Notes / decisions log
- _Hash: FNV-1a vs xxHash? — _

---
[← phase-01-platform-core-basics.md](phase-01-platform-core-basics.md) · [Index](README.md) · [phase-03-math.md →](phase-03-math.md)
