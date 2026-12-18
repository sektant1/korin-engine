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
#include "vimkorin/app/image_io.hpp"
#include "vimkorin/app/texture.hpp"
#include "vimkorin/app/vk_context.hpp"
#include "vimkorin/app/window.hpp"
#include "vimkorin/canvas.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/sdl3/platform.hpp"
#include "vimkorin/vulkan/renderer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <stdexcept>

namespace {

struct Probe {
    const vimkorin::app::Readback& rb;
    vimkorin::Rgb8 at(int x, int y) const {
        const auto* p = &rb.rgba[(std::size_t(y) * rb.width + x) * 4];
        return {p[0], p[1], p[2]};
    }
};

int failures = 0;
void report(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok:   " : "error:", what.c_str());
    if (!ok) ++failures;
}
std::string hex(vimkorin::Rgb8 c) {
    char b[8];
    std::snprintf(b, sizeof b, "#%02X%02X%02X", c.r, c.g, c.b);
    return b;
}

}  // namespace

int main(int argc, char** argv) {
    int scale = 0;
    std::string out = "render_check.png";
    bool unorm = false, keep = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) scale = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!std::strcmp(argv[i], "--unorm")) unorm = true;
        else if (!std::strcmp(argv[i], "--keep")) keep = true;
    }

    try {
        namespace app = vimkorin::app;
        app::Window window({"render_check", 900, 560});
        if (scale <= 0) scale = vimkorin::sdl3::integer_scale(window.sdl());
        app::VkContextDesc vdesc;
        vdesc.prefer_srgb = !unorm;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vk(window.sdl(), vdesc);
        vimkorin::FontAtlas atlas;
        int releases = 0;
        vimkorin::vulkan::Renderer renderer(
            {vk.physical_device(), vk.device(), vk.swap_format(), app::VkContext::kFramesInFlight},
            atlas);
        const vimkorin::Theme theme;
        const vimkorin::CellMetrics m = vimkorin::measure_cell_metrics(atlas, theme, scale);
        std::printf("gpu %s, target %s, scale %dx, cell %dx%d px\n", vk.gpu_name(),
                    vk.srgb_target() ? "sRGB" : "UNORM", scale, m.cell_w(), m.cell_h());

        // --- build the card ---------------------------------------------------------
        vimkorin::DrawList dl;
        vimkorin::Canvas c(theme, m, dl);
        const int cw = m.cell_w(), ch = m.cell_h();
        int win_w = 0, win_h = 0;
        window.pixel_size(win_w, win_h);
        // The card is measured in cells and must fit the window at any scale.
        const int cols = std::min(60, win_w / cw - 2);
        const vimkorin::Rect editor{cw, ch, cols * cw, 8 * ch};
        c.fill(editor, vimkorin::Token::editor);
        const std::string sample =
            std::string("text on editor: Mmmm ||| ### != -> == 0123").substr(0, std::size_t(cols - 2));
        c.text(editor.x + cw, editor.y + ch, ch, vimkorin::FontRole::grid, vimkorin::Token::text, sample);
        c.text(editor.x + cw, editor.y + 2 * ch, ch, vimkorin::FontRole::grid, vimkorin::Token::text,
               "# bold title", true);
        c.text(editor.x + cw, editor.y + 3 * ch, ch, vimkorin::FontRole::small, vimkorin::Token::muted,
               "muted 14px status text");
        const int line_y   = editor.y + 5 * ch;
        const int dash_y   = editor.y + 6 * ch;
        const int edge_y   = editor.y + 7 * ch;
        const int line_len = (cols - 2) * cw;
        c.hline(editor.x + cw, line_y, line_len, theme.lines.border, vimkorin::Token::line);
        c.hline(editor.x + cw, dash_y, line_len, theme.lines.separator, vimkorin::Token::line,
                vimkorin::LineStyle::dashed);
        c.hline(editor.x + cw, edge_y, 10 * cw, theme.lines.accent_edge, vimkorin::Token::accent);
        c.vline(editor.x + 12 * cw, edge_y - ch / 2, ch / 2, theme.lines.callout,
                vimkorin::Token::muted);
        // A second draw list, drawn on top in the same frame as target 1: the image and
        // the swatches.
        vimkorin::DrawList dl2;
        vimkorin::Canvas c2(theme, m, dl2);
        // a host image right of the text, drawn upside down (v flipped)
        const vimkorin::Rgb8 texels[4] = {theme[vimkorin::Token::accent], theme[vimkorin::Token::text],
                                          theme[vimkorin::Token::muted], theme[vimkorin::Token::line]};
        std::uint8_t rgba[16];
        for (int i = 0; i < 4; ++i) {
            rgba[i * 4 + 0] = texels[i].r;
            rgba[i * 4 + 1] = texels[i].g;
            rgba[i * 4 + 2] = texels[i].b;
            rgba[i * 4 + 3] = 255;
        }
        const app::Texture host(vk, 2, 2, rgba, /*nearest=*/true);  // texel-exact for the check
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
        const vimkorin::Rect img{editor.right() - 9 * cw, editor.y + 2 * ch, 8 * cw, 2 * ch};
        c2.image(img, tex, {0.0f, 1.0f, 1.0f, 0.0f});
        c2.image(img, tex + 1000);  // an unknown id is skipped, not a crash
        // palette swatches
        int sx = cw;
        for (int t = 0; t < vimkorin::kTokenCount && sx + 3 * cw < win_w; ++t) {
            c2.fill({sx, editor.bottom() + ch, 3 * cw, 2 * ch}, static_cast<vimkorin::Token>(t));
            sx += 3 * cw + m.px(theme.spacing.s2);
        }

        // --- warm up: one frame in flight with a few glyphs ---------------------------
        // The card's other glyphs are new in the next frame: they reach the GPU through
        // the incremental upload while this frame may still be running.
        {
            vimkorin::DrawList warm;
            vimkorin::Canvas cw0(theme, m, warm);
            cw0.text(editor.x, editor.y, ch, vimkorin::FontRole::grid, vimkorin::Token::text, "tex");
            for (bool sent = false; !sent;) {
                int w, h;
                window.pixel_size(w, h);
                auto frame = vk.begin_frame(w, h);
                if (!frame) { SDL_Delay(16); continue; }
                renderer.prepare(frame->cmd, frame->frame_index, theme, m, warm);
                vk.begin_rendering(*frame, vimkorin::vulkan::clear_color(theme, vimkorin::Token::desk,
                                                                         vk.swap_format()));
                renderer.draw(frame->cmd, frame->frame_index, frame->extent);
                vk.end_rendering(*frame);
                vk.end_frame(*frame);
                sent = true;
            }
        }

        // --- render + read back -----------------------------------------------------
        vimkorin::app::Readback rb;
        bool done = false;
        while (!done) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {}
            int w, h;
            window.pixel_size(w, h);
            auto frame = vk.begin_frame(w, h);
            if (!frame) { SDL_Delay(16); continue; }
            renderer.prepare(frame->cmd, frame->frame_index, theme, m, dl);
            renderer.prepare(frame->cmd, frame->frame_index, theme, m, dl2, /*target=*/1);
            vk.begin_rendering(*frame, vimkorin::vulkan::clear_color(theme, vimkorin::Token::desk,
                                                                     vk.swap_format()));
            renderer.draw(frame->cmd, frame->frame_index, frame->extent);
            renderer.draw(frame->cmd, frame->frame_index, frame->extent, /*target=*/1);
            vk.end_rendering(*frame);
            vk.end_frame(*frame, &rb);
            done = rb.width > 0;
        }
        if (!app::write_png(out, rb.width, rb.height, rb.rgba))
            std::printf("error: cannot write %s\n", out.c_str());
        else
            std::printf("wrote %s (%dx%d)\n", out.c_str(), rb.width, rb.height);

        // --- checks -------------------------------------------------------------
        Probe p{rb};
        const vimkorin::Rgb8 bg = p.at(editor.right() - 2, editor.y + 2);
        report(bg == theme[vimkorin::Token::editor], "editor background " + hex(bg) + " (want #1B1A18)");

        int exact = 0, other_opaque = 0;
        const vimkorin::Rgb8 want = theme[vimkorin::Token::text];
        const int tx0 = editor.x + cw, tx1 = tx0 + int(sample.size()) * cw;
        for (int y = editor.y + ch; y < editor.y + 2 * ch; ++y)
            for (int x = tx0; x < tx1; ++x) {
                const vimkorin::Rgb8 px = p.at(x, y);
                if (px == want) ++exact;
                else if (px.r > want.r || px.g > want.g || px.b > want.b) ++other_opaque;
            }
        report(exact > 0 && other_opaque == 0,
               "text on editor: " + std::to_string(exact) + " px exactly #E6E1D6, " +
                   std::to_string(other_opaque) + " px brighter than text");

        auto check_band = [&](const char* name, int y0, int thick, int x0, int len, vimkorin::Token t,
                              bool dashed) {
            const vimkorin::Rgb8 col = theme[t];
            int bad = 0, on = 0;
            for (int y = y0 - 1; y <= y0 + thick; ++y)
                for (int x = x0; x < x0 + len; ++x) {
                    const vimkorin::Rgb8 px = p.at(x, y);
                    const bool inside = y >= y0 && y < y0 + thick;
                    if (inside && px == col) ++on;
                    else if (inside && !dashed) ++bad;
                    else if (!inside && px != theme[vimkorin::Token::editor]) ++bad;
                    else if (inside && px != theme[vimkorin::Token::editor] && px != col) ++bad;
                }
            report(bad == 0 && on > 0, std::string(name) + ": " + std::to_string(thick) +
                                           " px thick, " + std::to_string(bad) + " stray px");
        };
        check_band("1px border", line_y, m.px(1), editor.x + cw, line_len, vimkorin::Token::line, false);
        check_band("1px dashed", dash_y, m.px(1), editor.x + cw, line_len, vimkorin::Token::line, true);
        check_band("2px accent edge", edge_y, m.px(2), editor.x + cw, 10 * cw, vimkorin::Token::accent,
                   false);
        // dash period: first dash must be exactly dash_on * scale wide
        int run = 0;
        for (int x = editor.x + cw; p.at(x, dash_y) == theme[vimkorin::Token::line]; ++x) ++run;
        report(run == m.px(theme.lines.dash_on),
               "dash length " + std::to_string(run) + " px (want " +
                   std::to_string(m.px(theme.lines.dash_on)) + ")");

        // Flipped: the bottom texels are on top.
        const int qx[2] = {img.x + img.w / 4, img.x + 3 * img.w / 4};
        const int qy[2] = {img.y + img.h / 4, img.y + 3 * img.h / 4};
        const vimkorin::Rgb8 want_img[4] = {texels[2], texels[3], texels[0], texels[1]};
        int img_bad = 0;
        for (int i = 0; i < 4; ++i) {
            const vimkorin::Rgb8 got = p.at(qx[i % 2], qy[i / 2]);
            if (got != want_img[i]) {
                ++img_bad;
                std::printf("       image quadrant %d: %s (want %s)\n", i, hex(got).c_str(),
                            hex(want_img[i]).c_str());
            }
        }
        report(img_bad == 0, "host image: 4 quadrants texel-exact, v flipped");
        // The swatches come from target 1: each reads its token exactly.
        // The image (also target 1) is checked below; swatches below the window at large
        // scales are not probed.
        int swatch_bad = 0, swatches = 0;
        const int swatch_y = editor.bottom() + 2 * ch;
        sx = cw;
        for (int t = 0; t < vimkorin::kTokenCount && sx + 3 * cw < win_w; ++t) {
            if (swatch_y < rb.height && sx + cw < rb.width) {
                ++swatches;
                if (p.at(sx + cw, swatch_y) != theme[static_cast<vimkorin::Token>(t)]) ++swatch_bad;
            }
            sx += 3 * cw + m.px(theme.spacing.s2);
        }
        report(swatch_bad == 0, "second draw list (target 1): " + std::to_string(swatches) +
                                    " swatches probed, " + std::to_string(swatch_bad) + " off");
        handle.replace(host.view(),host.sampler());
        report(releases == 0 && renderer.has_texture(tex), "registration: pending until slot completion");
        vk.wait_idle();
        for (std::uint32_t i = 0; i < app::VkContext::kFramesInFlight; ++i) renderer.complete_frame(i);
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
                                          (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)))
                    quit = true;
            }
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    std::printf("%s\n", failures ? "render_check: FAILED" : "render_check: all ok");
    return failures ? 1 : 0;
}
