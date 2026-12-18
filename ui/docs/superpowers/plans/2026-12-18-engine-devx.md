# Engine Finder and consumer experience Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Start an engine editor from C++ settings and navigate it through one extensible Finder.

**Architecture:** Core owns a display-independent picker, navigation and managed actions. Editor coordinates startup. Lua, ImGui and Neovim remain optional adapters.

**Tech Stack:** C++20, CMake, doctest, existing optional modules.

**Spec:** docs/superpowers/specs/2026-12-18-engine-devx-design.md

## Global Constraints

- Preserve P0/P1 calls, headless builds, engine ownership and theme-driven cell rendering.
- No new required dependencies. Test public headers with Korin's exceptions and RTTI disabled.
- Execute inline on feature/engine-p1. Keep existing mixed uncommitted files intact; record progress here instead of staging unrelated work.
- For each task run the named target first with its new tests (expected missing interface or behavior), then after implementation (zero failures). Build with `cmake --build build/p1-verify --target TARGET -j4` and run `build/p1-verify/tests/TARGET`.

## Review Focus

- Removed results must never trigger a different action by index.
- Cancel during play must not deliver picker keys or clicks to the game.
- Failed asset opens must not corrupt history or selection.
- Inactive dirty documents must block destructive operations.
- Invalid reloads must keep effective shortcuts and palette intact.

---

### Task 1: Finder model and cell UI

- [x] Add `tests/test_finder.cpp` to `tests/CMakeLists.txt`. Check fuzzy order, stable ties, `CHECK(finder.selected_id() == "player")` after appending results, duplicate IDs, UTF-8 deletion, empty results and wrap. Run `vimkorin_tests` red.
- [x] Add `core/include/vimkorin/finder.hpp`, `core/src/finder.cpp` and `core/CMakeLists.txt` entry. Define `FinderItem` (id, label, detail, preview), `FinderScope` (id, label, snapshot, confirm), `Finder::selected_id() const` returning string, query editing and subsequence scoring. Keep current result by ID on incremental updates.
- [x] Draw at most 10 rows and adjacent preview with Canvas. Share hit rectangles with pointer input, shrink to available cells, highlight matches, expose count, scope and help. Add `core/src/showcase.cpp` sample. Run `vimkorin_tests` green.

### Task 2: Startup and modal navigation

- [x] In `tests/test_editor_api.cpp` and `tests/test_input_router.cpp` test `REQUIRE(ed.start(config).ok)`, repeated start rejection, late target recovery, custom leader, timeout, Enter once, stale IDs, Escape, outside clicks and play isolation. Run `vimkorin_editor_tests` red.
- [x] In `editor/include/vimkorin/editor.hpp` and `editor/src/editor.cpp` add `EditorConfig` and `CommandResult Editor::start(const EditorConfig&)`. Validate names and factories, set scene/history, register views and optional hooks, apply layout then restore or choose initial page. Use Editor fallback with diagnostic for late targets.
- [x] In `core/include/vimkorin/workspace.hpp`, `core/src/workspace.cpp` and new `core/src/workspace_finder.cpp` implement `CommandResult Workspace::open_finder(std::string_view scope)` and `register_finder(FinderScope)` returning `CommandResult`. Wire `:Find`, double leader and f/v/a to configurable maps. Implement Workspaces and Views, role-based Inspector/GameView, recency, status click, help and scope switching. Preserve old tab mode. Route input before underlying panels and suppress matching releases in Editor/SDL. Run `vimkorin_editor_tests` green.

### Task 3: Files, assets and visits

- [x] In `tests/test_workspace.cpp` verify project-relative paths, case-insensitive routes, duplicate suffixes, missing views, bounded scanning, skipped directories, successful replay and `CHECK(ws.workspace_tab() == "Cena")` after rejected open. Run `vimkorin_tests` red.
- [x] Add `core/src/navigation.cpp` and declarations to Workspace. Implement `CommandResult open_resource(const std::filesystem::path&)`, `:Open`, Explorer and Files confirmation using one route table. Prepare views before callbacks, expose dirty metadata. Incrementally scan 128 entries per tick while searching or use supplied catalog; merge open documents first.
- [x] Implement `:Back`/`:Forward`, Alt+arrows and bidirectional workspace cycling. Bound visits at 100, prune closed destinations, record explicit jumps only and roll back failed visits. Run `vimkorin_tests` green.

### Task 4: Live text documents

- [x] In `sandbox/test_editor.cpp` exercise Cena → dirty player.cpp → metal.material → Back twice → Forward twice. Assert `CHECK(text->state().modified)` and cursor restoration. Check quit, close, load and split protection with hidden edits. Run `vimkorin_neovim_tests` red.
- [x] In Workspace and `core/src/navigation.cpp` retain inactive text views per split, reuse normalized paths, expose document next/previous/close commands and finder results. Track hidden dirty state through Explorer, quit, close, restore and backend cleanup. Save visible splits only. Run `vimkorin_neovim_tests` green.

### Task 5: Managed actions and optional Lua settings

- [x] Test `CHECK_FALSE(ws.register_action(duplicate).ok)` in `tests/test_workspace.cpp` and failed/repeated reloads in `lua/tests/test_lua_runtime.cpp`, including leader expansion, swaps, active binding protection and invalid colors. Run `vimkorin_tests` and `vimkorin_lua_tests` red.
- [x] Implement `CommandResult Workspace::register_action(Action)` in `core/src/actions.cpp` and Workspace header. Bind command, menu, help, shortcut and Actions results to one owner. Validate final names and exact global keys before publishing.
- [x] Extend `lua/include/vimkorin/lua/runtime.hpp` and `lua/src/runtime.cpp` with an opt-in startup collector, `vk.action.configure`, `vk.theme.configure` and staged layout. Reject legacy overwrites; allow action-only reload, restore omitted defaults, report restart requirements and preserve prior settings on failure. Pass resulting Palette to optional adapters. Run both targets green.

### Task 6: Typed Inspector

- [x] In `imgui/tests/test_imgui_panel.cpp` test `CHECK(writes == 1)` for multiple edits, rejection, deleted IDs, duplicate paths, undo and redo. Run `vimkorin_imgui_tests` red.
- [x] Add `imgui/include/vimkorin/imgui/fields.hpp` with `Fields<T>::bind(path, member, options)` returning `CommandResult`. Resolve by stable ID, validate all values, stage a copy and submit once through existing Inspector callbacks. Retain manual ECS hooks. Run `vimkorin_imgui_tests` green.

### Task 7: Consumer adoption and verification

- [x] Extend `examples/minimal/main.cpp` and `tests/consumer.cmake` for `start`, headless actions and custom scopes. Exercise sandbox startup, Entities, routed assets, shared palette and typed fields in `sandbox/editor.cpp`, `sandbox/main.cpp`, `sandbox/init.lua`. Document lifetimes, errors, shortcuts and migration in `README.md`.
- [x] Run `cmake --build build/p1-verify -j4`, `ctest --test-dir build/p1-verify -j4 --output-on-failure`, `git diff --check`. Require zero failures. Inspect Finder and narrow fallback at 1×/2×/3×.
- [x] Install to a temporary prefix, rebuild temporary `korin_ui_test` with Korin's flags (clang, `-Werror -fno-exceptions -fno-rtti`, engine untouched) and verify a custom scope and resource route. Fixed missing default member initializers it found.
- [ ] Independent review of the whole change set (not done yet).
