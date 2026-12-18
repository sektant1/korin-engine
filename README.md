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
make                 # configure + build linux-clang-debug (make help lists every shortcut)
make test            # unit tests, no window or GPU
make ui              # the editor UI, standalone; make showcase for every component
make run             # the game sandbox
make PRESET=linux-gcc-dev test   # any shortcut on any preset
```

The shortcuts wrap the presets; plain CMake works the same:

```sh
cmake --list-presets                      # <os>-<compiler>-<config>, plus linux-clang-asan / -tsan
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug
./build/linux-clang-debug/sandbox/sandbox
```

Configs: `debug`, `dev` (optimized + asserts, daily work), `profile`, `shipping` (LTO).
Every preset builds into `build/<preset>/`; downloaded dependencies are shared by all presets in
`build/_deps/`, so a new preset configures in about a second. clangd reads `build/linux-clang-debug/compile_commands.json`
(see `.clangd`).

## Layout

| Folder | What |
|---|---|
| `core/` | `korin_core` static lib: platform, memory, containers, math, … |
| `engine/` | `korin_engine` static lib: loop, input, RHI, renderer, world, … |
| `ui/` | `korin::ui*` static libs: the vim-modal editor UI, frame_time look ([`ui/README.md`](ui/README.md)) |
| `editor/` | `korin_editor` exe: hierarchy, game view and inspector on `korin::ui_editor` (`make editor`) |
| `sandbox/` | `sandbox` exe: test scenes / game |
| `tools/cooker/` | `cooker` exe: offline asset pipeline |
| `tests/` | `korin_tests` exe (`KR_TEST`, `KR_CHECK`, `KR_CHECK_EQ`) |
| `vendor/` | third-party code (allowlist in doc 00) |
| `cmake/` | build configs, sanitizers, per-target options |

Each module keeps public headers in `include/korin/<module>/` and private code in `src/`.

## Formatting

`clang-format` 22.1.8 (same as CI): `git ls-files '*.h' '*.cpp' | xargs clang-format -i`.
