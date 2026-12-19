# Engine integration and customization

## Intent and approaches

Korin and third-party engines should be able to ship their own editor defaults and let users customize presentation without duplicating engine logic. The chosen approach is C++ registration with optional Lua overrides. C++ alone would be smaller but require rebuilding for presentation changes. Script-defined panels and fields would require a world access and lifetime contract beyond this work.

Keep the P0/P1 interfaces, headless builds, existing configuration scripts and visual defaults. The engine owns world data, callbacks, GPU resources, synchronization and the event loop. No new mandatory dependencies, reflection, scripting access to world objects or new renderer. The following interfaces illustrate the proposal; exact spelling is left to implementation.

## Startup and navigation first

The user requested simpler startup and chose resource-directed navigation. Alternatives were a single central tab strip mixing unrelated views, or opening resources in arbitrary cross-workspace splits. Routing by type retains the tools appropriate to each resource and lets engines decide which views exist. Keep text splits inside Editor. Use the following startup and navigation flow as the first deliverable, followed by the action, field and palette improvements below.

```cpp
vimkorin::Editor editor;
vimkorin::EditorConfig config;
config.scene = scene_adapter;
config.layout.pages = {{"Cena", "game", "inspector", 36}, {"Materiais", "material", {}}};
config.views = {{"material", make_material_view}};
config.resources = {{".material", "Materiais", open_material},
                    {".scene", "Cena", open_scene}};
auto result = editor.start(config);
```

One optional `start` call accepts named settings, validates before publishing and reports failures through `CommandResult`. Defaults provide the existing Editor/GameView setup when no layout is supplied. Support project root, optional startup workspace, actions, sidebar factories, history, restore path and optional module hooks. Extensions supply callbacks from their own modules; no Lua/ImGui/Neovim headers in editor. Configure defaults, register factories/actions, collect user settings, finalize palette, attach text backend, apply layout, restore saved state or open initial page, in that order. Do not open lazy views until requested. Keep Editor usable when the GPU target is late; report unavailable startup pages and allow retry. Reject repeated successful start. Existing direct calls remain supported. Engine-owned callbacks and optional modules must have documented lifetimes.

### Finder as primary navigation

The user chose the interactive picker over permanent workspace tabs, a sidebar list or a menu-only switcher. The sandbox and `Editor::start` default to this navigation. Keep the previous tabbed interface for existing consumers. In finder mode show the active workspace in the status line (click to open), current path and `[+]` when modified. Keep local Explorer/Hierarchy tabs. No permanent document or workspace strip.

| Normal mode | Scope | Confirm |
| --- | --- | --- |
| `<leader><leader>` | Workspaces | Switch to a page. Previous first, current marked and remaining pages in recency then declaration order. |
| `<leader>f` | Files and assets | Open through resource routes. Show open and modified documents first. |
| `<leader>v` | Views | Focus a sidebar panel, text split or registered page view. |
| `<leader>a` | Actions | Run a registered action through the command registry. |

Expose `:Find [scope]` and C++ entry points. Support optional engine scopes such as Entities via a stable scope ID, label, snapshot of items with stable IDs, display text, detail and optional preview text, and a confirmation callback by ID returning `CommandResult`. Reject duplicate IDs within a scope. Revalidate stale results at activation. Providers own their data and supply cached lists; no engine state or GPU mutations on highlight. Use the same interface for built-ins where useful. Shortcuts are configurable and expandable with the configured leader.

Draw the modal through core Canvas. Use two adjacent square panels (results and preview) with theme tokens and whole cells. Hide preview first when narrow. Show up to ten results, selected `>`, count, match highlights and concise shortcuts. Fuzzy subsequence matching favors contiguous runs and word starts with stable ties. Changing query resets selection. Tab/Shift+Tab cycles scopes and clears query; arrows, Ctrl+j/k and Ctrl+n/p move selection. Support typing, backspace, mouse selection, wheel, Enter, Escape and outside-click cancellation. Consume input while open including in play mode. Avoid triggering during Insert, text composition, existing modal UI or active Inspector editing. Cancel restores focus, preserving all drafts and navigation history. Confirm once, showing failures on the command line. Only successful navigation changes recency. No automatic action execution.

Start with a bounded incremental project file scan while Files is active, using the configured root, relative paths, skipping hidden folders, build output, symlink traversal and inaccessible entries. Integrate pending work with tick/deadline; never scan the full tree on draw. Allow an engine asset catalog to supply results in place of scanning. Preview paths, destination and metadata without loading assets. Keep selected identity stable as results arrive. No background indexing service or content search.

### Resource routes

- Explorer activation, `:Open <path>` and public `open_resource(path)` share project-relative normalization and case-insensitive final-extension matching. Reject duplicate routes and unknown target pages during startup. Unmatched paths use the text backend. Engines can explicitly reject binary types via a failing handler. Existing `:edit` and text split commands stay text-only.
- A route targets a named page's central view and an engine callback receiving the resolved path and returning `CommandResult`. Prepare the destination first, invoke the handler once, focus the center on success. On failure preserve the previous page, focus and navigation history. Handlers must leave their world unchanged on failure and own asset loading, unsaved asset decisions and per-asset state. Back/forward can request a previous asset again; engines must handle repeated opens safely. Switching pages alone does not reload assets.
- For text, focus an existing view of the normalized path before opening another. Keep live documents per text split, reuse an empty clean view and preserve modified documents and cursor positions. Include inactive documents in dirty checks for close, quit, layout load, Explorer and last-view protection. Explicit document close respects existing force semantics. Saved layouts continue to restore visible splits only. No persistent navigation history in this iteration.

### Moving around

- With `start`, Ctrl+Tab / Ctrl+Shift+Tab cycle workspaces from any panel in Normal mode. Separate commands for next/previous sidebar tab and document, with configurable defaults (proposed Ctrl+PageDown/Up for documents, leader shortcuts for sidebar). Preserve Ctrl+h/j/k/l for spatial focus. Keep legacy contextual Ctrl+Tab for callers using the old startup path. Document shortcuts in help and support mouse selection. Do not intercept active text input, modal overlays or pending sequences.
- `:Back` / `:Forward` (proposed Alt+Left/Right) move through successful resource opens and explicit workspace switches. Remember page, central document or resource and focused view, excluding transient Explorer focus. Do not record individual cursor movements, internal focus steps, duplicate destinations or history replay. Drop forward entries on a new visit. Limit to 100 entries, prune closed destinations, reset when replacing layout. A failed jump leaves the current destination and stacks intact. History is separate from scene Undo and Neovim's jump list.
- Acceptance: start in Cena, open `player.cpp`, edit without saving, open `metal.material`, go back twice and forward twice. Verify exact view, cursor, drafts, selection and dirty flags for a host that preserves its asset state. Exercise missing backend, unavailable page, failed handler, duplicate path, conflicting shortcuts, insufficient space, dirty inactive tabs and unchanged legacy navigation.

## Direct interface for incremental adoption

```cpp
editor.register_action({.name = "BuildGame", .label = "Build game",
    .menu = "Build", .keys = "<leader>b", .run = build_game});
editor.register_buffer("profiler", make_profiler);
vimkorin::WorkspaceLayout layout;
layout.tabs = {"hierarchy", "explorer"};
layout.pages = {{"Cena", "game", "inspector", 36}, {"CPU", "profiler", {}}};
auto result = editor.configure_layout(layout);
```

Register factories, scene, actions and Inspector first. Load optional user presentation settings against the engine's defaults before opening the initial layout. Apply the resulting layout once, then restore saved splits. Show a complete example with error handling in the repository. No subclass required.

```lua
vk.action.configure("BuildGame", {menu = "Projeto", label = "Compilar", keys = "<F5>"})
vk.theme.configure {accent = "#FF8877"}
```

Use existing `vk.workspace.configure` for a complete alternative startup layout. Provide an opt-in startup path that collects a declaration before applying it so C++ defaults do not lock out Lua. Standalone `Runtime(Workspace&)` keeps its current behavior. Existing Lua commands, menus and mappings remain available.

## Behavior and trade-offs

1. Resolve `:GameView` and `:Inspector` by registered buffer type. Prefer the current page if it contains that type, then the first matching declaration in order. Focus the requested buffer, including when both roles share one page. Keep built-in names as defaults, retain lazy creation, and report unavailable types without switching away from modified text. Keep Explorer required and Editor as the base page. Saved layout format stays unchanged.
2. One opt-in C++ action binds an uppercase command, help, optional menu item and optional normal-mode mapping. Each entry dispatches through the registry. Reject duplicate names, invalid keys and collisions with existing bindings before mutation. Lua can move, rename, hide the menu item or clear/reassign the shortcut by stable command name. Update displayed shortcuts together with bindings. Restrict overrides to registered actions; existing low-level registrations remain independent. Return actionable errors naming the offending key, command or page.
3. Add an optional typed Inspector helper in `vimkorin::imgui`. Declare the path, member and metadata once, e.g. `fields.bind("Render.layer", &Entity::layer, options)`. Resolve live entities by stable ID for each read/write. For copyable records validate the complete change set, stage changes on a copy and pass the candidate to one host commit callback. Preserve engine validation, Undo/Redo and read-only/custom fields. Reject duplicate paths, unknown fields and type mismatches without partial writes. Keep `describe`/`apply` for ECS storage, computed fields and noncopyable objects. Never store pointers into the world between frames.
4. Allow Lua overrides of existing `Palette` tokens via strict `#RRGGBB` sRGB values. Validate keys and values before applying. Preserve original colors unless overridden. Apply at startup before creating the optional Neovim session and styling ImGui; pass the same resulting palette to all three. Font, metrics and spacing remain C++ settings. No live recoloring of running Neovim sessions.
5. Keep C++ defaults separate from Lua overrides. On reload, replace action overrides without duplicates; omitted overrides restore defaults. Changed layout or palette requires restart and returns a clear message; identical declarations are harmless. Validate proposed presentation changes as a batch before publishing. Failure preserves previously active presentation and live splits. This guarantee covers these new settings only, not arbitrary script side effects or legacy `vk.cmd` calls. Keep Lua optional and avoid a core dependency on Editor, ImGui or Lua.

## Integration defaults proposed after review

- Remember the last successfully routed path per page. An optional host query by path supplies asset dirty state for the finder and status line; without it display the path only. Asset save/close decisions remain with the host.
- When the requested initial view is unavailable, complete startup on Editor with a nonempty diagnostic. Retry by selecting the workspace once the resource is ready, without repeating `start`.
- Explicit next/previous document changes and finder jumps to a different split count as visits. Ordinary spatial focus and sidebar changes do not. Reopening the current destination is a no-op for history.
- Only actions explicitly registered through the new interface are protected. Reject legacy Lua attempts to replace their commands, remove their menu items or overwrite/delete their active mappings. Identify the action and suggest `vk.action.configure`. Ordinary registrations retain legacy behavior. Direct low-level C++ mutation of managed entries is unsupported.
- Compare exact global normal-mode key sequences after expanding the configured leader. Validate the final set together, allowing swaps. Shared prefixes retain existing timeout behavior. Local bindings and unmapped built-in behavior retain existing dispatch precedence. Reserve keys intercepted before normal mappings.
- At startup return a diagnostic to the host on invalid user settings and keep valid C++ defaults usable. The sandbox reports the error and continues. Invalid engine defaults remain host errors. On reload keep the last valid presentation. Omitting a startup setting means reverting to its C++ default, so removing a changed palette or layout also requires restart.

## Verification

- [ ] Test double leader with custom leader and timeout, fuzzy order, scopes, cancellation, stale entries, large folders, input isolation, keyboard/mouse parity and popup at 1×/2×/3×. Add a showcase sample and a sandbox Entities provider.

- [ ] Test renamed pages, ambiguous roles, unavailable factories and preservation of modified text.
- [ ] Test action dispatch through command, menu and shortcut; collisions, removal and repeated valid/invalid reloads.
- [ ] Test typed fields with rejected writes, deleted IDs, multiple edits in one commit and undo/redo.
- [ ] Test palette validation, startup precedence and unchanged defaults. Exercise sandbox with and without overrides.
- [ ] Update README and examples, run source and installed consumer tests, full suite and GPU checks. Rebuild a temporary Korin consumer using its compiler flags without editing the engine. Verify headless usage without Lua, ImGui, SDL or Vulkan.
