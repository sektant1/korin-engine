# Engine integration implementation plan

**Goal:** Let a host display its scene and render target through a small public interface, with no sandbox code.

**Architecture:** `Editor` extends `Workspace` and owns per-frame CPU resources. `GameView` accepts a borrowed texture ID. Scene callbacks exchange stable IDs and node snapshots. Input routing distinguishes the game, editor and panels. The engine owns platform and GPU lifetimes.

**Tech stack:** C++20, CMake, doctest, optional SDL3, Dear ImGui and Vulkan.

**Spec:** Six P0 integration items requested in chat.

## Checks

- [x] Test and extract `GameView` with texture replacement and letterboxing.
- [x] Test and expose `Editor` with automatic draw list and scale management.
- [x] Bind scene selection and refresh hierarchy after accepted Inspector edits.
- [x] Route keyboard and pointer events, including releases after focus changes.
- [x] Migrate the sandbox and add a standalone minimal consumer.
- [x] Build and run that consumer through `add_subdirectory` and installed `find_package`; run the repository suite and sandbox.
- [x] Link a temporary consumer against `korin_engine` using its Clang Debug preset and the installed editor package.
