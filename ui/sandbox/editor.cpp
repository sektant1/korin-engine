#include "editor.h"

#include "korin/ui/showcase.h"

#include <filesystem>
#include <functional>

namespace kr::ui::sandbox {

namespace {

WorkspaceOptions sandboxOptions() {
    WorkspaceOptions o;
#ifdef NDEBUG
    o.tagline = "sandbox / vulkan / release";
#else
    o.tagline = "sandbox / vulkan / debug";
#endif
    return o;
}

} // namespace

SampleScene::SampleScene() {
    entities = {
        {1, {"World", {0, 0, 0}, true, {2, 5, 6}, TreeIcon::World}},
        {2, {"Player", {0, 1, 0}, true, {3, 4}, TreeIcon::Entity}},
        {3, {"Camera", {0, 1.6f, -4}, true, {}, TreeIcon::Camera}},
        {4, {"Weapon", {0.3f, 1.2f, 0.5f}, true, {}, TreeIcon::Weapon}},
        {5, {"Sun", {0, 50, 0}, true, {}, TreeIcon::Light}},
        {6, {"Floor", {0, 0, 0}, true, {}, TreeIcon::Mesh}},
        {7, {"HUD", {0, 0, 0}, false, {}, TreeIcon::Ui}},
    };
    roots = {1, 7};
}

std::vector<SceneNode> SampleScene::nodes() const {
    const std::function<SceneNode(std::uint64_t)> node = [&](std::uint64_t id) {
        const Entity& e = entities.at(id);
        SceneNode n{id, e.name, e.visible ? "" : "hidden", {}, e.icon};
        for (const auto child : e.children) {
            n.children.push_back(node(child));
        }
        return n;
    };
    std::vector<SceneNode> out;
    for (const auto id : roots) {
        out.push_back(node(id));
    }
    return out;
}

Entity* SampleScene::find(std::uint64_t id) {
    const auto it = entities.find(id);
    return it == entities.end() ? nullptr : &it->second;
}

Editor::Editor(std::string config,
               std::string file,
               neovim::SessionOptions options,
               std::filesystem::path settingsFile)
    : kr::ui::Editor(sandboxOptions()), m_config(std::move(config)) {
    settings().file = std::move(settingsFile);
    commands().add("Showcase",
                   [this](const CommandArgs&) { return open(std::make_shared<ShowcaseBuffer>()); },
                   {.help = "every component, like the ImGui demo"});
    // Saved layouts make these again.
    registerBuffer("showcase", [](std::string_view) { return std::make_shared<ShowcaseBuffer>(); });
    auto& bar = menuBar();
    bar.add("Showcase", {.label = "Components", .command = "Showcase"});
    bar.add("Scene", {.label = "Hierarchy", .command = "Hierarchy"});
    bar.add("Scene", {.label = "Inspector", .command = "Inspector"});
    bar.add("Scene", {.label = "Game view", .command = "GameView"});
    bar.addSeparator("Scene");
    bar.add("Scene", {.label = "Save layout", .command = "SaveLayout"});
    bar.add("Scene", {.label = "Load layout", .command = "LoadLayout"});
    // Engine settings, as a game would add its own: :Settings shows them under Game.
    settings().add({.path = "Game.fov",
                    .label = "field of view",
                    .help = "camera angle, degrees",
                    .value = 90,
                    .range = std::pair{60, 120},
                    .apply = [this](const SettingValue& v) {
                        m_fov = std::get<int>(v);
                        return CommandResult{};
                    }});
    settings().add({.path = "Game.vsync",
                    .label = "vertical sync",
                    .help = "wait for the display",
                    .value = true,
                    .restart = true,
                    .apply = [this](const SettingValue& v) {
                        m_vsync = std::get<bool>(v);
                        return CommandResult{};
                    }});

    setConfigLoader([this] {
        m_lua.reset(); // its mappings, commands and menu entries go with it
        m_lua = std::make_unique<lua::Runtime>(*this);
#ifdef KR_UI_SANDBOX_IMGUI
        m_lua->run("vk.g.inspector = true");
#endif
        // settings.lua (written by :Settings) first, then init.lua, as one batch
        return m_lua->loadConfigs(
            {settings().file.empty() ? std::string() : settings().file.string(), m_config});
    });

    EditorConfig cfg;
    cfg.scene = {[this] { return m_scene.nodes(); },
                 [this] { return m_scene.selected; },
                 [this](std::uint64_t id) { m_scene.selected = id; }};
    // Sample host actions, as a game engine would add its own: init.lua can move them.
    cfg.actions = {
        {.name = "BuildGame",
         .label = "Build game",
         .menu = "Build",
         .keys = "<leader>b",
         .help = "build the game (sample)",
         .run =
             [](const CommandArgs& a) {
                 return CommandResult{true,
                                      std::string("ok build started") + (a.bang ? " (clean)" : "") +
                                          " (sandbox has no game)"};
             }},
        {.name = "DebugStart",
         .label = "Start debugger",
         .menu = "Build",
         .keys = "<leader>d",
         .help = "start debugger (sample)",
         .run =
             [](const CommandArgs&) {
                 return CommandResult{false, "E9001: DebugStart: sandbox has no debugger"};
             }},
    };
    // A broken init.lua is reported and the C++ defaults stay.
    cfg.setup = [this](kr::ui::Editor&) {
        if (const auto r = reloadConfig(); !r.ok) {
            input().echo("error: init.lua: " + r.message, false);
        }
        return CommandResult{};
    };
    cfg.text = [this, options](const Palette& palette) -> std::unique_ptr<TextBackend> {
        auto o = options;
        o.palette = palette;
        try {
            return std::make_unique<neovim::Session>(std::move(o));
        } catch (const std::exception& e) {
            input().echo(e.what(), false);
            return nullptr;
        }
    };
    if (const auto r = start(cfg); !r.ok || !r.message.empty()) {
        input().echo(r.message, r.ok);
    }
    bar.add("Build", {.label = "Clean build", .command = "BuildGame!", .keys = "<leader>B"});
    if (!file.empty() && currentText()) {
        const auto result = currentText()->edit(file);
        if (!result.ok || !result.message.empty()) {
            input().echo(result.message, result.ok);
        }
    }
}

// The Lua runtime holds the Workspace's input and menu bar: it goes first.
Editor::~Editor() {
    setConfigLoader({});
    m_lua.reset();
}

} // namespace kr::ui::sandbox
