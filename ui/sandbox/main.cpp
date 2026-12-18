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

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <cfloat>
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

std::string pick_config(const std::string& flag) {
    if (!flag.empty()) {
        return flag;
    }
    // ~/.config/korin/init.lua; the standalone library's ~/.config/Korin UI still works
    for (const char* app : {"korin", "Korin UI"}) {
        const std::string user = vk::lua::default_config_path(app);
        if (std::filesystem::exists(user)) {
            return user;
        }
    }
    return KR_UI_SANDBOX_INIT; // the example next to this file
}

// A 16:9 test image: a sky gradient over a checkered floor, what a scene view shows.
constexpr int kGameW = 320, kGameH = 180;

std::vector<std::uint8_t> test_image(int w, int h) {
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
// Dear ImGui with its own Vulkan + SDL3 backends, as a host engine would set it up.
struct ImGuiHost {
    ImGuiHost(app::Window& window, app::VkContext& vkc) : device(vkc.device()) {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigInputTextCursorBlink = false; // still UI: no blinking (guide, "Still")
        vk::imgui::add_font();
        ImGui_ImplSDL3_InitForVulkan(window.sdl());
        format = vkc.swap_format();
        ImGui_ImplVulkan_InitInfo ii{};
        ii.ApiVersion = VK_API_VERSION_1_3;
        ii.Instance = vkc.instance();
        ii.PhysicalDevice = vkc.physical_device();
        ii.Device = vkc.device();
        ii.QueueFamily = vkc.queue_family();
        ii.Queue = vkc.queue();
        ii.DescriptorPoolSize = 16;
        ii.MinImageCount = 2;
        ii.ImageCount = app::VkContext::kFramesInFlight + 1;
        ii.UseDynamicRendering = true;
        ii.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ii.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
        ii.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &format;
        if (!ImGui_ImplVulkan_Init(&ii)) {
            throw std::runtime_error("ImGui_ImplVulkan_Init failed");
        }
    }

    ~ImGuiHost() {
        vkDeviceWaitIdle(device);
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }

    ImGuiHost(const ImGuiHost&) = delete;
    ImGuiHost& operator=(const ImGuiHost&) = delete;

    // One ImGui frame: the panels the last Workspace::frame drew, over their windows.
    void frame(float px_per_unit) {
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        vk::imgui::submit_panels(px_per_unit);
        ImGui::Render();
    }

    VkDevice device;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

// Typed fields: each member is declared once; the inspector stages edits on a copy and
// commits them in one write (the sample scene refuses an empty name).
void scene_inspector(vk::sandbox::Editor& ed) {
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
            ed.scene_changed();
        }
        return {true, "Changes applied"};
    };
    fields->title = [](const Entity& e) { return e.name; };
    fields->bind("Entity.name", &Entity::name);
    fields->bind("Entity.visible", &Entity::visible);
    fields->bind("Transform.position", &Entity::position, {.unit = "m"});
    fields->bind("Render.layer", &Entity::layer, {.step = 1, .range = vk::imgui::Range{0, 31}});
    fields->bind("Render.tint", &Entity::tint, {.step = 0.05f, .kind = vk::imgui::FieldKind::color});
    vk::imgui::attach_inspector(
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
        const auto game_pixels = test_image(kGameW, kGameH);
        app::Texture game_image(vkc, kGameW, kGameH, game_pixels);
        int scale = opt.scale > 0 ? opt.scale : vk::sdl3::integer_scale(window.sdl());
        vk::neovim::SessionOptions nopt;
        nopt.executable = opt.nvim;
        // :Settings saves next to the user's config, never next to a --config in a checkout
        const auto settings_file =
            std::filesystem::path(vk::lua::default_config_path("korin")).parent_path() / "settings.lua";
        vk::sandbox::Editor ed(pick_config(opt.config), opt.file, nopt, settings_file);
        ed.set_scale(scale);
        if (opt.file.empty()) { // first steps, on the command line (guide 8: feedback is text)
            ed.input().echo("<Space><Space> find · <Space>? keys · :help commands · ~ console · :q quit");
        }
        const auto& theme = ed.theme();
        const auto& metrics = ed.metrics();
        vk::sdl3::InputRouter input(ed, window.sdl());
        ed.set_clipboard(vk::sdl3::clipboard());
        vk::vulkan::Renderer renderer(
            {vkc.physical_device(), vkc.device(), vkc.swap_format(), app::VkContext::kFramesInFlight},
            ed.atlas());
        auto viewport = renderer.register_texture(game_image.view(), game_image.sampler());
        ed.set_game_texture(viewport.id(), kGameW, kGameH);
        // at the left, focus stays on the text; :Settings > Editor can turn it off
        const auto explorer = ed.settings().value("Editor.explorer");
        if (opt.explorer && (!explorer || std::get<bool>(*explorer))) {
            ed.explore({}, false);
        }

#ifdef KR_UI_SANDBOX_IMGUI
        ImGuiHost imgui(window, vkc);
        float px_per_unit = SDL_GetWindowPixelDensity(window.sdl());
        vk::imgui::apply_theme(theme, metrics, vkc.srgb_target(), px_per_unit);
        scene_inspector(ed);
        auto imgui_frame = [&] { imgui.frame(px_per_unit); };
        int imgui_frames = 0; // frames ImGui still needs to settle its queued input
#else
        auto imgui_frame = [] {};
#endif

        // Lay out once so replayed keys see real geometry.
        auto layout_once = [&] {
            int w, h;
            window.pixel_size(w, h);
            ed.draw(w, h, static_cast<std::int64_t>(SDL_GetTicks()));
            imgui_frame();
        };
        layout_once();
        for (const auto& k : vk::parse_keys(opt.keys)) {
            ed.process_event(k, static_cast<std::int64_t>(SDL_GetTicks()));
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

        bool dirty = true;
        bool cursor_shown = true;
        // KR_UI_PERF=1: once a second, frames drawn and their CPU time (draw lists,
        // ImGui and command recording), to stderr.
        const bool perf = std::getenv("KR_UI_PERF") != nullptr;
        int perf_frames = 0, perf_wakes = 0, perf_ticks = 0, perf_input = 0, perf_imgui = 0;
        std::map<std::uint32_t, int> perf_events;
        double perf_ms = 0, perf_worst = 0, perf_ed = 0, perf_draw = 0, perf_prepare = 0, perf_acquire = 0;
        auto perf_since = SDL_GetTicksNS();
        while (!ed.quit()) {
            if (perf && SDL_GetTicksNS() - perf_since >= 1000000000ull) {
                std::fprintf(
                    stderr,
                    "perf: %d frames, %d wakes (tick %d, input %d, imgui %d), cpu %.2f ms/frame (worst %.2f)",
                    perf_frames,
                    perf_wakes,
                    perf_ticks,
                    perf_input,
                    perf_imgui,
                    perf_frames ? perf_ms / perf_frames : 0.0,
                    perf_worst);
                for (auto [type, n] : perf_events) {
                    std::fprintf(stderr, " ev%#x:%d", type, n);
                }
                if (perf_frames) {
                    std::fprintf(stderr,
                                 " | editor %.2f draw+imgui %.2f acquire %.2f prepare %.2f",
                                 perf_ed / perf_frames,
                                 perf_draw / perf_frames,
                                 perf_acquire / perf_frames,
                                 perf_prepare / perf_frames);
                }
                perf_ed = perf_draw = perf_acquire = perf_prepare = 0;
                std::fprintf(stderr, "\n");
                perf_frames = perf_wakes = perf_ticks = perf_input = perf_imgui = 0;
                perf_events.clear();
                perf_ms = perf_worst = 0;
                perf_since = SDL_GetTicksNS();
            }
            if (dirty) {
                const auto perf_start = SDL_GetTicksNS();
                int w, h;
                window.pixel_size(w, h);
                const auto& [dl, overlays] = ed.draw(w, h, static_cast<std::int64_t>(SDL_GetTicks()));
                const auto perf_editor = SDL_GetTicksNS();
                perf_ed += static_cast<double>(perf_editor - perf_start) / 1e6;
                imgui_frame();
                const auto perf_drawn = SDL_GetTicksNS();
                perf_draw += static_cast<double>(perf_drawn - perf_start) / 1e6;
                cursor_shown = ed.cursor_visible(theme, static_cast<std::int64_t>(SDL_GetTicks()));
                auto frame = vkc.begin_frame(w, h);
                const auto perf_acquired = SDL_GetTicksNS();
                perf_acquire += static_cast<double>(perf_acquired - perf_drawn) / 1e6;
                if (frame) {
                    renderer.complete_frame(frame->frame_index);
                    renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, dl);
                    renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, overlays, 1);
                    perf_prepare += static_cast<double>(SDL_GetTicksNS() - perf_acquired) / 1e6;
                    vkc.begin_rendering(*frame,
                                        vk::vulkan::clear_color(theme, vk::Token::desk, vkc.swap_format()));
                    renderer.draw(frame->cmd, frame->frame_index, frame->extent);
#ifdef KR_UI_SANDBOX_IMGUI
                    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), frame->cmd);
#endif
                    renderer.draw(frame->cmd, frame->frame_index, frame->extent, 1);
                    vkc.end_rendering(*frame);
                    app::Readback rb;
                    vkc.end_frame(*frame, opt.screenshot.empty() ? nullptr : &rb);
                    dirty = false;
                    const double spent = static_cast<double>(SDL_GetTicksNS() - perf_start) / 1e6;
                    ++perf_frames;
                    perf_ms += spent;
                    perf_worst = std::max(perf_worst, spent);
                    if (!opt.screenshot.empty()) {
                        if (!app::write_png(opt.screenshot, rb.width, rb.height, rb.rgba)) {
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
            std::int64_t deadline = ed.next_deadline(theme, now);
#ifdef KR_UI_SANDBOX_IMGUI
            if (imgui_frames > 0) { // ImGui takes queued keys one frame at a time
                --imgui_frames;
                deadline = now + 16;
            }
#endif
            const bool got = deadline < 0
                                 ? SDL_WaitEvent(&e)
                                 : SDL_WaitEventTimeout(
                                       &e, static_cast<Sint32>(std::max<std::int64_t>(0, deadline - now)));
            ++perf_wakes;
            if (!got) {
                const auto t = static_cast<std::int64_t>(SDL_GetTicks());
                dirty = ed.tick(t) || ed.cursor_visible(theme, t) != cursor_shown;
                perf_ticks += dirty;
#ifdef KR_UI_SANDBOX_IMGUI
                dirty = dirty || imgui_frames > 0;
#endif
                continue;
            }
            do {
                switch (e.type) {
                case SDL_EVENT_QUIT: // the window manager's close obeys unsaved changes
                    if (ed.request_quit().ok) {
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
                        scale = vk::sdl3::integer_scale(window.sdl());
                        ed.set_scale(scale);
                    }
#ifdef KR_UI_SANDBOX_IMGUI
                    ImGui_ImplSDL3_ProcessEvent(&e);
                    px_per_unit = SDL_GetWindowPixelDensity(window.sdl());
                    vk::imgui::apply_theme(theme, metrics, vkc.srgb_target(), px_per_unit);
#endif
                    dirty = true;
                    break;
                default:
                    const auto target = input.process_event(e, static_cast<std::int64_t>(SDL_GetTicks()));
                    if (target != vk::InputTarget::ignored) {
                        dirty = true;
                        ++perf_input;
                        ++perf_events[e.type];
#ifdef KR_UI_SANDBOX_IMGUI
                        if (target == vk::InputTarget::panel) {
                            ImGui_ImplSDL3_ProcessEvent(&e);
                        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
                            ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
                        }
                        imgui_frames = 3;
#endif
                    }
#ifdef KR_UI_SANDBOX_IMGUI
                    else if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) {
                        ImGui_ImplSDL3_ProcessEvent(&e);
                    }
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
