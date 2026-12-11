# 02 — Platform Independence Layer (`core/platform`)

Purpose: only place that includes OS headers. Everything above sees one API. [GEA1 §1.5.5, Fig 1.18]
Reasons to wrap: (1) OS APIs differ, (2) insulate from future swaps. [GEA1 §1.5.5]

## Modules
| Module | API sketch | Backends |
|---|---|---|
| Detect | `KR_PLATFORM_WINDOWS/LINUX`, `KR_COMPILER_*`, `KR_ARCH_X64/ARM64` | macros |
| Types | `u8..u64, f32, f64, usize, b32` | one header |
| Window | `createWindow(desc)`, `pumpEvents()`, `shouldClose()`, native handle for RHI | Win32 / X11 or Wayland / Cocoa |
| Time | `readHiResTimer() -> u64 ticks`, `ticksPerSecond()` | QPC / clock_gettime(MONOTONIC) [GEA1 §8.5.3] |
| File | `open/read/write/close`, `fileSize`, `mapFile`, async read (doc 08) | Win32 / POSIX [GEA1 §7.1.2] |
| Path | normalize, join, extension, search paths | own code [GEA1 §7.1.1] |
| Threads | `Thread`, `setAffinity`, `setName`, `sleep`, `yield` | Win32 / pthreads [GEA1 §4.4.6] |
| Sync | `Mutex`, `CondVar`, `Semaphore`, `Atomic<T>`, `SpinLock` | OS + `<atomic>` [GEA1 §4.6, §4.9] |
| Fibers (later) | `createFiber`, `switchToFiber` | Win32 fibers / ucontext / asm [GEA1 §4.4.7] |
| DynLib | `load`, `symbol`, `unload` (game-code hot reload) | LoadLibrary / dlopen |
| Virtual memory | `reserve`, `commit`, `decommit`, `pageSize` | VirtualAlloc / mmap [GEA1 §3.5.2] |
| Debug | `debugBreak()`, `isDebuggerAttached()`, stack trace, `outputDebugString` | [GEA1 §10.1.1] |

## Rules
1. OS headers (`windows.h`, `X11/*`, `unistd.h`) only in `src/platform/<os>/*.cpp`. Never in public headers.
2. Backend chosen at compile time (separate .cpp per OS, CMake picks), **not** virtual calls.
3. Public structs are opaque handles or POD; no `HWND` in API — expose `void* nativeHandle()` only for RHI surface creation.
4. Window events → engine event queue (keyboard, mouse, resize, focus, close). Input system (doc 07) reads that queue.
5. Wide strings only at the Win32 boundary; engine is UTF-8 everywhere. [GEA1 §6.4.4.3]
6. Timer returns integer ticks; conversion to seconds happens above. [GEA1 §8.5.4]

## Target OS options (decided: Linux + Windows, see doc 00 "Decisions")
| Option | Pros | Cons |
|---|---|---|
| Windows only | D3D12 available, PIX, most players | locks out Linux dev |
| Linux only | your dev box?, Vulkan/GL, perf tools | fewer players, windowing split X11/Wayland |
| Both | keeps abstraction honest | 2x testing |
Suggestion: write both backends for window/file/time/thread from start (each is small). For Linux window pick X11 first (works on XWayland) or Wayland via libdecor; note both are "OS SDKs", OK under the allowlist.

## Done when
Sandbox opens a window on target OS, prints frame time from hi-res timer, closes cleanly.
