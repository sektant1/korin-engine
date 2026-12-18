// showcase: every frame_time UI component as vim-korin draws it (kr::ui::layout_showcase),
// in a window of its own. Like Dear ImGui's demo, the page itself lives in the core so a
// host engine can draw it too.
//
//   showcase [--scale N] [--size WxH] [--screenshot out.png]
//
// Keys: j/k a row · <C-d>/<C-u> half a page · gg/G top and bottom · q quits.
#include "korin/ui/app/image_io.h"
#include "korin/ui/app/vk_context.h"
#include "korin/ui/app/window.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/sdl3/platform.h"
#include "korin/ui/showcase.h"
#include "korin/ui/vulkan/renderer.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace vk = kr::ui;
namespace app = kr::ui::app;

namespace {

struct Options {
    int scale = 0; // 0: from the display
    int width = 1280, height = 800;
    int scroll = 0; // first page row, for screenshots
    std::string screenshot;
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--scale" && more) {
            o.scale = std::atoi(argv[++i]);
        } else if (a == "--size" && more) {
            std::sscanf(argv[++i], "%dx%d", &o.width, &o.height);
        } else if (a == "--screenshot" && more) {
            o.screenshot = argv[++i];
        } else if (a == "--scroll" && more) {
            o.scroll = std::atoi(argv[++i]);
        }
    }
    return o;
}

} // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    try {
        app::Window window({"vim-korin showcase", opt.width, opt.height});
        app::VkContextDesc vdesc;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vkc(window.sdl(), vdesc);
        vk::FontAtlas atlas;
        vk::vulkan::Renderer renderer(
            {vkc.physical_device(), vkc.device(), vkc.swap_format(), app::VkContext::kFramesInFlight}, atlas);
        const vk::Theme theme;
        int scale = opt.scale > 0 ? opt.scale : vk::sdl3::integer_scale(window.sdl());
        vk::CellMetrics metrics = vk::measure_cell_metrics(atlas, theme, scale);

        vk::ShowcaseState state;
        state.scroll_rows = opt.scroll;
        vk::ShowcaseLayout layout;
        vk::DrawList dl;
        bool dirty = true;
        for (;;) {
            if (dirty) {
                int w, h;
                window.pixel_size(w, h);
                layout = vk::layout_showcase(state, {0, 0, w, h}, theme, metrics);
                state.scroll_rows = layout.scroll_rows;
                dl.clear();
                vk::Canvas c(theme, metrics, dl);
                vk::draw_showcase(c, layout);
                auto frame = vkc.begin_frame(w, h);
                if (!frame) {
                    SDL_Delay(16); // minimized or swapchain out of date: try again
                    continue;
                }
                renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, dl);
                vkc.begin_rendering(*frame,
                                    vk::vulkan::clear_color(theme, vk::Token::desk, vkc.swap_format()));
                renderer.draw(frame->cmd, frame->frame_index, frame->extent);
                vkc.end_rendering(*frame);
                app::Readback rb;
                vkc.end_frame(*frame, opt.screenshot.empty() ? nullptr : &rb);
                dirty = false;
                if (!opt.screenshot.empty()) {
                    if (!app::write_png(opt.screenshot, rb.width, rb.height, rb.rgba)) {
                        std::fprintf(stderr, "error: cannot write %s\n", opt.screenshot.c_str());
                        return 1;
                    }
                    std::printf(
                        "wrote %s (%dx%d, %dx)\n", opt.screenshot.c_str(), rb.width, rb.height, scale);
                    return 0;
                }
            }

            // Still UI: sleep until something happens.
            SDL_Event e;
            if (!SDL_WaitEvent(&e)) {
                continue;
            }
            do {
                switch (e.type) {
                case SDL_EVENT_QUIT:
                    return 0;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_EXPOSED:
                    dirty = true;
                    break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    if (opt.scale <= 0) {
                        scale = vk::sdl3::integer_scale(window.sdl());
                        atlas.reset();
                        metrics = vk::measure_cell_metrics(atlas, theme, scale);
                    }
                    dirty = true;
                    break;
                default:
                    if (auto ev = vk::sdl3::translate_key(e)) {
                        if (ev->key == U'q' && ev->mods == vk::mod_none) {
                            return 0;
                        }
                        if (vk::showcase_key(state, *ev, layout)) {
                            dirty = true;
                        }
                    }
                }
            } while (SDL_PollEvent(&e));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
