// sandbox: Korin UI running as a library on the app helper. Splits of real text
// editors (embedded Neovim, bundled config), the status line, the `:` command line and
// the `~` console: a kr::ui::Workspace (core/include/korin/ui/workspace.h), which
// sandbox/editor.h gives the embedded Neovim, the Lua config and a sample menu.
//
//   sandbox [FILE] [--scale N] [--size WxH] [--config init.lua] [--nvim PATH]
//           [--no-explorer] [--keys KEYS] [--screenshot out.png]
//
// The file explorer (the current folder) opens at the left; <leader>e toggles it,
// <CR> opens a file in the last text window. :Showcase shows every component.
//
// Config: --config FILE, else ~/.config/korin/init.lua (or the older
// ~/.config/Korin UI/init.lua), else sandbox/init.lua
// (an example of the vk Lua API). :ReloadConfig loads it again.
//
// KEYS is vim notation, replayed before the first frame: "ihello<Esc>:vsp<CR>".
// --screenshot renders one frame, writes it and exits.
// KR_UI_PERF=1 prints, once a second, frames drawn, why, and their CPU time.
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
// :BuildGame, :DebugStart, :GameView, :Hierarchy and :Inspector (samples; the inspector is
// Dear ImGui in a window) · :SaveLayout / :LoadLayout;
// anything else goes to Neovim.
#include "korin/ui/app/image_io.h"
#include "korin/ui/app/texture.h"
#include "korin/ui/app/vk_context.h"
#include "korin/ui/app/window.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/sdl3/input_router.h"
#include "korin/ui/sdl3/platform.h"
#include "korin/ui/vulkan/renderer.h"

#include <SDL3/SDL.h>

#include "editor.h"

#ifdef KR_UI_SANDBOX_IMGUI
#include "korin/ui/imgui/fields.h"
#include "korin/ui/imgui/inspector.h"
#include "korin/ui/imgui/vulkan_host.h"
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace vk = kr::ui;
namespace app = kr::ui::app;

namespace {

struct Options {
    int scale = 0; // 0: from the display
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
        if (a == "--scale" && more) {
            o.scale = std::atoi(argv[++i]);
        } else if (a == "--size" && more) {
            std::sscanf(argv[++i], "%dx%d", &o.width, &o.height);
        } else if (a == "--keys" && more) {
            o.keys = argv[++i];
        } else if (a == "--screenshot" && more) {
            o.screenshot = argv[++i];
        } else if (a == "--config" && more) {
            o.config = argv[++i];
        } else if (a == "--nvim" && more) {
            o.nvim = argv[++i];
        } else if (a == "--no-explorer") {
            o.explorer = false;
        } else if (!a.starts_with("--")) {
            o.file = a;
        }
    }
    return o;
}

std::string pickConfig(const std::string& flag) {
    if (!flag.empty()) {
        return flag;
    }
    // ~/.config/korin/init.lua; the standalone library's ~/.config/Korin UI still works
    for (const char* app : {"korin", "Korin UI"}) {
        const std::string user = vk::lua::defaultConfigPath(app);
        if (std::filesystem::exists(user)) {
            return user;
        }
    }
    return KR_UI_SANDBOX_INIT; // the example next to this file
}

// A 16:9 test image: a sky gradient over a checkered floor, what a scene view shows.
constexpr int kGameW = 320, kGameH = 180;

std::vector<std::uint8_t> testImage(int w, int h) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto* p = &px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                           static_cast<std::size_t>(x)) *
                          4];
            if (y < h * 3 / 5) { // sky
                const int t = y * 255 / (h * 3 / 5);
                p[0] = static_cast<std::uint8_t>(40 + t / 4);
                p[1] = static_cast<std::uint8_t>(70 + t / 3);
                p[2] = static_cast<std::uint8_t>(130 + t / 3);
            } else { // floor
                const bool dark = ((x / 20) + ((y - h * 3 / 5) / 12)) % 2;
                p[0] = p[1] = p[2] = static_cast<std::uint8_t>(dark ? 70 : 150);
            }
            p[3] = 255;
        }
    }
    return px;
}

#ifdef KR_UI_SANDBOX_IMGUI
// Typed fields: each member is declared once; the inspector stages edits on a copy and
// commits them in one write (the sample scene refuses an empty name).
void sceneInspector(vk::sandbox::Editor& ed) {
    using vk::sandbox::Entity;
    auto fields = std::make_shared<vk::imgui::Fields<Entity>>();
    fields->get = [&ed](std::uint64_t id) -> std::optional<Entity> {
        const auto* e = ed.scene().find(id);
        return e ? std::optional<Entity>(*e) : std::nullopt;
    };
    fields->commit = [&ed](std::uint64_t id, const Entity& next) -> vk::CommandResult {
        auto* e = ed.scene().find(id);
        if (!e) {
            return {false, "Entity no longer exists"};
        }
        if (next.name.empty()) {
            return {false, "Name cannot be empty"};
        }
        const bool renamed = e->name != next.name;
        *e = next;
        if (renamed) {
            ed.sceneChanged();
        }
        return {true, "Changes applied"};
    };
    fields->title = [](const Entity& e) { return e.name; };
    fields->bind("Entity.name", &Entity::name);
    fields->bind("Entity.visible", &Entity::visible);
    fields->bind("Transform.position", &Entity::position, {.unit = "m"});
    fields->bind("Render.layer", &Entity::layer, {.step = 1, .range = vk::imgui::Range{0, 31}});
    fields->bind("Render.tint", &Entity::tint, {.step = 0.05f, .kind = vk::imgui::FieldKind::Color});
    vk::imgui::attachInspector(
        ed,
        [fields](std::uint64_t id) { return fields->describe(id); },
        [fields](std::uint64_t id, const vk::imgui::Changes& c) { return fields->apply(id, c); });
}
#endif

} // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    try {
        app::Window window({"Korin UI sandbox", opt.width, opt.height});
        app::VkContextDesc vdesc;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vkc(window.sdl(), vdesc);
        // The stand-in for a game's render target (:GameView). Declared before the
        // renderer, so it is destroyed after it (the renderer waits for the GPU).
        const auto gamePixels = testImage(kGameW, kGameH);
        app::Texture gameImage(vkc, kGameW, kGameH, gamePixels);
        int scale = opt.scale > 0 ? opt.scale : vk::sdl3::integerScale(window.sdl());
        vk::neovim::SessionOptions nopt;
        nopt.executable = opt.nvim;
        // :Settings saves next to the user's config, never next to a --config in a checkout
        const auto settingsFile =
            std::filesystem::path(vk::lua::defaultConfigPath("korin")).parent_path() / "settings.lua";
        vk::sandbox::Editor ed(pickConfig(opt.config), opt.file, nopt, settingsFile);
        ed.setScale(scale);
        if (opt.file.empty()) { // first steps, on the command line (guide 8: feedback is text)
            ed.input().echo("<Space><Space> find · <Space>? keys · :help commands · ~ console · :q quit");
        }
        const auto& theme = ed.theme();
        const auto& metrics = ed.metrics();
        vk::sdl3::InputRouter input(ed, window.sdl());
        ed.setClipboard(vk::sdl3::clipboard());
        vk::vulkan::Renderer renderer(
            {vkc.physicalDevice(), vkc.device(), vkc.swapFormat(), app::VkContext::kFramesInFlight},
            ed.atlas());
        auto viewport = renderer.registerTexture(gameImage.view(), gameImage.sampler());
        ed.setGameTexture(viewport.id(), kGameW, kGameH);
        // at the left, focus stays on the text; :Settings > Editor can turn it off
        const auto explorer = ed.settings().value("Editor.explorer");
        if (opt.explorer && (!explorer || std::get<bool>(*explorer))) {
            ed.explore({}, false);
        }

#ifdef KR_UI_SANDBOX_IMGUI
        vk::imgui::VulkanHost imgui(window, vkc);
        imgui.applyTheme(theme, metrics);
        sceneInspector(ed);
        auto imguiFrame = [&] { imgui.frame(); };
#else
        auto imguiFrame = [] {};
#endif

        // Lay out once so replayed keys see real geometry.
        auto layoutOnce = [&] {
            int w, h;
            window.pixelSize(w, h);
            ed.draw(w, h, static_cast<std::int64_t>(SDL_GetTicks()));
            imguiFrame();
        };
        layoutOnce();
        for (const auto& k : vk::parseKeys(opt.keys)) {
            ed.processEvent(k, static_cast<std::int64_t>(SDL_GetTicks()));
            layoutOnce();
        }
        // Neovim redraws asynchronously: let it settle (100 ms without changes, at most
        // 2 s) so a --screenshot shows the result of the replayed keys.
        for (int quiet = 0, waited = 0; quiet < 10 && waited < 200; ++waited) {
            SDL_Delay(10);
            const bool changed = ed.tick(static_cast<std::int64_t>(SDL_GetTicks()));
            layoutOnce();
            quiet = changed ? 0 : quiet + 1;
        }

        bool dirty = true;
        bool cursorShown = true;
        // KR_UI_PERF=1: once a second, frames drawn and their CPU time (draw lists,
        // ImGui and command recording), to stderr.
        const bool perf = std::getenv("KR_UI_PERF") != nullptr;
        int perfFrames = 0, perfWakes = 0, perfTicks = 0, perfInput = 0, perfImgui = 0;
        std::map<std::uint32_t, int> perfEvents;
        double perfMs = 0, perfWorst = 0, perfEd = 0, perfDraw = 0, perfPrepare = 0, perfAcquire = 0;
        auto perfSince = SDL_GetTicksNS();
        while (!ed.quit()) {
            if (perf && SDL_GetTicksNS() - perfSince >= 1000000000ull) {
                std::fprintf(
                    stderr,
                    "perf: %d frames, %d wakes (tick %d, input %d, imgui %d), cpu %.2f ms/frame (worst %.2f)",
                    perfFrames,
                    perfWakes,
                    perfTicks,
                    perfInput,
                    perfImgui,
                    perfFrames ? perfMs / perfFrames : 0.0,
                    perfWorst);
                for (auto [type, n] : perfEvents) {
                    std::fprintf(stderr, " ev%#x:%d", type, n);
                }
                if (perfFrames) {
                    std::fprintf(stderr,
                                 " | editor %.2f draw+imgui %.2f acquire %.2f prepare %.2f",
                                 perfEd / perfFrames,
                                 perfDraw / perfFrames,
                                 perfAcquire / perfFrames,
                                 perfPrepare / perfFrames);
                }
                perfEd = perfDraw = perfAcquire = perfPrepare = 0;
                std::fprintf(stderr, "\n");
                perfFrames = perfWakes = perfTicks = perfInput = perfImgui = 0;
                perfEvents.clear();
                perfMs = perfWorst = 0;
                perfSince = SDL_GetTicksNS();
            }
            if (dirty) {
                const auto perfStart = SDL_GetTicksNS();
                int w, h;
                window.pixelSize(w, h);
                const auto& [dl, overlays] = ed.draw(w, h, static_cast<std::int64_t>(SDL_GetTicks()));
                const auto perfEditor = SDL_GetTicksNS();
                perfEd += static_cast<double>(perfEditor - perfStart) / 1e6;
                imguiFrame();
                const auto perfDrawn = SDL_GetTicksNS();
                perfDraw += static_cast<double>(perfDrawn - perfStart) / 1e6;
                cursorShown = ed.cursorVisible(theme, static_cast<std::int64_t>(SDL_GetTicks()));
                auto frame = vkc.beginFrame(w, h);
                const auto perfAcquired = SDL_GetTicksNS();
                perfAcquire += static_cast<double>(perfAcquired - perfDrawn) / 1e6;
                if (frame) {
                    renderer.completeFrame(frame->frameIndex);
                    renderer.prepare(frame->cmd, frame->frameIndex, theme, metrics, dl);
                    renderer.prepare(frame->cmd, frame->frameIndex, theme, metrics, overlays, 1);
                    perfPrepare += static_cast<double>(SDL_GetTicksNS() - perfAcquired) / 1e6;
                    vkc.beginRendering(*frame,
                                       vk::vulkan::clearColor(theme, vk::Token::Desk, vkc.swapFormat()));
                    renderer.draw(frame->cmd, frame->frameIndex, frame->extent);
#ifdef KR_UI_SANDBOX_IMGUI
                    imgui.render(frame->cmd);
#endif
                    renderer.draw(frame->cmd, frame->frameIndex, frame->extent, 1);
                    vkc.endRendering(*frame);
                    app::Readback rb;
                    vkc.endFrame(*frame, opt.screenshot.empty() ? nullptr : &rb);
                    dirty = false;
                    const double spent = static_cast<double>(SDL_GetTicksNS() - perfStart) / 1e6;
                    ++perfFrames;
                    perfMs += spent;
                    perfWorst = std::max(perfWorst, spent);
                    if (!opt.screenshot.empty()) {
                        if (!app::writePng(opt.screenshot, rb.width, rb.height, rb.rgba)) {
                            std::fprintf(stderr, "error: cannot write %s\n", opt.screenshot.c_str());
                            return 1;
                        }
                        std::printf(
                            "wrote %s (%dx%d, %dx)\n", opt.screenshot.c_str(), rb.width, rb.height, scale);
                        return 0;
                    }
                } else {
                    SDL_Delay(16); // minimized or swapchain out of date: try again
                    continue;
                }
            }

            // Still UI: sleep until something happens (guide 1, "Still"). We wake for a
            // pending key sequence, the Insert cursor blink and Neovim redraws.
            SDL_Event e;
            const auto now = static_cast<std::int64_t>(SDL_GetTicks());
            std::int64_t deadline = ed.nextDeadline(theme, now);
#ifdef KR_UI_SANDBOX_IMGUI
            const bool imguiSettling = imgui.settling(); // ImGui takes queued keys one frame at a time
            if (imguiSettling) {
                deadline = now + 16;
            }
#endif
            const bool got = deadline < 0
                                 ? SDL_WaitEvent(&e)
                                 : SDL_WaitEventTimeout(
                                       &e, static_cast<Sint32>(std::max<std::int64_t>(0, deadline - now)));
            ++perfWakes;
            if (!got) {
                const auto t = static_cast<std::int64_t>(SDL_GetTicks());
                dirty = ed.tick(t) || ed.cursorVisible(theme, t) != cursorShown;
                perfTicks += dirty;
#ifdef KR_UI_SANDBOX_IMGUI
                dirty = dirty || imguiSettling;
#endif
                continue;
            }
            do {
                switch (e.type) {
                case SDL_EVENT_QUIT: // the window manager's close obeys unsaved changes
                    if (ed.requestQuit().ok) {
                        return 0;
                    }
                    dirty = true;
                    break;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_EXPOSED:
                    dirty = true;
                    break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    if (opt.scale <= 0) {
                        scale = vk::sdl3::integerScale(window.sdl());
                        ed.setScale(scale);
                    }
#ifdef KR_UI_SANDBOX_IMGUI
                    imgui.event(e, false, false);
                    imgui.applyTheme(theme, metrics);
#endif
                    dirty = true;
                    break;
                default:
                    const auto target = input.processEvent(e, static_cast<std::int64_t>(SDL_GetTicks()));
                    if (target != vk::InputTarget::Ignored) {
                        dirty = true;
                        ++perfInput;
                        ++perfEvents[e.type];
                    }
#ifdef KR_UI_SANDBOX_IMGUI
                    imgui.event(e, target != vk::InputTarget::Ignored, target == vk::InputTarget::Panel);
#endif
                }
            } while (SDL_PollEvent(&e));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    return 0;
}
