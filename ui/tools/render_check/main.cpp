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
//   - a host image (Renderer::addTexture + Canvas::image) lands texel-exact, with the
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
            scale = kr::ui::sdl3::integerScale(window.sdl());
        }
        app::VkContextDesc vdesc;
        vdesc.preferSrgb = !unorm;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vk(window.sdl(), vdesc);
        kr::ui::FontAtlas atlas;
        int releases = 0;
        kr::ui::vulkan::Renderer renderer(
            {vk.physicalDevice(), vk.device(), vk.swapFormat(), app::VkContext::kFramesInFlight}, atlas);
        const kr::ui::Theme theme;
        const kr::ui::CellMetrics m = kr::ui::measureCellMetrics(atlas, theme, scale);
        std::printf("gpu %s, target %s, scale %dx, cell %dx%d px\n",
                    vk.gpuName(),
                    vk.srgbTarget() ? "sRGB" : "UNORM",
                    scale,
                    m.cellW(),
                    m.cellH());

        // --- build the card ---------------------------------------------------------
        int winW = 0, winH = 0;
        window.pixelSize(winW, winH);
        const auto rgba = card::imageRgba(theme);
        const app::Texture host(vk, 2, 2, rgba, /*nearest=*/true); // texel-exact
        auto registration = renderer.registerTexture(host.view(), host.sampler(), [&] { ++releases; });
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
        card::Card k = card::build(theme, m, winW, tex);
        kr::ui::Canvas(theme, m, k.images).image(k.img, tex + 1000); // unknown id: skipped

        // --- warm up: one frame in flight with a few glyphs ---------------------------
        // The card's other glyphs are new in the next frame: they reach the GPU through
        // the incremental upload while this frame may still be running.
        {
            const kr::ui::DrawList warm = card::warmUp(theme, m);
            for (bool sent = false; !sent;) {
                int w, h;
                window.pixelSize(w, h);
                auto frame = vk.beginFrame(w, h);
                if (!frame) {
                    SDL_Delay(16);
                    continue;
                }
                renderer.prepare(frame->cmd, frame->frameIndex, theme, m, warm);
                vk.beginRendering(*frame,
                                  kr::ui::vulkan::clearColor(theme, kr::ui::Token::Desk, vk.swapFormat()));
                renderer.draw(frame->cmd, frame->frameIndex, frame->extent);
                vk.endRendering(*frame);
                vk.endFrame(*frame);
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
            window.pixelSize(w, h);
            auto frame = vk.beginFrame(w, h);
            if (!frame) {
                SDL_Delay(16);
                continue;
            }
            renderer.prepare(frame->cmd, frame->frameIndex, theme, m, k.windows);
            renderer.prepare(frame->cmd, frame->frameIndex, theme, m, k.images, /*target=*/1);
            vk.beginRendering(*frame,
                              kr::ui::vulkan::clearColor(theme, kr::ui::Token::Desk, vk.swapFormat()));
            renderer.draw(frame->cmd, frame->frameIndex, frame->extent);
            renderer.draw(frame->cmd, frame->frameIndex, frame->extent, /*target=*/1);
            vk.endRendering(*frame);
            vk.endFrame(*frame, &rb);
            done = rb.width > 0;
        }
        if (!app::writePng(out, rb.width, rb.height, rb.rgba)) {
            std::printf("error: cannot write %s\n", out.c_str());
        } else {
            std::printf("wrote %s (%dx%d)\n", out.c_str(), rb.width, rb.height);
        }

        // --- checks -------------------------------------------------------------
        card::check(k, {rb.rgba, rb.width, rb.height}, theme, m, winW);
        handle.replace(host.view(), host.sampler());
        report(releases == 0 && renderer.hasTexture(tex), "registration: pending until slot completion");
        vk.waitIdle();
        for (std::uint32_t i = 0; i < app::VkContext::kFramesInFlight; ++i) {
            renderer.completeFrame(i);
        }
        report(releases == 1 && !renderer.hasTexture(tex), "registration: released exactly once");
        const auto manual = renderer.addTexture(host.view());
        renderer.removeTexture(manual);
        report(!renderer.hasTexture(manual), "host image: removed");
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
    std::printf("%s\n", card::g_failures ? "render_check: FAILED" : "render_check: all ok");
    return card::g_failures ? 1 : 0;
}
