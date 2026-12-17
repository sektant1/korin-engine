// sandbox: vim-korin running as a library on the app helper. Splits of real text
// editors (embedded Neovim, bundled config), the status line, the `:` command line and
// the `~` console, all driven by ModalInput and one CommandRegistry. The controller is
// sandbox/editor.hpp, unit-tested without a window.
//
//   sandbox [FILE] [--scale N] [--size WxH] [--config init.lua] [--nvim PATH]
//           [--no-explorer] [--keys KEYS] [--screenshot out.png]
//
// The file explorer (the current folder) opens at the left; <leader>e toggles it,
// <CR> opens a file in the last text window. :Showcase shows every component.
//
// Config: --config FILE, else ~/.config/vim-korin/init.lua, else sandbox/init.lua
// (an example of the vk Lua API). :ReloadConfig loads it again.
//
// KEYS is vim notation, replayed before the first frame: "ihello<Esc>:vsp<CR>".
// --screenshot renders one frame, writes it and exits.
//
// Keys: text editing as in Neovim · `:` commands · `~` or `` ` `` console (Normal mode)
// · Ctrl+h/j/k/l and Vim's <C-w> keys for windows (w W p t b, s v n c q o, x H J K L,
//   = < > + - _ |, with counts), :resize, :vertical resize; click a window to focus it,
//   drag a separator to resize · the explorer stays at the left, full height
// · a key sequence held 300 ms (or <leader>?) shows which keys follow; ? there or
//   :Keymaps lists every keymap
// · <leader>e explorer (Space is the leader) · F10 or Alt+letter opens the menu bar,
// with the mouse opening titles and choosing entries.
// Commands: :e :w :saveas :wq :enew :sp :vsp :close :only :q :qa :wincmd :echo :help
// :clear :map :set :Keymaps :Explore :Showcase :ReloadConfig :Menu :lua :source,
// :BuildGame and :DebugStart (samples);
// anything else goes to Neovim.
#include "editor.hpp"

#include "vimkorin/app/image_io.hpp"
#include "vimkorin/app/vk_context.hpp"
#include "vimkorin/app/window.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/key_notation.hpp"
#include "vimkorin/sdl3/platform.hpp"
#include "vimkorin/vulkan/renderer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace vk = vimkorin;
namespace app = vimkorin::app;

namespace {

struct Options {
    int scale = 0;  // 0: from the display
    int width = 1280, height = 800;
    std::string keys;
    std::string screenshot;
    std::string config;
    std::string file;
    std::string nvim = "nvim";
    bool explorer = true;
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--scale" && more) o.scale = std::atoi(argv[++i]);
        else if (a == "--size" && more) std::sscanf(argv[++i], "%dx%d", &o.width, &o.height);
        else if (a == "--keys" && more) o.keys = argv[++i];
        else if (a == "--screenshot" && more) o.screenshot = argv[++i];
        else if (a == "--config" && more) o.config = argv[++i];
        else if (a == "--nvim" && more) o.nvim = argv[++i];
        else if (a == "--no-explorer") o.explorer = false;
        else if (!a.starts_with("--")) o.file = a;
    }
    return o;
}

std::string pick_config(const std::string& flag) {
    if (!flag.empty()) return flag;
    const std::string user = vk::lua::default_config_path("vim-korin");
    if (std::filesystem::exists(user)) return user;
    return VIMKORIN_SANDBOX_INIT;  // the example next to this file
}

}  // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    try {
        app::Window window({"vim-korin sandbox", opt.width, opt.height});
        app::VkContextDesc vdesc;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vkc(window.sdl(), vdesc);
        vk::FontAtlas atlas;
        vk::vulkan::Renderer renderer(
            {vkc.physical_device(), vkc.device(), vkc.swap_format(), app::VkContext::kFramesInFlight},
            atlas);
        const vk::Theme theme;

        int scale = opt.scale > 0 ? opt.scale : vk::sdl3::integer_scale(window.sdl());
        vk::CellMetrics metrics = vk::measure_cell_metrics(atlas, theme, scale);
        vk::neovim::SessionOptions nopt;
        nopt.executable = opt.nvim;
        nopt.palette = theme.palette;
        vk::Editor ed(pick_config(opt.config), opt.file, nopt);
        if (opt.explorer) ed.explore({}, false);  // at the left, focus stays on the text

        // Lay out once so replayed keys see real geometry.
        auto layout_once = [&] {
            int w, h;
            window.pixel_size(w, h);
            vk::DrawList scratch;
            vk::Canvas c(theme, metrics, scratch);
            ed.build_frame(c, w, h);
        };
        layout_once();
        for (const auto& k : vk::parse_keys(opt.keys)) {
            ed.key(k, static_cast<std::int64_t>(SDL_GetTicks()));
            layout_once();
        }
        // Neovim redraws asynchronously: let it settle (100 ms without changes, at most
        // 2 s) so a --screenshot shows the result of the replayed keys.
        for (int quiet = 0, waited = 0; quiet < 10 && waited < 200; ++waited) {
            SDL_Delay(10);
            const bool changed = ed.tick(static_cast<std::int64_t>(SDL_GetTicks()));
            layout_once();
            quiet = changed ? 0 : quiet + 1;
        }

        vk::DrawList dl;
        bool dirty = true;
        bool cursor_shown = true;
        while (!ed.quit()) {
            if (dirty) {
                int w, h;
                window.pixel_size(w, h);
                dl.clear();
                vk::Canvas c(theme, metrics, dl);
                ed.build_frame(c, w, h);
                cursor_shown = ed.cursor_visible(theme, static_cast<std::int64_t>(SDL_GetTicks()));
                if (auto frame = vkc.begin_frame(w, h)) {
                    renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, dl);
                    vkc.begin_rendering(*frame, vk::vulkan::clear_color(theme, vk::Token::desk,
                                                                        vkc.swap_format()));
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
                        std::printf("wrote %s (%dx%d, %dx)\n", opt.screenshot.c_str(), rb.width,
                                    rb.height, scale);
                        return 0;
                    }
                } else {
                    SDL_Delay(16);  // minimized or swapchain out of date: try again
                    continue;
                }
            }

            // Still UI: sleep until something happens (guide 1, "Still"). We wake for a
            // pending key sequence, the Insert cursor blink and Neovim redraws.
            SDL_Event e;
            const auto now = static_cast<std::int64_t>(SDL_GetTicks());
            const std::int64_t deadline = ed.next_deadline(theme, now);
            const bool got = deadline < 0
                ? SDL_WaitEvent(&e)
                : SDL_WaitEventTimeout(&e, static_cast<Sint32>(std::max<std::int64_t>(0, deadline - now)));
            if (!got) {
                const auto t = static_cast<std::int64_t>(SDL_GetTicks());
                dirty = ed.tick(t) || ed.cursor_visible(theme, t) != cursor_shown;
                continue;
            }
            do {
                switch (e.type) {
                    case SDL_EVENT_QUIT:  // the window manager's close obeys unsaved changes
                        if (ed.request_quit().ok) return 0;
                        dirty = true;
                        break;
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    case SDL_EVENT_WINDOW_EXPOSED: dirty = true; break;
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
                            ed.key(*ev, static_cast<std::int64_t>(SDL_GetTicks()));
                            dirty = true;
                        } else if (auto mev = vk::sdl3::translate_mouse(e, window.sdl())) {
                            ed.mouse(*mev, static_cast<std::int64_t>(SDL_GetTicks()));
                            dirty = true;
                        }
                }
            } while (SDL_PollEvent(&e));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    return 0;
}
