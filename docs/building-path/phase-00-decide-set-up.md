# Phase 0 — Decide & set up (1–2 days)

**Goal:** repo builds an empty exe on your OS, with rules locked in.

**Build:**
- Decide: target OS (doc 02), graphics API (doc 09), math conventions (doc 04). Write the choices into `docs/00-overview.md`.
- CMake skeleton: `core/`, `engine/`, `editor/`, `sandbox/`, `tools/cooker/`, `tests/`, `third_party/`.
- Build configs Debug / Dev / Profile / Shipping + `KR_BUILD_*` macros. [GEA1 §2.2.4]
- Compiler flags: warnings as errors, `-fno-exceptions -fno-rtti`, ASan/UBSan build. [GEA1 §3.2.3.2, §2.4]
- clang-format, clang-tidy, CI (GitHub Actions) building all configs.
- Tiny test runner (own `KR_TEST` macro, ~100 lines).

**Read:** GEA1 ch1 (esp. §1.5), ch2, §3.1–3.3. Doc 00, 01.

**Done when:** CI green on all configs; `sandbox` prints "hello".

---
[Index](README.md) · [phase-01-platform-core-basics.md →](phase-01-platform-core-basics.md)
