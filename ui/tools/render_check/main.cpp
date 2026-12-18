// render_check: draws a test card with the cell renderer and verifies it pixel by
// pixel from a swapchain readback.
//
//   render_check [--scale N] [--out card.png] [--unorm] [--keep]
//
// Checks (design guide 11.2, 11.5):
//   - the editor background reads exactly #1B1A18;
//   - fully covered text pixels on `editor` read exactly #E6E1D6;
//   - 1 px solid / dashed lines and 2-3 px accent edges contain only their token color
//     (no half-pixel blur) at the requested integer scale;
//   - a host image (Renderer::add_texture + Canvas::image) lands texel-exact, with the
//     v flip a UvRect asks for;
//   - glyphs first used after a frame is already in flight arrive by the incremental
//     atlas upload (the text checks run on them), and a second draw list (target 1)
//     drawn in the same frame shows next to the first.
#include "korin/ui/app/image_io.h"
#include "korin/ui/app/texture.h"
#include "korin/ui/app/vk_context.h"
#include "korin/ui/app/window.h"
#include "korin/ui/canvas.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/sdl3/platform.h"
#include "korin/ui/vulkan/renderer.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "card.h"

using card::report;

int main(int argc, char** argv) {
    int scale = 0;
    std::string out = "render_check.png";
    bool unorm = false, keep = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) {
            scale = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) {
            out = argv[++i];
        } else if (!std::strcmp(argv[i], "--unorm")) {
            unorm = true;
        } else if (!std::strcmp(argv[i], "--keep")) {
            keep = true;
        }
    }

    try {
        namespace app = kr::ui::app;
        app::Window window({"render_check", 900, 560});
        if (scale <= 0) {
            scale = kr::ui::sdl3::integer_scale(window.sdl());
        }
        app::VkContextDesc vdesc;
        vdesc.prefer_srgb = !unorm;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vk(window.sdl(), vdesc);
        kr::ui::FontAtlas atlas;
        int releases = 0;
        kr::ui::vulkan::Renderer renderer(
            {vk.physical_device(), vk.device(), vk.swap_format(), app::VkContext::kFramesInFlight}, atlas);
        const kr::ui::Theme theme;
        const kr::ui::CellMetrics m = kr::ui::measure_cell_metrics(atlas, theme, scale);
        std::printf("gpu %s, target %s, scale %dx, cell %dx%d px\n",
                    vk.gpu_name(),
                    vk.srgb_target() ? "sRGB" : "UNORM",
                    scale,
                    m.cell_w(),
                    m.cell_h());

        // --- build the card ---------------------------------------------------------
        int win_w = 0, win_h = 0;
        window.pixel_size(win_w, win_h);
        const auto rgba = card::image_rgba(theme);
        const app::Texture host(vk, 2, 2, rgba, /*nearest=*/true); // texel-exact
        auto registration = renderer.register_texture(host.view(), host.sampler(), [&] { ++releases; });
        auto handle = std::move(registration);
        const auto tex = handle.id();
        report(!registration.id() && tex, "registration: move transfers ownership");
        try {
            handle.replace(VK_NULL_HANDLE);
            report(false, "registration: reject null replacement");
        } catch (const std::invalid_argument&) {
            report(handle.id() == tex, "registration: invalid replacement keeps original");
        }
        // The card's second list is drawn on top in the same frame, as target 1.
        card::Card k = card::build(theme, m, win_w, tex);
        kr::ui::Canvas(theme, m, k.images).image(k.img, tex + 1000); // unknown id: skipped

        // --- warm up: one frame in flight with a few glyphs ---------------------------
        // The card's other glyphs are new in the next frame: they reach the GPU through
        // the incremental upload while this frame may still be running.
        {
            const kr::ui::DrawList warm = card::warm_up(theme, m);
            for (bool sent = false; !sent;) {
                int w, h;
                window.pixel_size(w, h);
                auto frame = vk.begin_frame(w, h);
                if (!frame) {
                    SDL_Delay(16);
                    continue;
                }
                renderer.prepare(frame->cmd, frame->frame_index, theme, m, warm);
                vk.begin_rendering(*frame,
                                   kr::ui::vulkan::clear_color(theme, kr::ui::Token::desk, vk.swap_format()));
                renderer.draw(frame->cmd, frame->frame_index, frame->extent);
                vk.end_rendering(*frame);
                vk.end_frame(*frame);
                sent = true;
            }
        }

        // --- render + read back -----------------------------------------------------
        kr::ui::app::Readback rb;
        bool done = false;
        while (!done) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
            }
            int w, h;
            window.pixel_size(w, h);
            auto frame = vk.begin_frame(w, h);
            if (!frame) {
                SDL_Delay(16);
                continue;
            }
            renderer.prepare(frame->cmd, frame->frame_index, theme, m, k.windows);
            renderer.prepare(frame->cmd, frame->frame_index, theme, m, k.images, /*target=*/1);
            vk.begin_rendering(*frame,
                               kr::ui::vulkan::clear_color(theme, kr::ui::Token::desk, vk.swap_format()));
            renderer.draw(frame->cmd, frame->frame_index, frame->extent);
            renderer.draw(frame->cmd, frame->frame_index, frame->extent, /*target=*/1);
            vk.end_rendering(*frame);
            vk.end_frame(*frame, &rb);
            done = rb.width > 0;
        }
        if (!app::write_png(out, rb.width, rb.height, rb.rgba)) {
            std::printf("error: cannot write %s\n", out.c_str());
        } else {
            std::printf("wrote %s (%dx%d)\n", out.c_str(), rb.width, rb.height);
        }

        // --- checks -------------------------------------------------------------
        card::check(k, {rb.rgba, rb.width, rb.height}, theme, m, win_w);
        handle.replace(host.view(), host.sampler());
        report(releases == 0 && renderer.has_texture(tex), "registration: pending until slot completion");
        vk.wait_idle();
        for (std::uint32_t i = 0; i < app::VkContext::kFramesInFlight; ++i) {
            renderer.complete_frame(i);
        }
        report(releases == 1 && !renderer.has_texture(tex), "registration: released exactly once");
        const auto manual = renderer.add_texture(host.view());
        renderer.remove_texture(manual);
        report(!renderer.has_texture(manual), "host image: removed");
        handle.reset();

        if (keep) {
            bool quit = false;
            while (!quit) {
                SDL_Event e;
                if (SDL_WaitEvent(&e) && (e.type == SDL_EVENT_QUIT ||
                                          (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))) {
                    quit = true;
                }
            }
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    std::printf("%s\n", card::failures ? "render_check: FAILED" : "render_check: all ok");
    return card::failures ? 1 : 0;
}
