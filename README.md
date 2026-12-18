# korin-engine

Small editor-driven 3D engine in C++20, built to make a Minecraft-like voxel game: an infinite,
procedurally generated, chunked 3D block world ([target game](docs/00-overview.md#target-game)). Roadmap: [`docs/building-path/README.md`](docs/building-path/README.md).
Design docs: [`docs/00-overview.md`](docs/00-overview.md).

## Build

Requirements: CMake ≥ 3.25, Ninja, and clang ≥ 18 / gcc ≥ 13 (Linux) or MSVC 2022 (Windows, from a
*x64 Native Tools* developer prompt).

The editor UI (`ui/`) also needs FreeType; Vulkan + glslc, SDL3 and GLFW turn on its backends, and
Lua, msgpack, Dear ImGui and doctest are downloaded at configure time. Without FreeType `ui/` is
skipped. Tests that need a display and a GPU carry the ctest label `gpu`: run them with
`ctest --preset linux-clang-debug-gpu`.

```sh
cmake --list-presets                      # <os>-<compiler>-<config>, plus linux-clang-asan / -tsan
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug
./build/linux-clang-debug/sandbox/sandbox
./build/linux-clang-debug/ui/sandbox/korin_ui_sandbox   # the editor UI, standalone
```

Configs: `debug`, `dev` (optimized + asserts, daily work), `profile`, `shipping` (LTO).
Every preset builds into `build/<preset>/`. clangd reads `build/linux-clang-debug/compile_commands.json`
(see `.clangd`).

## Layout

| Folder | What |
|---|---|
| `core/` | `korin_core` static lib: platform, memory, containers, math, … |
| `engine/` | `korin_engine` static lib: loop, input, RHI, renderer, world, … |
| `ui/` | `korin::ui*` static libs: the vim-modal editor UI, frame_time look ([`ui/README.md`](ui/README.md)) |
| `editor/` | `korin_editor` exe |
| `sandbox/` | `sandbox` exe: test scenes / game |
| `tools/cooker/` | `cooker` exe: offline asset pipeline |
| `tests/` | `korin_tests` exe (`KR_TEST`, `KR_CHECK`, `KR_CHECK_EQ`) |
| `vendor/` | third-party code (allowlist in doc 00) |
| `cmake/` | build configs, sanitizers, per-target options |

Each module keeps public headers in `include/korin/<module>/` and private code in `src/`.

## Formatting

`clang-format` 22.1.8 (same as CI): `git ls-files '*.h' '*.cpp' | xargs clang-format -i`.
