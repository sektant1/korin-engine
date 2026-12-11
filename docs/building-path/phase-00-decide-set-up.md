# Phase 0 — Decide & set up (1–2 days)

> **Folders:** repo root, `cmake/`, `.github/workflows/`, `tests/` · **Needs:** nothing · **Unlocks:** Phase 1
> **Docs:** [00 overview](../00-overview.md), [01 coding rules](../01-coding-rules.md), [14 C++ style](../14-cpp-style.md)

## Goal
Repo builds an empty exe on your OS, in every config, with rules locked in and CI watching.

## Why now
Every later phase leans on: one-command build, sanitizers, tests, CI. Adding them later means fixing hundreds of warnings at once. Decisions (OS, API, math conventions) change folder layout and code shape — make them once, write them down.

## Concepts — be able to explain
- [ ] Compile → link pipeline; static vs shared libs; what a translation unit is. [GEA1 §2.2]
- [ ] Why Debug / Dev / Profile / Shipping differ (opt level, asserts, logging). [GEA1 §2.2.4]
- [ ] What ASan / UBSan / TSan catch, and why they can't run together (ASan+TSan). [GEA1 §2.4]
- [ ] Cost of exceptions/RTTI and why engines turn them off. [GEA1 §3.2.3.2]
- [ ] CMake targets + `target_*` properties ("modern CMake") vs global flags.

## Decisions to write into `docs/00-overview.md`
| Decision | Options | Where discussed |
|---|---|---|
| Target OS | Windows / Linux / both | [doc 02](../02-platform.md) |
| Graphics API | GL 4.6 / Vulkan 1.3 / D3D12 / … | [doc 09](../09-renderer.md) |
| Math conventions | handedness, column vectors, storage, up axis, depth range | [doc 04](../04-math.md) |
| Compiler(s) | clang / gcc / MSVC | doc 01 |
| Third-party folder | `vendor/` (exists in repo) | doc 00 allowlist |

## Tasks
**M1 — skeleton**
- [x] Root `CMakeLists.txt`; targets: `korin_core` (static), `korin_engine` (static), `korin_editor` (exe), `sandbox` (exe), `cooker` (exe), `korin_tests` (exe).
- [x] Folders: `core/`, `engine/`, `editor/`, `sandbox/`, `tools/cooker/`, `tests/`, `vendor/`. Each module: `include/korin/<module>/` public, `src/` private. [doc 01 §Headers]
- [x] `CMakePresets.json` with one preset per config × compiler (e.g. `linux-clang-debug`).

**M2 — configs & flags**
- [x] Build configs Debug / Dev / Profile / Shipping → `KR_BUILD_DEBUG/DEV/PROFILE/SHIPPING`. [GEA1 §2.2.4]
- [x] Warnings: `-Wall -Wextra -Wpedantic -Werror` (MSVC `/W4 /WX`). `-fno-exceptions -fno-rtti` (`/EHs-c- /GR-`). [GEA1 §3.2.3.2]
- [x] Sanitizer presets: `asan` (ASan+UBSan), `tsan` (later used in Phase 11).
- [x] Generate `compile_commands.json` (`CMAKE_EXPORT_COMPILE_COMMANDS=ON`) for clangd/clang-tidy.

**M3 — tooling**
- [x] `.clang-format` (copy from `docs/korin-docs/.clang-format`), `.clang-tidy` with a small check set (bugprone-*, performance-*, readability-identifier-naming matching doc 14).
- [x] `.editorconfig`, `.gitignore` (build dirs), `.gitattributes` (LFS patterns for future assets).
- [x] Tiny test runner: `KR_TEST(name)`, `KR_CHECK(expr)`, `KR_CHECK_EQ(a,b)`, auto-registration, exit code ≠ 0 on fail (~100 lines).

**M4 — CI**
- [x] GitHub Actions: matrix {configs} × {OS you target}; build + run tests; separate ASan job; clang-format check job.
- [ ] Cache build dir (ccache/sccache) once builds get slow.

## Sketch
```cpp
// tests/test.h
#define KR_TEST(name) static void name(); static kr::test::Reg name##_reg{#name, name}; static void name()
#define KR_CHECK(e)   do { if (!(e)) kr::test::fail(__FILE__, __LINE__, #e); } while (0)
```

## Learn
**Read first (books):** GEA1 ch1 (esp. §1.5 layering), ch2 (tools), §3.1–3.3 (C++ & data). Doc 00, 01, 14.

**Online**
- *An Introduction to Modern CMake* — Henry Schreiner (cliutils.gitlab.io/modern-cmake).
- *Professional CMake* — Craig Scott (book; best deep reference).
- CMake docs: `cmake-presets(7)`, `cmake-buildsystem(7)`.
- Clang docs: AddressSanitizer, UndefinedBehaviorSanitizer, ThreadSanitizer pages.
- GitHub Actions docs: "Using a matrix for your jobs".
- Compiler Explorer (godbolt.org) — check what your flags actually do.

**Code to read**
- Any small engine's CMake: e.g. *Handmade Hero* build scripts (minimal), *sokol* samples CMake, *Wicked Engine*.

## Definition of Done
- [x] `cmake --preset <x> && cmake --build --preset <x>` works for all 4 configs on your OS.
- [x] `sandbox` prints "hello" and its build config (`Debug`/`Dev`/…).
- [x] Test runner runs ≥1 passing test; a deliberately failing test makes CI red.
- [x] ASan job catches a deliberate heap overflow (try it once, then delete).
- [ ] CI green on every push; clang-format check enforced.
- [x] Decisions table filled in `docs/00-overview.md`.

## Verify
```sh
cmake --preset linux-clang-debug && cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug   # or ./build/.../korin_tests
```

## Pitfalls
- Global `add_compile_options` leaking into `vendor/` code → warnings-as-errors breaks on 3rd-party. Apply warnings per target.
- Over-engineering CMake (custom functions for everything). Keep it boring until it hurts.
- Skipping CI "for now" — it never gets added.

## Stretch
- Unity/jumbo build option; precompiled header for `core`.
- `clang-tidy` in CI as non-blocking job first, blocking later.
- Build-time report (`-ftime-trace`) to watch header bloat.

## Notes / decisions log
- 2026-12-11 — Linux + Windows, Vulkan 1.3, doc-04 math conventions — see the decisions table in doc 00.
- 2026-12-11 — CMake layout: `cmake/KorinBuildConfigs.cmake` (4 configs, per-config flags, LTO in Shipping), `cmake/KorinSanitizers.cmake` (`KORIN_SANITIZER=none|asan|tsan`), `cmake/KorinTargetOptions.cmake` (`korin_build_settings` interface target, `korin_target_warnings()`, `korin_add_executable()`). Warnings are PRIVATE per target so `vendor/` never sees `-Werror`; sanitizer flags are global on purpose (all code must be instrumented).
- 2026-12-11 — `KR_BUILD_*` + `-fno-exceptions -fno-rtti` travel through `korin_build_settings`, linked PUBLIC by `korin_core`, so every consumer of engine headers compiles the same way. `korin/core/build_config.h` static_asserts exactly one switch is 1.
- 2026-12-11 — UBSan `vptr` needs RTTI → `-fno-sanitize=vptr` in the asan preset.
- 2026-12-11 — MSVC adds `/EHsc /GR` to `CMAKE_CXX_FLAGS` by default; stripped so they don't fight `/EHs-c- /GR-` (D9025).
- 2026-12-11 — Test runner: checks are non-fatal (test keeps running, failure recorded). `KR_CHECK` on constant expressions would trip MSVC C4127 under `/WX`; use `KR_CHECK_EQ` (goes through references) for compile-time values.
- 2026-12-11 — Verified locally: all 8 Linux presets (clang+gcc × 4 configs) build, tests pass, `sandbox` prints config. A deliberate `KR_CHECK_EQ(2 + 2, 5)` made `korin_tests` exit 1; a deliberate `p[4]` write on `new int[4]` was caught by ASan (`heap-buffer-overflow`) and failed ctest. Both removed afterwards. TSan preset builds and passes.
- 2026-12-11 — Not verified locally: Windows/MSVC presets (no Windows box; CI is the first run) and `.clang-tidy` (clang-tidy not installed; CI runs it as a non-blocking job). ccache deferred until builds get slow.
- clang-format is pinned to 22.1.8 in CI (`pip install clang-format==22.1.8`) to match local output; bump both together.

---
[Index](README.md) · [phase-01-platform-core-basics.md →](phase-01-platform-core-basics.md)
