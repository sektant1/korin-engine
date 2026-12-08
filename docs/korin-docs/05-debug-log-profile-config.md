# 05 — Debug, Logging, Profiling, Config (`core/debug`, `core/config`)

## Logging [GEA1 §10.1]
- `KR_LOG(channel, verbosity, fmt, ...)`; channels = Core, Render, Asset, Physics… [GEA1 §10.1.3]
- Verbosity levels (Error/Warn/Info/Verbose), runtime-adjustable per channel. [GEA1 §10.1.2]
- Sinks: console, debugger output, file. The log file gets **all** output regardless of current verbosity/channel mask; flush after each write so a crash doesn't lose the last lines. [GEA1 §10.1.1, §10.1.4]
- Own printf-style formatter (or `std::format` if you allow it). No allocation per log call: format into thread-local buffer.
- Thread-safe: lock-free queue to a writer, or a mutex per sink.
- Compiled out (or channel-limited) in Shipping.

## Asserts & crash handling [GEA1 §3.2.3.3, §10.1.5]
- `KR_ASSERT(expr, fmt, ...)`: logs expr, file, line, message, then `debugBreak()`.
- Crash handler: catch signal/SEH, write log + callstack + build version to a crash report file.

## Debug draw [GEA1 §10.2]
API: `drawLine, drawCross, drawSphere, drawAABB, drawAxes, drawText(world pos)`, each with color, duration, depth-test flag. [GEA1 §10.2.1]
Callable from anywhere, any thread; queued and rendered by renderer at end of frame. Huge time saver for physics/AI/culling.

## In-game menus & console [GEA1 §10.3–10.4]
- Use ImGui for debug menus (allowed lib). [GEA1 §10.3.1]
- Console: register commands + CVars by name (StringId), autocomplete, history.

## Debug camera & pause [GEA1 §10.5]
Free-fly camera detached from game camera; pause game clock while rendering continues; single-step frame.

## Screenshots / capture [GEA1 §10.7]
Read back backbuffer → write PNG/BMP (own BMP/TGA writer is trivial).

## Profiling [GEA1 §10.8]
- Scoped CPU markers: `KR_PROFILE_SCOPE("name")` → records begin/end ticks per thread into ring buffers. [GEA1 §10.8.1.1]
- Hierarchical view + per-frame timeline (ImGui). Show per-thread lanes once jobs exist. [GEA1 §10.8.1, §8.6.4.8]
- GPU timings via timestamp queries per render pass. [RTR §18.3]
- Frame time graph always on in dev builds.
- Find the bottleneck before optimizing (CPU vs GPU, which stage). [RTR §18.2]

## Memory stats [GEA1 §10.9]
Per-tag current/peak bytes, allocation count, leak list at shutdown.

## Engine configuration [GEA1 §6.5]
- CVars: typed (bool/int/float/string), name, default, flags (saved, cheat, read-only). Like Quake cvars. [GEA1 §6.5.3.1]
- Load from JSON/INI at startup; command-line overrides; per-user file separate from defaults. [GEA1 §6.5.1–6.5.2]
- Changes at runtime via console/ImGui.
