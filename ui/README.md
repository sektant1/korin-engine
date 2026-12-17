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

## Build this repo

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset debug      # unit tests, no window or GPU
ctest --preset gpu        # render_check at 1x/2x/3x + UNORM (needs a display)
./build/debug/sandbox/sandbox             # Ctrl+h/j/k/l move focus
./build/debug/sandbox/sandbox --scale 2 --keys "C-h" --screenshot out.png
```

Linux first (SDL3, Vulkan, FreeType, glslc). Fonts: JetBrains Mono NL, SIL OFL 1.1
(`assets/fonts/OFL.txt`).
