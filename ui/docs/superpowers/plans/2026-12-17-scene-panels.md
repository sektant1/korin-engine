# Scene panels Implementation Plan

**Goal:** Select scene nodes reliably and edit per-entity drafts with Apply and Revert.

**Architecture:** Keep tree geometry and input in core. Bind sandbox fields to a reusable Inspector in the optional ImGui module.

**Tech Stack:** C++20, Dear ImGui, doctest.

**Spec:** `docs/design-guide/design-guide.md` sections 6.3 and 6.14, with monochrome node symbols requested for Hierarchy.

## Global Constraints

Use theme geometry and the embedded font. Preserve existing in-progress files in this checkout.

## Review Focus

Folded selection, narrow panels, stale cursor after scene changes, draft isolation and keyboard input during text editing.

### Task 1: Hierarchy

- [x] Reproduce selection shifts, search feedback and missed clicks in `tests/test_hierarchy.cpp`.
- [x] Route clicks through `Buffer::mouse` in `core/src/workspace.cpp`. Use the same `TreeLayout` for drawing and hit testing in `core/src/hierarchy.cpp`.
- [x] Verify `ctest --preset debug -R hierarchy`.

### Task 2: Inspector

- [x] Test `:w`, `u` and selection changes in `imgui/tests/test_imgui_panel.cpp`.
- [x] Add `imgui::Inspector` with grouped fields and draft storage; bind `sandbox/main.cpp` to scene IDs from task 1.
- [x] Build `cmake --build --preset debug` and run `ctest --preset debug`.

### Task 3: Workspace tabs

- [x] Test shared sidebar, main text preservation and layout round trip in `sandbox/test_editor.cpp`.
- [x] Implement reusable sidebar and main tabs in Workspace, with mouse and Ctrl+Tab switching.
- [x] Verify the sandbox and document host integration.
- [x] Check the Inspector palette against the original editor reference and verify the seven grid icons at 1x, 2x and 3x.
- [x] Align the workspace tab strip with the main buffer, leaving the sidebar and Inspector independent.
