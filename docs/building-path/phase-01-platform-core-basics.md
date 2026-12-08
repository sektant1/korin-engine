# Phase 1 — Platform + core basics (1–2 weeks)

**Goal:** a window that opens, measures time, logs, and asserts.

**Build:**
- Types + platform detect. [doc 02]
- Hi-res timer (u64 ticks). [GEA1 §8.5.3–8.5.4]
- Window + event pump (Win32 and/or X11/Wayland). [GEA1 §8.3.1]
- Log (channels, verbosity, file mirror) + `KR_ASSERT` + `debugBreak`. [GEA1 §10.1, §3.2.3.3]
- Explicit `startUp()/shutDown()` per subsystem, ordered in `main`. [GEA1 §6.1.2]
- File read/write (sync) + path utils. [GEA1 §7.1.1–7.1.2]

**Read:** GEA1 §1.5.5, §7.1, §8.1–8.5, §10.1. Doc 02, 05, 07.

**Done when:** window opens/closes cleanly, title shows FPS + frame ms, log file written, assert breaks in debugger.

---
[← phase-00-decide-set-up.md](phase-00-decide-set-up.md) · [Index](README.md) · [phase-02-memory-containers-strings.md →](phase-02-memory-containers-strings.md)
