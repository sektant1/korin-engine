# 03 — Memory, Containers, Strings (`core/memory`, `core/containers`, `core/string`)

## Why custom memory [GEA1 §6.2]
- General heap (`malloc`) is slow: general-purpose bookkeeping + possible kernel call. [GEA1 §6.2.1]
- Fragmentation kills long sessions, worse with no virtual memory. [GEA1 §6.2.2]
- Cache misses dominate perf → layout matters more than instruction count. [GEA1 §3.5.3–3.5.4]

## Allocator interface
```cpp
struct Allocator {
  virtual void* alloc(usize size, usize align) = 0;
  virtual void  free(void* p) = 0;     // may be no-op (linear)
  virtual ~Allocator() = default;
};
```
Every container takes an `Allocator&`. Allocator choice is explicit at construction.

## Allocators to write (in order)
| Allocator | How | Use | Ref |
|---|---|---|---|
| Linear / stack | bump pointer, free = rewind to marker | level load, temp work | GEA1 §6.2.1.1 |
| Double-ended stack | two stacks from both ends of one block | load data low, temp high | GEA1 §6.2.1.1 |
| Pool | fixed-size blocks, free list stored inside free blocks | components, nodes, particles | GEA1 §6.2.1.2 |
| Aligned wrapper | over-allocate, shift, store offset in byte before | SIMD, GPU upload | GEA1 §6.2.1.3 |
| Frame (single) | linear allocator reset each frame | per-frame scratch | GEA1 §6.2.1.4 |
| Double-buffered frame | two frame allocators, swap each frame | data read by next frame (async results) | GEA1 §6.2.1.4 |
| General heap | TLSF or size-class freelists over OS virtual memory | everything else | GEA1 §6.2.1 |
| Relocatable heap (later) | handles + defrag a few blocks per frame | long-lived dynamic data | GEA1 §6.2.2.2 |

## Memory rules
1. Startup grabs big blocks from OS (virtual reserve); subsystems get budgets. No hidden `malloc`.
2. Tag every allocation with a category (render, physics, assets…) → memory stats screen (doc 05). [GEA1 §10.9]
3. Debug: guard bytes, fill freed memory (`0xDD`), track leaks per tag at shutdown. [GEA1 §2.4, §10.9]
4. Never hold raw pointers into relocatable memory; use handles. [GEA1 §6.2.2.2]
5. Stack/pool allocators don't fragment — prefer them. [GEA1 §6.2.2.1]

## Containers [GEA1 §6.3]
Build or buy? GEA lists reasons to build own (control allocs, platform quirks, no exceptions). You're building. [GEA1 §6.3.4.1]

| Container | Notes | Ref |
|---|---|---|
| `Array<T>` (dynamic) | growth ×1.5–2, `reserve`, swap-remove | GEA1 §6.3.5 |
| `FixedArray<T,N>` / `InplaceArray` | no heap | GEA1 §6.3.5 |
| `Span<T>` | non-owning view, pass this into functions | — |
| `HashMap<K,V>` | open addressing (closed hashing), linear probing or Robin Hood, power-of-2 capacity | GEA1 §6.3.6.1–6.3.6.4 |
| `HashSet<K>` | same core as HashMap | GEA1 §6.3.6 |
| `RingBuffer<T>` | queues, event queues, SPSC | — |
| `SlotMap<T>` / handle pool | index + generation; stable IDs | GEA2 §17.5.3 |
| `BitSet` | entity masks, flags | — |
| Intrusive list | rarely; objects that move between lists | GEA1 §6.3 |

Rules:
- Know the Big-O of every op and the constant factor; contiguous beats linked almost always. [GEA1 §6.3.3]
- Iterators: prefer index loops / spans; preincrement if iterators. [GEA1 §6.3.2]
- Hash function: FNV-1a or xxHash-like, hand-written. [GEA1 §6.3.6.2]

## Strings [GEA1 §6.4]
- Strings are expensive: alloc, copy, compare O(n). Avoid in runtime hot paths. [GEA1 §6.4.1]
- `StringView` for passing, `String` (own, allocator-aware) for owning, `FixedString<N>` for small.
- **StringId**: 32/64-bit hash of a string, used as key everywhere (asset names, event names, tags). Keep a debug table id→string for printing. Compile-time hashing via `consteval`. [GEA1 §6.4.3.1–6.4.3.2]
- Encoding: UTF-8 in memory and on disk. [GEA1 §6.4.4.1]
- Localization: never hardcode user-facing text; string table keyed by id. [GEA1 §6.4.4]

## Done when
Unit tests for each allocator + container; leak report at shutdown is empty; HashMap beats `std::unordered_map` in a micro-bench.
