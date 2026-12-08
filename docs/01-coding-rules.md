# 01 — Coding Rules (applies to every layer)

## Language & standard
- C++20 (C++23 where compilers agree). Review of standards: [GEA1 §3.1.2].
- Write a short coding standard and actually follow it; goal is readability + catching bugs, not style wars. [GEA1 §3.1.3]
- Prefer composition over deep inheritance; virtuals only at real seams (RHI backend, platform backend). [GEA1 §3.1.1, GEA2 §17.2.1.3]

## Banned / restricted in engine runtime
- No exceptions, no RTTI in runtime code (compile `-fno-exceptions -fno-rtti` / `/EHs-c- /GR-`). GEA weighs pros/cons; many engines disable them for cost + control. Pick: off. [GEA1 §3.2.3.2]
- No `std::` containers that allocate behind your back in hot paths — use own containers + allocators (doc 03).
- No static objects with nontrivial constructors (init order undefined). [GEA1 §6.1.1]
- No `new`/`delete` outside allocator code. All allocations go through an allocator you can name.
- No undefined behavior "because it works": signed overflow, strict-aliasing violations, uninitialized reads. Optimizer exploits UB. [GEA1 §3.3.2.1 (type punning / strict aliasing)] — use `std::bit_cast`

## Error handling — 3 kinds of error [GEA1 §3.2.1–3.2.2]
| Who caused it | Example | Handling |
|---|---|---|
| Player | invalid input | handle gracefully in game logic |
| Developer/content | missing texture, bad data | log loud, use fallback asset (pink checker), keep running |
| Programmer | null deref, broken invariant | `KR_ASSERT` → break into debugger |

- Return codes / `Result<T,E>` for expected failures. [GEA1 §3.2.3.1]
- Asserts for "can't happen". Two levels: `KR_ASSERT` (debug + dev) and `KR_ASSERT_SLOW` (debug only). Stripped in shipping. Never put side effects inside an assert expression. [GEA1 §3.2.3.3]
- `KR_STATIC_ASSERT` for sizes/alignment of POD structs that go to disk or GPU.

## Data & types [GEA1 §3.3]
- Fixed-size types: `u8 u16 u32 u64 i8.. f32 f64`, `usize`. Never `int` for serialized data. [GEA1 §3.3.2]
- Know endianness; on-disk formats declare one (little). [GEA1 §3.3.2.1]
- Know float precision limits; large world coords lose precision far from origin. [GEA1 §3.3.1.4]
- Struct layout: order members big→small to cut padding; check with `sizeof`/`static_assert`. [GEA1 §3.3.7.1–3.3.7.2]
- Hot data contiguous; think cache lines (64 B). [GEA1 §3.5.4]

## Build configurations [GEA1 §2.2.4]
| Config | Opt | Asserts | Logging | Profiler | Use |
|---|---|---|---|---|---|
| Debug | -O0 | all | all | on | stepping |
| Dev (Release+asserts) | -O2 | fast ones | on | on | daily work |
| Profile | -O2 | off | minimal | on | measuring |
| Shipping | -O3/LTO | off | off | off | release |
Macro: `KR_BUILD_DEBUG / KR_BUILD_DEV / KR_BUILD_SHIPPING`.

## Headers & linkage [GEA1 §2.2.1, §3.3.4]
- Each module: `include/korin/<module>/*.h` public, `src/` private.
- Minimize includes in headers; forward declare.
- `static`/anonymous namespace for file-private symbols.
- One static lib per layer; executables link what they need. DLL only for hot-reload of game code (later).

## Naming (pick + stick)
- Namespace `kr::`. Types `PascalCase`, funcs `camelCase`, members `m_x`, globals `g_x`, constants `kFoo`.
- Macros `KR_` prefix.

## Tooling [GEA1 ch2]
- Git + small commits. CMake. clang-format + clang-tidy in CI.
- Sanitizers in debug: ASan/UBSan/TSan builds. [GEA1 §2.4]
- Profilers: Tracy-like in-house later (doc 05); external: RenderDoc, PIX, Nsight, perf/VTune. [GEA1 §2.3, RTR §18.1]

