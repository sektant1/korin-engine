# vim-korin

A vim-modal, text-grid editor UI library for game engines: split windows, modal keys,
`:` commands and a Quake-style console, in the frame_time look
(`docs/design-guide/design-guide.md`). It is consumed like Dear ImGui: your engine owns the window,
the GPU device and the swapchain; vim-korin builds draw data and optional backends
render it.

| Target              | What it is                                        | Needs            |
|---------------------|---------------------------------------------------|------------------|
| `vimkorin::core`    | theme, layout, widgets, font atlas, `DrawData`    | FreeType         |
| `vimkorin::editor`  | workspace, GameView, scene selection, input routing | core            |
| `vimkorin::imgui`   | Inspector and custom panels                      | editor, Dear ImGui |
| `vimkorin::vulkan`  | renders a `DrawList` into your command buffer     | Vulkan 1.3       |
| `vimkorin::opengl3` | renders a `DrawList` with OpenGL 3.3 / GLES 3     | a GL context (no GL headers or lib) |
| `vimkorin::sdl3`    | DPI scale and key translation                     | SDL3             |
| `vimkorin::glfw`    | DPI scale and key translation                     | GLFW 3.3         |
| `vimkorin::app`     | standalone window + swapchain helper              | SDL3, Vulkan     |
| `vimkorin::lua`     | `init.lua` config with a Neovim-shaped `vk` API   | Lua 5.4 (fetched)|
| `vimkorin::neovim`  | text views backed by an embedded `nvim --embed`   | Linux, `nvim` at run time |

`vimkorin::neovim` is optional (`-DVIMKORIN_NEOVIM=OFF`). It starts one `nvim` per
`neovim::Session` with a bundled config (`--clean`, no user config or plugins) whose
colors are generated from the `Palette`. Tested with Neovim 0.13-dev; it refuses API
levels below 11 (Neovim 0.9).

## Use it from an engine

Run the [minimal consumer](examples/minimal/main.cpp) from this checkout with
CMake 3.25+, C++20 and FreeType. It selects an entity and verifies the image
command for a placeholder texture ID without opening a window.

```sh
cmake -S examples/minimal -B build/minimal -DVIMKORIN_SOURCE_DIR="$PWD"
cmake --build build/minimal
ctest --test-dir build/minimal --output-on-failure
```

For an installed package, replace `-DVIMKORIN_SOURCE_DIR=...` with
`-DCMAKE_PREFIX_PATH=/path/to/install`. The example uses
`find_package(vimkorin CONFIG REQUIRED COMPONENTS editor)`. Request `sdl3`
and `vulkan` too if you use those backends. For an engine with its own
backends, link only `vimkorin::editor` and disable `VIMKORIN_BACKEND_SDL3`
and `VIMKORIN_BACKEND_VULKAN` before adding the source directory.

### Starting an editor

One `Editor::start(config)` call sets up an engine editor. It validates first and
reports failures as a `CommandResult` naming the offending view, action, key or page.

```cpp
vimkorin::Editor editor;
vimkorin::EditorConfig config;
config.scene = scene_adapter;
config.layout.pages = {{"Cena", "game", "inspector", 36}, {"Materiais", "material", {}}};
config.views = {{"material", make_material_view}};
config.root = project_dir;
config.resources = {{".material", "Materiais", open_material}, {".scene", "Cena", open_scene}};
config.actions = {{.name = "BuildGame", .label = "Build game", .menu = "Build",
                   .keys = "<leader>b", .run = build_game}};
config.setup = [&](vimkorin::Editor&) { return lua.load_config(init_lua); };  // optional
config.text = [](const vimkorin::Palette& p) { return make_neovim(p); };        // optional
config.initial_workspace = "Cena";
auto result = editor.start(config);
```

Order: actions and factories, then `setup` (user settings: they see the actions and
may declare their own layout), then the final palette, the text backend, the layout,
and a restored layout or the initial workspace. A second `start` fails. An initial
workspace whose view is not ready yet (a late render target) leaves the editor on
**Editor** with a message in `result.message`; selecting it later works.

The engine owns everything the callbacks capture: keep it alive while the editor
uses it. Route handlers receive the resolved path, load the asset and return a
failure without touching the world if they can't; the editor then stays where it
was. Back/Forward may open an asset again, so opens must be repeatable.

**Finder.** After `start` the editor navigates through one picker instead of
workspace tabs. `<leader><leader>` workspaces, `<leader>f` files and assets,
`<leader>a` actions; `:Find [scope]` does the same. Tab and
Shift+Tab switch scope, arrows, Shift+j/k or Ctrl+j/k move, Enter confirms, Alt+1…9 and
Alt+0 open the numbered row (1–10) at once, Esc or a click outside cancels. In
Files, Ctrl+v opens the file in a vertical split and Ctrl+x in a horizontal one;
rows show the file name, then its folder; unsaved and open documents come first,
then shallow paths. A scope can add such keys with `FinderScope::alternates`. Engine scopes (entities, prefabs) use
`register_finder({id, label, snapshot, confirm})` with stable item IDs.
`:Open path`, the explorer and `open_resource(path)` share the route table;
`:Back` / `:Forward` (Alt+Left/Right) walk resource opens and workspace switches;
Ctrl+Tab cycles workspaces; `:NextDocument`, `:PreviousDocument` and
`:CloseDocument[!]` cycle the documents kept per text split, whose unsaved
changes still block quit, close and layout loads.

**Actions.** `register_action` (or `config.actions`) binds an uppercase command,
its `:help` line, an optional menu item and an optional Normal-mode shortcut to one
owner. Duplicate names, invalid keys and keys already mapped are refused before
anything changes.

**User settings (Lua).** With `vimkorin::lua::Runtime runtime(editor)`:

```lua
vk.action.configure("BuildGame", {menu = "Projeto", label = "Compilar", keys = "<F5>"})
vk.theme.configure {accent = "#FF8877"}   -- palette tokens, strict "#RRGGBB" sRGB
```

Settings from a config file apply as one batch when it finishes, and only if it
succeeds: a broken reload keeps the active shortcuts. Settings a file leaves out
go back to the C++ defaults. `false` hides a menu item or clears a shortcut.
Palette and layout changes need a restart (reload says so). `vk.keymap.set`,
`vk.api.create_user_command` and `vk.menu.remove` refuse to replace an action's
shortcut, command or menu item.

**Settings panel.** `:Settings` (Files > Settings) opens a panel with the leader,
key timeout, every action's shortcut, the sidebar width, the folders Files skips and
Neovim's line numbers. `j`/`k` move, `h`/`l` step a number or toggle, Enter edits
a value in place (Enter keeps, Esc drops), `r` resets to the default and `:w` saves.
Changes apply at once; `*` marks a changed setting and `(restart)` one that waits
for the next start. Engines add their own:

```cpp
editor.settings().add({.path = "Game.fov", .label = "field of view", .value = 90,
                       .range = std::pair{60, 120},
                       .apply = [&](const vimkorin::SettingValue& v) {
                           game.fov = std::get<int>(v);
                           return vimkorin::CommandResult{};
                       }});
editor.settings().file = config_dir / "settings.lua";
runtime.load_configs({editor.settings().file.string(), "init.lua"});
```

`:w` writes only the changed settings to `settings.file` as Lua
(`vk.o.timeoutlen = 500`, `vk.action.configure(...)`, `vk.settings.set("Game.fov", 100)`).
Load it before `init.lua` with `load_configs`, so hand-written settings win.
`vk.settings.get(path)` reads a value from Lua.

**Migrating.** Existing direct calls (`configure_layout`, `register_workspace_tab`,
`set_scene`, `attach_text`) keep working, and without `start` the old workspace
tabs and contextual Ctrl+Tab stay. To adopt `start`, move those calls into an
`EditorConfig`, and turn `commands().add` + `menu_bar().add` + `input().map` for
the same command into one `Action`.

### SDL3 and Vulkan host

```cmake
add_subdirectory(third_party/vim-korin)
target_link_libraries(my_engine PRIVATE vimkorin::editor vimkorin::vulkan vimkorin::sdl3)
```

```cpp
#include <vimkorin/editor.hpp>
#include <vimkorin/sdl3/input_router.hpp>
#include <vimkorin/vulkan/renderer.hpp>

vimkorin::Editor ws({.name = "my-engine"}, {}, vimkorin::sdl3::integer_scale(window));
vimkorin::sdl3::InputRouter input(ws, window);
vimkorin::vulkan::Renderer ui_renderer(
    {physical_device, device, swapchain_format, frames_in_flight}, ws.atlas());
auto texture = ui_renderer.register_texture(scene_color_view);
ws.set_game_texture(texture.id(), scene_width, scene_height);
ws.game_view().set_playing(true);
ws.show_workspace_tab("GameView");
```

**Clipboard.** `ws.set_clipboard(vimkorin::sdl3::clipboard())` (or
`glfw::clipboard(window)`, or your own `{get, set}` pair) connects the system
clipboard, like ImGui's clipboard callbacks. In the `:` line, the console, the
finder query and a Buffer's text field (`Buffer::paste`), `<C-r>+` / `<C-r>*` (as
in Vim) and `<C-S-v>` paste its first line. `<C-y>` in the finder copies the
selected item. Neovim text keeps its own clipboard provider.

**Threads and instances.** vim-korin starts no threads and takes no locks. Call an
`Editor` (events, `draw`, commands, settings) from one thread. Its callbacks into your
engine run on that thread too. `draw` and `tessellate` add glyphs to the editor's
`FontAtlas`, so render each frame's lists on that thread, or after `draw` returns and
before the next call. Separate `Editor`s share nothing except the `fatal` handler, so
tool windows or a second editor in one process are independent. The `imgui` module
follows Dear ImGui's single global context.

**Fatal errors.** The core, the editor and the OpenGL and GLFW backends build with
`-fno-exceptions -fno-rtti`. The few errors that can't be a `CommandResult` (a font
that does not load) go to `vimkorin::fatal` (`<vimkorin/error.hpp>`). By default it
throws `std::runtime_error`, or aborts in a build without exceptions. Install your
own with `set_fatal_handler`. A full glyph atlas is not an error: new glyphs draw
blank and `atlas.full()` turns true until `reset()`.

Route each event once. `editor` means consumed, including keys sent to ImGui
by a panel. Forward `panel` to the ImGui platform backend, `game` to gameplay
and `host` to custom passthrough buffers. `ignored` leaves event handling to
the engine. Continue handling window events, clear held gameplay input on
focus loss and call `ws.set_scale()` when display scale changes.

```cpp
auto target = input.process_event(sdl_event, now_ms);
if (target == vimkorin::InputTarget::game) game.on_event(sdl_event);
```

Draw once per frame on the UI thread. Both lists belong to the editor and
are reused on its next `draw`. Submit ImGui panels between the two layers
as shown in [the sandbox](sandbox/main.cpp).

```cpp
const auto& frame = ws.draw(width_px, height_px, now_ms);
ui_renderer.complete_frame(frame_index);
ui_renderer.prepare(cmd, frame_index, ws.theme(), ws.metrics(), frame.windows);
ui_renderer.prepare(cmd, frame_index, ws.theme(), ws.metrics(), frame.overlays, 1);
vkCmdBeginRendering(cmd, &rendering_info);
ui_renderer.draw(cmd, frame_index, extent);
ui_renderer.draw(cmd, frame_index, extent, 1);
vkCmdEndRendering(cmd);
```

`set_game_texture` borrows the ID. Call it again on replacement or resize.
`game_view().to_texture(x, y)` maps physical window pixels to image pixels
and returns an empty optional outside the image. Play mode defaults to off.
The host owns GPU synchronization and resource destruction.

Call `complete_frame(slot)` **after waiting for the slot fence** and before
the first `prepare` for that slot, once across all targets. You can also call
it when minimized after waiting for outstanding frames. On the render thread,
replace registrations between frames, after preparing all previous lists:

```cpp
auto target = ui_renderer.register_texture(view, sampler, release_old_image);
ws.set_game_texture(target.id(), width, height);
```

On resize call `target.replace(new_view, new_sampler, release_new_image)` and
pass the new ID and dimensions to `set_game_texture`. Replacement needs one
free descriptor; if registration fails the old ID remains valid. The move-only
handle must die before the renderer. `reset()` and destruction retire the ID.
The nonthrowing callback runs once after the last referencing slot completes,
immediately for unused IDs, or during renderer shutdown. Keep its captures alive.
Other GPU uses and layout transitions remain the host's responsibility.

A `vimkorin::Buffer` is a window's content when it is not text: `title()`, `draw(canvas,
rect, focused)`, and optionally `key()`, `status()`, `help()` and `passthrough()` (a game
view in play mode hands unmapped keys and the mouse back to the host). The file explorer
and the showcase are built-in Buffers. See `sandbox/editor.cpp` for a host with
Neovim, Lua, scene selection and a sample Build menu.

A game view draws your render target with `canvas.image(rect, texture_id)`. The Vulkan
backend hands out the id, like ImGui's `ImTextureID`:

```cpp
vimkorin::TextureId scene = ui_renderer.add_texture(scene_color_view);   // optional sampler
// in MyGameView::draw(canvas, px, focused):  canvas.image(px, scene);
// before ui_renderer.draw(): the image is in SHADER_READ_ONLY_OPTIMAL, its writes made
// visible to fragment reads by your barrier. Use an *_SRGB view for an sRGB target.
ui_renderer.remove_texture(scene);   // when no frame in flight uses it (target resized)
```

`:GameView` in the sandbox shows one (an `app::Texture` test image).

More than one draw list per frame (viewports, tool windows): pass a `target` number to
`prepare(..., list, target)` and `draw(..., extent, target)`. The renderer never calls
`vkDeviceWaitIdle` while running: new glyphs upload only the atlas texels that changed,
in your command buffer, through a staging buffer per frame slot.

The renderer needs Vulkan 1.3 with `dynamicRendering` and `synchronization2` enabled.
With an `*_SRGB` target it converts theme tokens to linear; with `UNORM` it passes
sRGB through. Either way `text` on `editor` lands on screen as `#E6E1D6`.

### GLFW and OpenGL host

[examples/glfw_opengl3](examples/glfw_opengl3/main.cpp) is a whole host on GLFW and
OpenGL 3.3 with no SDL or Vulkan. `vimkorin::opengl3` links no GL library: give it
the context's loader.

```sh
cmake -S examples/glfw_opengl3 -B build/glfw_opengl3 -DVIMKORIN_SOURCE_DIR="$PWD"
cmake --build build/glfw_opengl3 && build/glfw_opengl3/glfw_opengl3
```

```cpp
#include <vimkorin/glfw/input_router.hpp>
#include <vimkorin/opengl3/renderer.hpp>

vimkorin::Editor editor({.name = "my-engine"}, {}, vimkorin::glfw::integer_scale(window));
vimkorin::opengl3::Renderer ui({.get_proc_address = my_loader}, editor.atlas());
editor.set_game_texture(vimkorin::opengl3::texture_id(scene_color_tex), w, h);
vimkorin::glfw::InputRouter input(editor, window);
// GLFW callbacks: input.key(...), input.character(...), input.cursor(...),
// input.button(...), input.scroll(...), input.focus(...). Each returns the InputTarget.

// each frame, with the target framebuffer bound:
const auto& frame = editor.draw(w, h, now_ms);
ui.render(editor.theme(), editor.metrics(), frame.windows, w, h);
ui.render(editor.theme(), editor.metrics(), frame.overlays, w, h);
```

`my_loader` is `void* (*)(const char*)`: wrap `glfwGetProcAddress` or pass
`SDL_GL_GetProcAddress`. For GLES 3 / WebGL 2 set `.glsl_version = "#version 300 es"`.
With `GL_FRAMEBUFFER_SRGB` on an sRGB framebuffer pass
`.color_space = vimkorin::ColorSpace::linear`. `render()` saves and restores the GL
state it changes. Destroy the renderer while its context is still current.
`texture_id` makes a TextureId from a GL texture name. The texture's own filter
applies, and it is drawn opaque.

GLFW only knows the character Shift + a symbol types (`:`) in its char callback, so
`key()` returns `ignored` for that press and `character()` routes it. A game that
needs those presses reads them with `glfwGetKey`. Releases go where their press went.

`tools/gl_check` draws the `render_check` card through this backend, in GL 3.3 core
and GLES 3. It checks the same pixels. On the same GPU its PNG matches the Vulkan one.

### Your own renderer (OpenGL, D3D, Metal, bgfx…)

Skip `vimkorin::vulkan` and turn each draw list into triangles with
`vimkorin::tessellate` (`<vimkorin/draw_data.hpp>`), as with ImGui's `ImDrawData`:

```cpp
vimkorin::DrawData data;   // reuse it across frames
vimkorin::TessellateOptions opt;
opt.color_space = target_is_srgb ? vimkorin::ColorSpace::linear : vimkorin::ColorSpace::srgb;
opt.accept_image = [&](vimkorin::TextureId id) { return my_textures.contains(id); };

const auto& frame = ws.draw(width_px, height_px, now_ms);
data.clear();
vimkorin::tessellate(frame.windows, ws.theme(), ws.metrics(), ws.atlas(), opt, data);
if (ws.atlas().dirty()) {   // new glyphs: upload only this rect
    upload_atlas(ws.atlas().dirty_rect(), ws.atlas().pixels());   // R8, kSize x kSize
    ws.atlas().clear_dirty();
}
upload(data.vertices, data.indices);
for (const auto& b : data.batches) {
    bind(b.texture == vimkorin::kFontAtlasTexture ? atlas : my_textures[b.texture]);
    set_opaque(b.opaque);   // host image: force alpha 1
    draw_indexed(b.index_count, b.index_offset);
}
// then the same for frame.overlays
```

One pipeline does it all: `out = vertex.color * texture(tex, uv)`, alpha blending
(`SRC_ALPHA`, `ONE_MINUS_SRC_ALPHA`), no depth, no culling, a projection from
physical pixels (top-left origin, y down). Vertices are 32 bytes (`float pos[2]`,
`float uv[2]`, `float color[4]`), indices `uint32`. Upload the atlas as R8 swizzled
to `(1, 1, 1, R)`, or as RGBA through `vimkorin::atlas_rgba`, and sample it
`NEAREST`. Glyph quads sit on whole pixels and map texel for texel. Texel
`(0, 0)` is white: flat fills sample it. Text is clipped on the CPU, so no
scissor is needed. `vimkorin::vulkan::Renderer` is built exactly this way.

## Scene panels

### Startup layouts

`WorkspaceLayout` declares the shared sidebar and additional pages. Editor
remains the first page. Register sidebar factories before opening the sidebar.
Configure once before layout restore; restoring saved splits takes precedence.
Repeating the same declaration is safe. Changes to live pages are rejected.

```cpp
vimkorin::WorkspaceLayout layout;
layout.tabs = {"hierarchy", "explorer"};
layout.initial = "hierarchy";
layout.width = 26;
layout.pages = {{"GameView", "game", "inspector", 36}, {"Preview", "preview", {}}};
auto result = ws.configure_layout(layout);
```

With `vimkorin::lua::Runtime runtime(ws)`, the same declaration in `init.lua` is:

```lua
vk.workspace.configure {
    tabs = {"hierarchy", "explorer"}, initial = "hierarchy", width = 26,
    pages = {
        {name = "GameView", center = "game", right = "inspector", right_width = 36},
        {name = "Preview", center = "preview"},
    },
}
```

Widths are in cells (1–65535), constrained by the available grid.
Include `explorer` once. `open_sidebar = false` defers
opening until `explore()` or a secondary page needs it. Every declared center
and right buffer needs a factory by the time the page opens. Omit `right`
when the build has no Inspector.

### Inspector and scene history

Existing `Field` initializers still work. Additional examples:

```cpp
using namespace vimkorin::imgui;
Field layer{"Render", "layer", 1};
layer.range = Range{0, 31};
Field pos{"Transform", "position", Vec3{0, 1, 0}};
Field tint{"Render", "tint", Vec4{1, 1, 1, 1}};
tint.kind = FieldKind::color;
Field material{"Render", "material", std::uint64_t{7}};
material.kind = FieldKind::asset;
material.choices = {{7, "Stone"}, {9, "Wood"}};
Field tags{"Entity", "tags", ScalarList{std::string("player")}};
tags.list_default = std::string{};
```

Use `Vec2` through `Vec4` for float components. Colors use RGBA in [0, 1];
quaternions use XYZW, with normalization left to the engine. `enumeration`,
`entity` and `asset` use 64-bit unsigned IDs with unique choices. Use `[` and
`]` to select a component or list item, `h`/`l` to step and `+`/`-` to append
or remove an item. `Field::custom` receives a mutable `FieldValue&` draft
and returns true if changed. Draw ImGui widgets inside the provided ID scope,
handle navigation, respect disabled state and keep the value type unchanged.

Each successful nonempty Apply or `:w` records one local step. `:Undo` and
`:Redo` replay up to 100 steps across entities; `u` discards only the current
draft. Replay fails on pending edits to that entity, missing fields, changed
types, read-only fields or conflicting live values. Return an empty inspection
for deleted IDs and never reuse IDs within one scene. `set_scene` clears local
history and drafts. Call `scene_changed()` for changes within the same scene.

To use engine history, call `ws.set_history({undo, redo})` with two callbacks
returning `CommandResult`. The engine records one command in `apply`, handles
conflicts, and owns history reset on world changes. Only the engine callbacks
run in this mode. `ws.set_history({})` restores local history. Switching
providers clears the local stacks. Apply must commit atomically and expose
accepted values through `describe` synchronously. Attach or replace the
Inspector between frames, outside panel callbacks. Reattaching replaces
existing Inspector panels, including those on hidden pages, discarding drafts.

### Sidebar and selection

The sandbox starts on **Editor** through `Editor::start`. Press
`<leader><leader>` (Space Space) or run `:GameView` to show the render target and
Inspector. `:Editor` restores the live Neovim splits. `Ctrl+Tab` cycles
workspaces; `:NextSidebar` / `:PreviousSidebar` or a click switch sidebar tabs.
Without `start`, workspace tabs sit above
the main buffer and `Ctrl+Tab` cycles sidebar tabs from the sidebar.

Use `register_workspace_tab(name, centerType, rightType)` for additional workspaces.
The center factory must return a buffer. The right factory is optional. Register
factories before showing the tab. Use `show_workspace_tab(name)` to switch and
`focus_buffer(type)` to focus a panel. The layout file stores the Editor splits,
sidebar selection and active workspace name; other workspaces rebuild from factories.

```cpp
ws.set_scene({[&] { return scene.nodes(); },
              [&] { return scene.selected; },
              [&](std::uint64_t id) { scene.selected = id; }});
ws.show_sidebar_tab("hierarchy");
```

Use stable, unique, nonzero `SceneNode::id` values and `TreeIcon` for the node
type. Keep callback captures alive while the editor uses them. Call
`ws.scene_changed()` after external edits. Selection is read each frame.
Click a disclosure triangle to fold, or
click the row to select. `j/k` move, `h/l` fold or expand, `/` searches and
Enter selects. `set_active` mirrors engine selection without firing `on_select`.

Set `VIMKORIN_IMGUI=ON` before `add_subdirectory` and link `vimkorin::imgui`.
Before first opening GameView, call
`vimkorin::imgui::attach_inspector(ws, describe, apply)` from
`<vimkorin/imgui/inspector.hpp>`. It shares selection and refreshes the tree
after successful commits. Omit `apply` for read-only inspection.

For copyable records, `imgui::Fields<T>` (`<vimkorin/imgui/fields.hpp>`)
declares each member once and writes the describe/apply pair for you:

```cpp
vimkorin::imgui::Fields<Entity> fields;  // keep it alive while the Inspector is
fields.get = [&](std::uint64_t id) -> std::optional<Entity> { /* a copy, or nullopt */ };
fields.commit = [&](std::uint64_t id, const Entity& next) { /* one write */ };
fields.title = [](const Entity& e) { return e.name; };
fields.bind("Transform.position", &Entity::position, {.unit = "m"});
fields.bind("Render.layer", &Entity::layer, {.step = 1, .range = vimkorin::imgui::Range{0, 31}});
vimkorin::imgui::attach_inspector(editor, fields.describe_fn(), fields.apply_fn());
```

Records are looked up by ID on every read and write; no pointer into the world is
kept. A change set is validated as a whole (types, ranges, read-only fields),
staged on a copy and passed to `commit` once, so a refused value writes nothing.
Undo and Redo take the same path. Duplicate or malformed paths fail `bind`. Keep
hand-written `describe`/`apply` for ECS storage, computed fields and records that
can't be copied.

For manual control, share an `InspectorModel`
between panels. Set `selection` to return the current ID (zero for none),
`describe(id)` to return a title and ordered groups of string, float or bool fields,
and `apply(id, changes)` to validate and commit the changed values as one batch.
Use unique, stable `group.name` paths. A failed `CommandResult` keeps the draft.
Call `model->revert(id)` when deleting an entity. Drafts live in memory.

```cpp
ws.register_buffer("inspector", [model](std::string_view) {
    return std::make_shared<vimkorin::imgui::Inspector>(model);
});
```

The host owns the ImGui context and backends. Call `imgui::apply_theme` when the
theme or scale changes and `imgui::submit_panels` inside the ImGui frame after
`Workspace::frame`. Draw the panels between the window and overlay draw lists.
See `scene_inspector` and `ImGuiHost` in `sandbox/main.cpp` for the complete binding.
In the Inspector, `p` pins the entity, `/` filters, `j/k` move, `h/l` step, Enter
edits, `:w` applies and `u` reverts the current entity's pending changes.

## Text editing

```cpp
vimkorin::neovim::Session nvim({.executable = "nvim", .palette = theme.palette});
std::shared_ptr<vimkorin::TextBuffer> code = nvim.create_view();
code->edit("scripts/player.lua");
code->resize(cols, rows);                       // the window's size in cells
input.set_text_buffer(code.get());              // ModalInput forwards unmapped keys
// every frame / when woken
nvim.poll();                                    // nonblocking: redraws, mode, messages
vimkorin::draw_text_view(canvas, code->state(), rect, focused, blink.visible(...));
```

Host mappings, `:` commands and the console keep priority; unknown `:` commands go
to Neovim. `nvim.split_view(*code)` shows the same document in another window with
its own cursor. Cursors: a steady block in Normal and Visual, a blinking block in
Insert (the user's override of guide 6.1), a hollow block when unfocused.

## File explorer

`vimkorin::FileTree` reads a folder (folders first, hidden entries left out, each
folder read when it opens) into a `TreeView`, drawn by `draw_tree_view`. Keys:
`j`/`k`, `gg`/`G`, `l`/`h` open and close, `<CR>` returns the file to open.

## Windows

`LayoutTree` holds the splits. Beyond `split`/`close` it has Vim's window moves as
plain functions on cells: `resize`, `set_size`, `equalize` (`<C-w>< > + - _ | =`),
`exchange` (`<C-w>x`), `move_to_edge` (`<C-w>H J K L`) and `drag_separator` for border
drags (`Layout::separators[i].split` is the area that separator divides).

`pin_left(cols)` adds a side window that nothing moves: it can't be split, exchanged or
moved, `split_root` and `move_to_edge` work right of it, and resizing other windows
keeps its width. The sandbox pins the file explorer this way, routes every `<C-w>` key
to its own windows (unknown ones are `E474`, never passed to Neovim), keeps one
window besides the explorer open, and focuses a window on click.

## Menu bar

`MenuBar` is data, and its actions are command lines:

```cpp
vimkorin::MenuBar bar;
bar.name = "engine";
bar.add("Build", {.label = "Build game", .command = "BuildGame", .keys = "<leader>b"});
bar.add("Build", {.label = "Show grid", .command = "ToggleGrid", .checked = [&] { return grid; }});
vimkorin::sync_menu_bar(bar, registry);          // disables entries whose command is unknown

vimkorin::MenuBarState menu;
const auto layout = vimkorin::layout_menu_bar(bar, menu, bar_rect, screen, theme, metrics);
auto action = vimkorin::menu_bar_key(bar, menu, key);          // F10, Alt+letter, arrows...
action = vimkorin::menu_bar_mouse(bar, menu, layout, mouse);   // titles, hover, drag-release
if (!action.command.empty()) input.execute(action.command);   // same registry as : and keys
vimkorin::draw_menu_bar(canvas, layout);
// ... draw panes ...
vimkorin::draw_menu_popup(canvas, layout);                   // last, covers the panes
```

From Lua, `vk.menu.add(menu, { label, cmd, keys, checked })`, `vk.menu.rule(menu)` and
`vk.menu.remove(menu, label)` add entries owned by the script; reloading the config
removes them. `:Menu Build` opens a menu, `:Menu Build>Build game` runs an entry.
`sandbox/init.lua` extends the host's Build menu that way (a `Show grid` toggle); `vimkorin::sdl3::translate_mouse`
converts SDL mouse events to `MouseEvent`.

## Build this repo

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset debug      # unit tests, no window or GPU (Neovim tests need nvim)
ctest --preset gpu        # render_check at 1x/2x/3x + UNORM (needs a display)
./build/debug/sandbox/sandbox [FILE]      # explorer at the left; <Space>? lists keymaps
./build/debug/sandbox/sandbox --scale 2 --keys "ihello<Esc>:vsp<CR>" --screenshot out.png
./build/debug/showcase/showcase           # every component, like the ImGui demo
```

Linux first (SDL3, Vulkan, FreeType, glslc). Fonts: JetBrains Mono NL, SIL OFL 1.1
(`assets/fonts/OFL.txt`).
