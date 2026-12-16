// sandbox: three empty splits and the status line, on the vim-korin app helper.
//
//   sandbox [--scale N] [--size WxH] [--keys "C-l C-j ..."] [--screenshot out.png]
//
// Ctrl+h/j/k/l move focus between windows by geometry. --keys replays key chords
// before the first frame; --screenshot renders one frame, writes it and exits.
#include "vimkorin/app/image_io.hpp"
#include "vimkorin/app/vk_context.hpp"
#include "vimkorin/app/window.hpp"
#include "vimkorin/focus.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/sdl3/platform.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/status_line.hpp"
#include "vimkorin/vulkan/renderer.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <optional>
#include <sstream>
#include <string>

namespace vk = vimkorin;
namespace app = vimkorin::app;

namespace {

struct Options {
    int scale = 0;  // 0: from the display
    int width = 1280, height = 800;
    std::string keys;
    std::string screenshot;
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
    }
    return o;
}

// "C-l" -> Ctrl+l, "x" -> x
std::optional<vk::KeyEvent> parse_chord(const std::string& s) {
    if (s.size() == 3 && s[0] == 'C' && s[1] == '-') return vk::KeyEvent{char32_t(s[2]), vk::mod_ctrl};
    if (s.size() == 1) return vk::KeyEvent{char32_t(s[0]), vk::mod_none};
    return std::nullopt;
}

struct Editor {
    vk::LayoutTree tree;
    vk::WindowId focused = vk::kNoWindow;
    vk::CellRect grid;
    vk::Layout layout;

    Editor() {
        // [a | b / 1], built with the :vsp / :sp equivalents. Like Neovim, focus
        // follows the newest window.
        const vk::WindowId a = tree.vsplit(1);
        focused = tree.hsplit(1);
        (void)a;
    }

    void handle(const vk::KeyEvent& ev) {
        if (auto dir = vk::focus_direction(ev))
            focused = vk::focus_neighbor(layout, focused, *dir);
    }
};

void build_frame(vk::Canvas& c, Editor& ed, int w, int h) {
    const vk::Theme& th = c.theme();
    const vk::CellMetrics& m = c.metrics();
    const int status_h = vk::status_line_height(th, m);
    const vk::Rect windows_px{0, 0, w, std::max(0, h - status_h)};
    ed.grid = vk::grid_for(windows_px, m);
    ed.layout = ed.tree.layout(ed.grid);
    const auto views = vk::draw_split_view(c, ed.layout, ed.grid, windows_px);

    // Empty buffers: line 1 is blank, every row past the end starts with "~" (6.11).
    for (const auto& v : views)
        for (int row = 1; row < v.cells.rows; ++row)
            c.text(v.px.x, v.px.y + row * m.cell_h(), m.cell_h(), vk::FontRole::grid,
                   vk::Token::muted, "~");
    vk::draw_focus_outline(c, views, ed.focused);

    vk::StatusLine s;
    s.mode = vk::Mode::normal;
    s.name = "[No Name]";
    s.fields = {"win " + std::to_string(ed.focused), "0:0", "All"};
    const vk::Rect status_px{0, windows_px.bottom(), w, h - windows_px.bottom()};
    vk::draw_status_line(c, vk::layout_status_line(s, status_px, th, m));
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
        Editor ed;

        // Lay out once so replayed keys see real geometry.
        {
            int w, h;
            window.pixel_size(w, h);
            vk::DrawList scratch;
            vk::Canvas c(theme, metrics, scratch);
            build_frame(c, ed, w, h);
        }
        std::istringstream keys(opt.keys);
        for (std::string chord; keys >> chord;)
            if (auto ev = parse_chord(chord)) ed.handle(*ev);

        vk::DrawList dl;
        bool dirty = true, running = true;
        while (running) {
            if (dirty) {
                int w, h;
                window.pixel_size(w, h);
                dl.clear();
                vk::Canvas c(theme, metrics, dl);
                build_frame(c, ed, w, h);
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
                        std::printf("wrote %s (%dx%d, %dx, focused win %u)\n",
                                    opt.screenshot.c_str(), rb.width, rb.height, scale, ed.focused);
                        return 0;
                    }
                } else {
                    SDL_Delay(16);  // minimized or swapchain out of date: try again
                    continue;
                }
            }

            // Still UI: sleep until something happens (guide 1, "Still").
            SDL_Event e;
            if (!SDL_WaitEvent(&e)) continue;
            do {
                switch (e.type) {
                    case SDL_EVENT_QUIT: running = false; break;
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
                            const vk::WindowId before = ed.focused;
                            ed.handle(*ev);
                            dirty |= ed.focused != before;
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
