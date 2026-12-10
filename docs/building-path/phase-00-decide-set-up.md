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
- [ ] Root `CMakeLists.txt`; targets: `korin_core` (static), `korin_engine` (static), `korin_editor` (exe), `sandbox` (exe), `cooker` (exe), `korin_tests` (exe).
- [ ] Folders: `core/`, `engine/`, `editor/`, `sandbox/`, `tools/cooker/`, `tests/`, `vendor/`. Each module: `include/korin/<module>/` public, `src/` private. [doc 01 §Headers]
- [ ] `CMakePresets.json` with one preset per config × compiler (e.g. `linux-clang-debug`).

**M2 — configs & flags**
- [ ] Build configs Debug / Dev / Profile / Shipping → `KR_BUILD_DEBUG/DEV/PROFILE/SHIPPING`. [GEA1 §2.2.4]
- [ ] Warnings: `-Wall -Wextra -Wpedantic -Werror` (MSVC `/W4 /WX`). `-fno-exceptions -fno-rtti` (`/EHs-c- /GR-`). [GEA1 §3.2.3.2]
- [ ] Sanitizer presets: `asan` (ASan+UBSan), `tsan` (later used in Phase 11).
- [ ] Generate `compile_commands.json` (`CMAKE_EXPORT_COMPILE_COMMANDS=ON`) for clangd/clang-tidy.

**M3 — tooling**
- [ ] `.clang-format` (copy from `docs/korin-docs/.clang-format`), `.clang-tidy` with a small check set (bugprone-*, performance-*, readability-identifier-naming matching doc 14).
- [ ] `.editorconfig`, `.gitignore` (build dirs), `.gitattributes` (LFS patterns for future assets).
- [ ] Tiny test runner: `KR_TEST(name)`, `KR_CHECK(expr)`, `KR_CHECK_EQ(a,b)`, auto-registration, exit code ≠ 0 on fail (~100 lines).

**M4 — CI**
- [ ] GitHub Actions: matrix {configs} × {OS you target}; build + run tests; separate ASan job; clang-format check job.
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
- [ ] `cmake --preset <x> && cmake --build --preset <x>` works for all 4 configs on your OS.
- [ ] `sandbox` prints "hello" and its build config (`Debug`/`Dev`/…).
- [ ] Test runner runs ≥1 passing test; a deliberately failing test makes CI red.
- [ ] ASan job catches a deliberate heap overflow (try it once, then delete).
- [ ] CI green on every push; clang-format check enforced.
- [ ] Decisions table filled in `docs/00-overview.md`.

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
- _date — decision — why_

---
[Index](README.md) · [phase-01-platform-core-basics.md →](phase-01-platform-core-basics.md)
