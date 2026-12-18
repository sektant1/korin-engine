// korin_editor: the engine's editor shell (Phase 9 M1, docs/building-path/phase-09-editor-shell.md).
// The UI is kr::ui::Editor (ui/, docs/13-editor-tools.md "Editor UI"): hierarchy at the
// left, the game view in the middle, the inspector at the right, with the ui's keys,
// command line, finder and console. SDL3 window + Vulkan swapchain from korin::ui_app.
//
//   korin_editor [--size WxH] [--scale N] [--keys KEYS] [--screenshot out.png]
//
// KEYS is vim notation replayed before the first frame (":Inspector<CR>");
// --screenshot renders one frame, writes it and exits.
//
// Until the renderer exists (Phase 5) the game view shows a CPU-drawn ground grid, and
// until the world exists (Phase 8) the scene is editor/src/scene.h.
#include "korin/core/build_config.h"
#include "korin/engine/version.h"
#include "korin/ui/app/image_io.h"
#include "korin/ui/app/texture.h"
#include "korin/ui/app/vk_context.h"
#include "korin/ui/app/window.h"
#include "korin/ui/editor.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/sdl3/input_router.h"
#include "korin/ui/sdl3/platform.h"
#include "korin/ui/vulkan/renderer.h"

#include <SDL3/SDL.h>

#include "scene.h"

#ifdef KR_EDITOR_IMGUI
#include "korin/ui/imgui/fields.h"
#include "korin/ui/imgui/inspector.h"
#include "korin/ui/imgui/vulkan_host.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace ui = kr::ui;
namespace app = kr::ui::app;

namespace {

struct Options {
    int scale = 0; // 0: from the display
    int width = 1440;
    int height = 860;
    std::string keys;
    std::string screenshot;
};

Options parseOptions(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--size" && more) {
            std::sscanf(argv[++i], "%dx%d", &o.width, &o.height);
        } else if (a == "--scale" && more) {
            o.scale = std::atoi(argv[++i]);
        } else if (a == "--keys" && more) {
            o.keys = argv[++i];
        } else if (a == "--screenshot" && more) {
            o.screenshot = argv[++i];
        } else {
            std::fprintf(stderr, "korin_editor: unknown argument %s\n", a.c_str());
        }
    }
    return o;
}

// The viewport until the renderer exists: a ground grid in perspective under a sky.
constexpr int kViewW = 640;
constexpr int kViewH = 360;

std::vector<std::uint8_t> groundGrid(int w, int h) {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    const float horizon = static_cast<float>(h) * 0.42f;
    const float focal = static_cast<float>(h) * 0.9f;
    constexpr float kEye = 2.0f; // camera height, m
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto* p = &pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                               static_cast<std::size_t>(x)) *
                              4];
            const float fy = static_cast<float>(y) + 0.5f;
            if (fy < horizon) { // sky: dark at the top, lighter at the horizon
                const float t = fy / horizon;
                p[0] = static_cast<std::uint8_t>(22 + 30 * t);
                p[1] = static_cast<std::uint8_t>(28 + 40 * t);
                p[2] = static_cast<std::uint8_t>(40 + 60 * t);
            } else { // ground: 1 m lines, a brighter line each 8 m, fading with distance
                const float depth = kEye * focal / (fy - horizon);
                const float wx =
                    (static_cast<float>(x) + 0.5f - static_cast<float>(w) * 0.5f) * depth / focal;
                // Metres one pixel covers: across (x) and along (depth, much more near the
                // horizon). A line is about a pixel wide and fades out before it is thinner
                // than the pixel grid, so the distance stays flat instead of turning to moire.
                const float acrossPx = depth / focal;
                const float alongPx = depth * depth / (kEye * focal);
                auto line = [](float v, float step, float px) {
                    const float d = std::fabs(v / step - std::round(v / step)) * step;
                    const float fade = std::clamp(1.5f - px * 6.0f / step, 0.0f, 1.0f);
                    return d < px * 0.75f ? fade : 0.0f;
                };
                const float major = std::max(line(wx, 8, acrossPx), line(depth, 8, alongPx));
                const float minor = std::max(line(wx, 1, acrossPx), line(depth, 1, alongPx));
                const float fog = std::clamp(1.0f - depth / 48.0f, 0.0f, 1.0f); // the far grid fades out
                const float c = 30 + fog * std::max(70 * major, 30 * minor);
                p[0] = p[1] = p[2] = static_cast<std::uint8_t>(c);
            }
            p[3] = 255;
        }
    }
    return pixels;
}

#ifdef KR_EDITOR_IMGUI
void attachInspector(ui::Editor& ed, kr::editor::Scene& scene) {
    using kr::editor::Entity;
    auto fields = std::make_shared<ui::imgui::Fields<Entity>>();
    fields->get = [&scene](std::uint64_t id) -> std::optional<Entity> {
        const auto* e = scene.find(id);
        return e ? std::optional<Entity>(*e) : std::nullopt;
    };
    fields->commit = [&ed, &scene](std::uint64_t id, const Entity& next) -> ui::CommandResult {
        auto* e = scene.find(id);
        if (!e) {
            return {false, "Entity no longer exists"};
        }
        if (next.name.empty()) {
            return {false, "Name cannot be empty"};
        }
        const bool tree = e->name != next.name || e->visible != next.visible;
        *e = next;
        if (tree) {
            ed.scene_changed();
        }
        return {true, "Changes applied"};
    };
    fields->title = [](const Entity& e) { return e.name; };
    fields->bind("Entity.name", &Entity::name);
    fields->bind("Entity.visible", &Entity::visible);
    fields->bind("Transform.position", &Entity::position, {.unit = "m", .step = 0.1f});
    fields->bind("Transform.rotation", &Entity::rotation, {.unit = "deg", .step = 1.0f});
    fields->bind("Transform.scale", &Entity::scale, {.step = 0.1f});
    ui::imgui::attach_inspector(
        ed,
        [fields](std::uint64_t id) { return fields->describe(id); },
        [fields](std::uint64_t id, const ui::imgui::Changes& c) { return fields->apply(id, c); });
}
#endif

std::int64_t nowMs() {
    return static_cast<std::int64_t>(SDL_GetTicks());
}

int run(const Options& opt) {
    app::Window window({"Korin editor", opt.width, opt.height});
    app::VkContextDesc vdesc;
#ifndef NDEBUG
    vdesc.validation = true;
#endif
    app::VkContext vkc(window.sdl(), vdesc);
    // Destroyed after the renderer, which waits for the GPU.
    const auto viewPixels = groundGrid(kViewW, kViewH);
    app::Texture viewImage(vkc, kViewW, kViewH, viewPixels);

    ui::WorkspaceOptions wopt;
    wopt.tagline =
        std::string("editor / ") + kr::buildConfigName(kr::kBuildConfig) + " / " + kr::engineVersionString();
    ui::Editor ed(wopt);
    int scale = opt.scale > 0 ? opt.scale : ui::sdl3::integer_scale(window.sdl());
    ed.set_scale(scale);
    const auto& theme = ed.theme();
    const auto& metrics = ed.metrics();
    ui::vulkan::Renderer renderer(
        {vkc.physical_device(), vkc.device(), vkc.swap_format(), app::VkContext::kFramesInFlight},
        ed.atlas());
    auto viewport = renderer.register_texture(viewImage.view(), viewImage.sampler());
    ed.set_game_texture(viewport.id(), kViewW, kViewH);

    auto scene = kr::editor::Scene::starter();
    ui::EditorConfig cfg;
    cfg.scene = {[&scene] { return scene.nodes(); },
                 [&scene] { return scene.selected(); },
                 [&scene](std::uint64_t id) { scene.select(id); }};
    cfg.layout.tabs = {"hierarchy", "explorer"};
    cfg.layout.initial = "hierarchy";
#ifdef KR_EDITOR_IMGUI
    attachInspector(ed, scene);
    cfg.layout.pages = {{"Scene", "game", "inspector"}};
#else
    cfg.layout.pages = {{"Scene", "game", {}}};
#endif
    cfg.initial_workspace = "Scene";
    if (const auto r = ed.start(cfg); !r.ok) {
        std::fprintf(stderr, "error: editor: %s\n", r.message.c_str());
        return 2;
    }
    ed.input().echo(
        "viewport: ground grid until the renderer (Phase 5) · <Space><Space> find · :help · :q quit");

    ui::sdl3::InputRouter input(ed, window.sdl());
    ed.set_clipboard(ui::sdl3::clipboard());

#ifdef KR_EDITOR_IMGUI
    ui::imgui::VulkanHost imgui(window, vkc);
    imgui.apply_theme(theme, metrics);
    auto imguiFrame = [&] { imgui.frame(); };
#else
    auto imguiFrame = [] {};
#endif

    auto layoutOnce = [&] {
        int w = 0;
        int h = 0;
        window.pixel_size(w, h);
        ed.draw(w, h, nowMs());
        imguiFrame();
    };
    layoutOnce(); // replayed keys see real geometry
    for (const auto& k : ui::parse_keys(opt.keys)) {
        ed.process_event(k, nowMs());
        layoutOnce();
    }

    bool dirty = true;
    bool cursorShown = true;
    while (!ed.quit()) {
        if (dirty) {
            int w = 0;
            int h = 0;
            window.pixel_size(w, h);
            const auto& [windows, overlays] = ed.draw(w, h, nowMs());
            imguiFrame();
            cursorShown = ed.cursor_visible(theme, nowMs());
            auto frame = vkc.begin_frame(w, h);
            if (!frame) {
                SDL_Delay(16); // minimized or swapchain out of date
                continue;
            }
            renderer.complete_frame(frame->frame_index);
            renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, windows);
            renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, overlays, 1);
            vkc.begin_rendering(*frame, ui::vulkan::clear_color(theme, ui::Token::desk, vkc.swap_format()));
            renderer.draw(frame->cmd, frame->frame_index, frame->extent);
#ifdef KR_EDITOR_IMGUI
            imgui.render(frame->cmd);
#endif
            renderer.draw(frame->cmd, frame->frame_index, frame->extent, 1);
            vkc.end_rendering(*frame);
            app::Readback rb;
            vkc.end_frame(*frame, opt.screenshot.empty() ? nullptr : &rb);
            dirty = false;
            if (!opt.screenshot.empty()) {
                if (!app::write_png(opt.screenshot, rb.width, rb.height, rb.rgba)) {
                    std::fprintf(stderr, "error: cannot write %s\n", opt.screenshot.c_str());
                    return 1;
                }
                std::printf("wrote %s (%dx%d, %dx)\n", opt.screenshot.c_str(), rb.width, rb.height, scale);
                return 0;
            }
        }

        // Still UI: sleep until an event or the editor's next deadline.
        SDL_Event e;
        const auto now = nowMs();
        auto deadline = ed.next_deadline(theme, now);
#ifdef KR_EDITOR_IMGUI
        const bool imguiSettling = imgui.settling();
        if (imguiSettling) {
            deadline = now + 16;
        }
#else
        const bool imguiSettling = false;
#endif
        const bool got =
            deadline < 0
                ? SDL_WaitEvent(&e)
                : SDL_WaitEventTimeout(&e, static_cast<Sint32>(std::max<std::int64_t>(0, deadline - now)));
        if (!got) {
            const auto t = nowMs();
            dirty = ed.tick(t) || ed.cursor_visible(theme, t) != cursorShown || imguiSettling;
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
                    scale = ui::sdl3::integer_scale(window.sdl());
                    ed.set_scale(scale);
                }
#ifdef KR_EDITOR_IMGUI
                imgui.event(e, false, false);
                imgui.apply_theme(theme, metrics);
#endif
                dirty = true;
                break;
            default: {
                const auto target = input.process_event(e, nowMs());
                dirty = dirty || target != ui::InputTarget::ignored;
#ifdef KR_EDITOR_IMGUI
                imgui.event(e, target != ui::InputTarget::ignored, target == ui::InputTarget::panel);
#endif
            }
            }
        } while (SDL_PollEvent(&e));
    }
    return 0;
}

} // namespace

// Engine code: no exceptions (docs/01-coding-rules.md). korin::ui_app throws when the window
// or the GPU cannot start; that ends the process with its message (std::terminate).
int main(int argc, char** argv) {
    return run(parseOptions(argc, argv));
}
