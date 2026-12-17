# vim-korin

A vim-modal, text-grid editor UI library for game engines: split windows, modal keys,
`:` commands and a Quake-style console, in the frame_time look
(`docs/design-guide/design-guide.md`). It is consumed like Dear ImGui: your engine owns the window,
the GPU device and the swapchain; vim-korin builds draw data and optional backends
render it.

| Target              | What it is                                        | Needs            |
|---------------------|---------------------------------------------------|------------------|
| `vimkorin::core`    | theme, layout tree, focus, widgets, font atlas    | FreeType         |
| `vimkorin::vulkan`  | renders a `DrawList` into your command buffer     | Vulkan 1.3       |
| `vimkorin::sdl3`    | DPI scale and key translation                     | SDL3             |
| `vimkorin::app`     | standalone window + swapchain helper              | SDL3, Vulkan     |
| `vimkorin::lua`     | `init.lua` config with a Neovim-shaped `vk` API   | Lua 5.4 (fetched)|
| `vimkorin::neovim`  | text views backed by an embedded `nvim --embed`   | Linux, `nvim` at run time |

`vimkorin::neovim` is optional (`-DVIMKORIN_NEOVIM=OFF`). It starts one `nvim` per
`neovim::Session` with a bundled config (`--clean`, no user config or plugins) whose
colors are generated from the `Palette`. Tested with Neovim 0.13-dev; it refuses API
levels below 11 (Neovim 0.9).

## Use it from an engine

```cmake
add_subdirectory(third_party/vim-korin)      # or FetchContent, or find_package(vimkorin)
target_link_libraries(my_engine PRIVATE vimkorin::core vimkorin::vulkan vimkorin::sdl3)
```

```cpp
vimkorin::FontAtlas atlas;                    // JetBrains Mono NL is embedded
vimkorin::vulkan::Renderer ui_renderer(
    {physical_device, device, swapchain_format, frames_in_flight}, atlas);
vimkorin::Theme theme;
auto metrics = vimkorin::measure_cell_metrics(atlas, theme, vimkorin::sdl3::integer_scale(window));

// every frame
vimkorin::DrawList dl;
vimkorin::Canvas canvas(theme, metrics, dl);
/* draw_split_view / draw_status_line / ... */
ui_renderer.prepare(cmd, frame_index, theme, metrics, dl);   // outside rendering
vkCmdBeginRendering(cmd, &rendering_info);                    // your pass
ui_renderer.draw(cmd, frame_index, extent);
vkCmdEndRendering(cmd);
```

The renderer needs Vulkan 1.3 with `dynamicRendering` and `synchronization2` enabled.
With an `*_SRGB` target it converts theme tokens to linear; with `UNORM` it passes
sRGB through. Either way `text` on `editor` lands on screen as `#E6E1D6`.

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
