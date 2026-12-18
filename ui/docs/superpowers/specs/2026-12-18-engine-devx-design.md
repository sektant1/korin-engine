# Engine integration and customization

## Intent and approaches

Korin and third-party engines should be able to ship their own editor defaults and let users customize presentation without duplicating engine logic. The chosen approach is C++ registration with optional Lua overrides. C++ alone would be smaller but require rebuilding for presentation changes. Script-defined panels and fields would require a world access and lifetime contract beyond this work.

Keep the P0/P1 interfaces, headless builds, existing configuration scripts and visual defaults. The engine owns world data, callbacks, GPU resources, synchronization and the event loop. No new mandatory dependencies, reflection, scripting access to world objects or new renderer. The following interfaces illustrate the proposal; exact spelling is left to implementation.

## Consumer experience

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

- Only actions explicitly registered through the new interface are protected. Reject legacy Lua attempts to replace their commands, remove their menu items or overwrite/delete their active mappings. Identify the action and suggest `vk.action.configure`. Ordinary registrations retain legacy behavior. Direct low-level C++ mutation of managed entries is unsupported.
- Compare exact global normal-mode key sequences after expanding the configured leader. Validate the final set together, allowing swaps. Shared prefixes retain existing timeout behavior. Local bindings and unmapped built-in behavior retain existing dispatch precedence. Reserve keys intercepted before normal mappings.
- At startup return a diagnostic to the host on invalid user settings and keep valid C++ defaults usable. The sandbox reports the error and continues. Invalid engine defaults remain host errors. On reload keep the last valid presentation. Omitting a startup setting means reverting to its C++ default, so removing a changed palette or layout also requires restart.

## Verification

- [ ] Test renamed pages, ambiguous roles, unavailable factories and preservation of modified text.
- [ ] Test action dispatch through command, menu and shortcut; collisions, removal and repeated valid/invalid reloads.
- [ ] Test typed fields with rejected writes, deleted IDs, multiple edits in one commit and undo/redo.
- [ ] Test palette validation, startup precedence and unchanged defaults. Exercise sandbox with and without overrides.
- [ ] Update README and examples, run source and installed consumer tests, full suite and GPU checks. Rebuild a temporary Korin consumer using its compiler flags without editing the engine. Verify headless usage without Lua, ImGui, SDL or Vulkan.
