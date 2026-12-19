// The smallest engine integration: one Editor::start call, then events and draw lists.
// No window, GPU, Lua, ImGui or Neovim: the engine renders frame.windows / overlays.
#include "korin/ui/editor.h"

#include <cstdio>
#include <filesystem>

int main() {
    using namespace kr::ui;
    std::uint64_t selected = 0;
    int builds = 0;
    std::filesystem::path opened;

    Editor editor;
    EditorConfig config;
    config.scene = {[] { return std::vector<SceneNode>{{1, "Player", {}, {}}}; },
                    [&] { return selected; },
                    [&](std::uint64_t id) { selected = id; }};
    config.layout.tabs = {"hierarchy", "explorer"};
    config.layout.initial = "hierarchy";
    config.layout.pages = {{"Cena", "game", {}}, {"Materiais", "game", {}}};
    config.root = std::filesystem::temp_directory_path();
    // Assets open through routes: the engine loads them; failures change nothing.
    config.resources = {{".material", "Materiais", [&](const std::filesystem::path& p) {
                             opened = p;
                             return CommandResult{};
                         }}};
    // One action: command, menu item and shortcut together. Lua (vk.action.configure)
    // can move them; nothing else may replace them.
    config.actions = {{.name = "BuildGame",
                       .label = "Build game",
                       .menu = "Build",
                       .keys = "<F5>",
                       .run = [&](const CommandArgs&) {
                           ++builds;
                           return CommandResult{};
                       }}};
    config.initialWorkspace = "Cena";
    // A late render target is fine: start reports it and stays on Editor.
    const auto started = editor.start(config);
    if (!started.ok) {
        std::printf("start failed: %s\n", started.message.c_str());
        return 1;
    }
    // An engine finder scope (<leader><leader>, then Tab; or :Find entities).
    if (!editor
             .registerFinder({"entities",
                              "Entities",
                              [] { return std::vector<FinderItem>{{"1", "Player"}}; },
                              [&](std::string_view) {
                                  selected = 1;
                                  return CommandResult{};
                              }})
             .ok) {
        return 2;
    }

    editor.setGameTexture(7, 1280, 720);
    if (!editor.commands().run("Hierarchy").ok) {
        return 3;
    }
    editor.draw(1280, 800, 0);
    editor.processEvent(KeyEvent{key::kEnter}, 1);
    if (selected != 1 || !editor.commands().run("GameView").ok) {
        return 4;
    }

    editor.processEvent(KeyEvent{key::f(5)}, 2);
    if (builds != 1) {
        return 5;
    }
    if (!editor.openResource("metal.material").ok || opened.filename() != "metal.material" ||
        editor.workspaceTab() != "Materiais") {
        return 6;
    }
    if (!editor.commands().run("Back").ok || editor.workspaceTab() != "Cena") {
        return 7;
    }

    const auto& frame = editor.draw(1280, 800, 3);
    for (const auto& cmd : frame.windows.cmds) {
        const auto* image = std::get_if<ImageCmd>(&cmd);
        if (image && image->texture == 7 && !image->rect.empty()) {
            std::printf("Player selected, viewport %dx%d\n", image->rect.w, image->rect.h);
            return 0;
        }
    }
    return 8;
}
