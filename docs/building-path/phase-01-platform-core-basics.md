# Phase 1 — Platform + core basics (1–2 weeks)

> **Folders:** `core/platform`, `core/debug`, `core/base` · **Needs:** Phase 0 · **Unlocks:** Phase 2, 4
> **Docs:** [02 platform](../02-platform.md), [05 debug/log](../05-debug-log-profile.md), [07 loop/startup](../07-gameloop-time-input.md), [01 rules](../01-coding-rules.md)

## Goal
A window that opens, measures time, logs, and asserts — through your own platform API, with OS headers hidden.

## Why now
Every system above needs time, files, logs and asserts. The platform layer is the only place that includes OS headers; getting that seam right now keeps the whole engine portable. [GEA1 §1.5.5]

## Concepts — be able to explain
- [ ] Why OS headers stay out of public headers; compile-time backend selection vs virtual. [doc 02 Rules]
- [ ] Event pump: how Win32 messages / X11 events / Wayland dispatch work, and why the loop must not block. [GEA1 §8.3.1]
- [ ] Hi-res timer: QPC / `clock_gettime(CLOCK_MONOTONIC)`; why u64 ticks, not float seconds. [GEA1 §8.5.3–8.5.4]
- [ ] Static init order fiasco → explicit `startUp()/shutDown()`. [GEA1 §6.1]
- [ ] Assert vs error vs log; three kinds of error. [GEA1 §3.2, doc 01]
- [ ] UTF-8 internally, UTF-16 at the Win32 boundary. [GEA1 §6.4.4.3]

## Tasks
**M1 — base**
- [ ] `types.h`: `u8..u64, i8..i64, f32, f64, usize, b32`; `KR_STATIC_ASSERT` sizes.
- [ ] `platform_detect.h`: `KR_PLATFORM_*`, `KR_COMPILER_*`, `KR_ARCH_*`.
- [ ] `KR_FORCEINLINE`, `KR_LIKELY`, `KR_UNUSED`, `KR_COUNTOF` helpers.

**M2 — debug basics**
- [ ] `debugBreak()`, `isDebuggerAttached()`, `outputDebugString()`.
- [ ] `KR_ASSERT(expr, fmt, ...)` + `KR_ASSERT_SLOW`, stripped per config. [GEA1 §3.2.3.3]
- [ ] Log: channels, verbosity, sinks (stdout, debugger, file), file gets everything + flush. [GEA1 §10.1]
- [ ] Crash handler: SEH / signals → write log tail + stack trace. [doc 05]

**M3 — time & files**
- [ ] `readHiResTimer()`, `ticksPerSecond()`; `Stopwatch` helper. [GEA1 §8.5.3]
- [ ] Sync file read/write, `fileSize`, `fileExists`, `mapFile` (optional now). [GEA1 §7.1.2]
- [ ] Path utils: normalize to `/`, join, extension, filename, parent. [GEA1 §7.1.1]
- [ ] Executable dir + working dir query.

**M4 — window**
- [ ] `Window` create/destroy, `pumpEvents()`, `shouldClose()`, resize, focus, `nativeHandle()`. [doc 02]
- [ ] Events into a platform event queue (key, mouse, resize, close, focus) — Phase 4 consumes it.
- [ ] Second backend stub (compiles, maybe untested) to keep the API honest. [doc 00]

**M5 — startup**
- [ ] `main` calls `log.startUp()` → `platform.startUp()` → … and shuts down in reverse. [GEA1 §6.1.2]

## Sketch
```cpp
namespace kr::platform {
  struct WindowDesc { const char* title; u32 width, height; bool resizable; };
  struct Window;                       // opaque
  Window* createWindow(const WindowDesc&);
  void    pumpEvents(Window*);         // never blocks
  bool    shouldClose(const Window*);
  void*   nativeHandle(const Window*); // only for RHI surface
  u64     readHiResTimer();
  u64     ticksPerSecond();
}
```

## Learn
**Read first (books):** GEA1 §1.5.5, §3.2, §6.1, §7.1, §8.1–8.5, §10.1. Doc 02, 05, 07.

**Online**
- *Handmade Hero* (Casey Muratori) — days 1–25: Win32 platform layer, timing, live-coded from scratch.
- Microsoft Learn: "Get Started with Win32 and C++" (window, message loop); "Acquiring high-resolution time stamps".
- *The Wayland Protocol* — Drew DeVault (wayland-book.com). Xlib Programming Manual (for X11 route).
- `man 2 clock_gettime`, `man 7 signal`, `man 3 backtrace`.
- Bruce Dawson (randomascii.wordpress.com) — crash dumps, debugging Windows.

**Code to read**
- *sokol_app.h* (floooh) — compact multi-OS window+event layer in one file.
- *GLFW* `src/` — per-OS backends behind one API (x11_window.c, win32_window.c).
- *RGFW* — single-header window lib, small enough to read in an evening.

## Definition of Done
- [ ] Window opens/closes cleanly, resizes without crash; close button exits loop.
- [ ] Title shows FPS + frame ms from hi-res timer.
- [ ] Log file written next to exe with all channels; crash leaves last lines in it.
- [ ] `KR_ASSERT(false)` breaks into debugger in Debug; compiled out in Shipping.
- [ ] No OS header in any `include/korin/**` file (grep check in CI).
- [ ] Unit tests: path utils, timer monotonic, file round-trip.

## Verify
```sh
grep -rE '#include <(windows|X11|unistd|wayland)' core/*/include && echo "LEAK"
```
Run sandbox under ASan; resize window 50× quickly; kill with SIGINT → log flushed.

## Pitfalls
- Blocking `GetMessage`/`XNextEvent` → use `PeekMessage` / `XPending` loops.
- Float seconds as absolute time → precision loss after hours. [GEA1 §8.5.4]
- Logging with heap allocs per call → slow and recursive once allocators log.
- Windows: DPI awareness off → blurry window; set per-monitor DPI aware.

## Stretch
- Virtual memory API (`reserve/commit`) now — Phase 2 wants it. [GEA1 §3.5.2]
- DynLib load (for later game-code hot reload).
- Stack trace symbolization (DbgHelp / `addr2line`).

## Notes / decisions log
- _X11 or Wayland first? —_

---
[← phase-00-decide-set-up.md](phase-00-decide-set-up.md) · [Index](README.md) · [phase-02-memory-containers-strings.md →](phase-02-memory-containers-strings.md)
