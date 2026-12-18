#include "korin/ui/editor.h"

#include <algorithm>

namespace kr::ui {

Editor::Editor(WorkspaceOptions options, Theme theme, int scale)
    : Workspace(std::move(options)), theme_(std::move(theme)),
      metrics_(measure_cell_metrics(atlas_, theme_, std::max(1, scale))) {
    register_workspace_tab("GameView", "game", "inspector");
    commands().add("Undo", [this](const CommandArgs&) { return replay(false); }, {.help = "undo scene edit"});
    commands().add("Redo", [this](const CommandArgs&) { return replay(true); }, {.help = "redo scene edit"});
    register_buffer("game", [this](std::string_view) -> std::shared_ptr<Buffer> {
        return game_->ready() ? game_ : nullptr;
    });
    commands().add("Editor",
                   [this](const CommandArgs&) { return show_workspace_tab("Editor"); },
                   {.help = "return to the editor workspace"});
    commands().add("GameView",
                   [this](const CommandArgs&) {
                       if (!game_->ready()) {
                           return CommandResult{false, "GameView: no render target"};
                       }
                       return show_view("game");
                   },
                   {.help = "show the game render target"});
}

CommandResult Editor::start(const EditorConfig& config) {
    if (started_) {
        return {false, "Editor already started"};
    }
    for (const auto* group : {&config.views, &config.sidebar}) {
        for (const auto& [name, make] : *group) {
            if (!make || name.empty() || name == "explorer" || name == "game" ||
                (config.views.contains(name) && config.sidebar.contains(name))) {
                return {false, "Invalid view: " + name};
            }
        }
    }
    for (const auto& a : config.actions) {
        if (!a.run || std::count_if(config.actions.begin(), config.actions.end(), [&](const Action& b) {
                          return b.name == a.name;
                      }) != 1) {
            return {false, "Invalid action: " + a.name};
        }
    }
    if (auto r = set_history(config.history); !r.ok) {
        return r;
    }
    for (const auto& a : config.actions) {
        if (auto r = register_action(a); !r.ok) {
            return r;
        }
    }
    for (const auto& [name, make] : config.views) {
        register_buffer(name, make);
    }
    for (const auto& [name, make] : config.sidebar) {
        register_sidebar_tab(name, make);
    }
    if (config.scene.nodes) {
        set_scene(config.scene);
    }
    // User settings (a Lua init.lua) run here: they see the actions and factories, and a
    // layout they declare replaces config.layout.
    if (config.setup) {
        if (auto r = config.setup(*this); !r.ok) {
            return r;
        }
    }
    theme_.palette = palette(theme_.palette);
    lock_palette();
    if (config.text) {
        attach_text(config.text(theme_.palette));
    }
    if (config.layout != WorkspaceLayout{} && !layout_declared()) {
        if (auto r = configure_layout(config.layout); !r.ok) {
            return r;
        }
    }
    if (auto r = configure_navigation(config.root, config.resources, config.catalog); !r.ok) {
        return r;
    }
    started_ = true;
    if (!config.restore_path.empty()) {
        auto r = commands().run("LoadLayout " + config.restore_path);
        if (r.ok) {
            return r;
        }
        return {true, r.message};
    }
    if (!config.initial_workspace.empty()) {
        auto r = show_workspace_tab(config.initial_workspace);
        if (!r.ok) {
            return {true, r.message};
        }
    }
    return {};
}

void Editor::set_game_texture(TextureId texture, int width, int height) {
    game_->set_texture(texture, width, height);
}

void Editor::set_scene(SceneAdapter adapter) {
    if (reset_inspector_) {
        reset_inspector_(!host_.undo, true);
    }
    scene_ = std::move(adapter);
    hierarchy_->on_select = [this](std::uint64_t id) {
        if (scene_.select) {
            scene_.select(id);
        }
        sync_selection();
    };
    register_sidebar_tab("hierarchy", [tree = hierarchy_](std::string_view) { return tree; });
    commands().add("Hierarchy",
                   [this](const CommandArgs&) { return show_sidebar_tab("hierarchy"); },
                   {.help = "show the scene hierarchy"});
    scene_changed();
}

std::uint64_t Editor::selection() const {
    return scene_.selected ? scene_.selected() : hierarchy_->active();
}

void Editor::sync_selection() {
    const auto id = selection();
    if (hierarchy_->active() != id) {
        hierarchy_->set_active(id);
    }
}

void Editor::scene_changed() {
    const auto id = selection();
    hierarchy_->set_scene(scene_.nodes ? scene_.nodes() : std::vector<SceneNode>{});
    hierarchy_->set_active(id);
    if (id && !hierarchy_->active() && scene_.select) {
        scene_.select(0);
    }
}

CommandResult Editor::set_history(History host) {
    if (bool(host.undo) != bool(host.redo)) {
        return {false, "Provide both undo and redo"};
    }
    host_ = std::move(host);
    if (reset_inspector_) {
        reset_inspector_(!host_.undo, false);
    }
    return {};
}

CommandResult Editor::replay(bool redo) {
    auto& provider = host_.undo ? host_ : local_;
    auto action = redo ? provider.redo : provider.undo;
    if (!action) {
        return {false, "No scene history"};
    }
    auto result = action();
    if (result.ok && host_.undo) {
        scene_changed();
    }
    return result;
}

void Editor::set_inspector(BufferFactory factory, History local, std::function<void(bool, bool)> reset) {
    if (factory) {
        replace_panels("inspector", factory);
    }
    local_ = std::move(local);
    reset_inspector_ = std::move(reset);
    if (reset_inspector_) {
        reset_inspector_(!host_.undo, true);
    }
    register_buffer("inspector", std::move(factory));
    commands().add("Inspector",
                   [this](const CommandArgs&) { return show_view("inspector"); },
                   {.help = "inspect the selected entity"});
}

void Editor::set_scale(int scale) {
    scale = std::max(1, scale);
    if (scale == metrics_.scale) {
        return;
    }
    atlas_.reset();
    metrics_ = measure_cell_metrics(atlas_, theme_, scale);
}

const EditorFrame& Editor::draw(int width, int height, std::int64_t now) {
    tick(now);
    sync_selection();
    game_->image_ = {};
    frame_.windows.clear();
    frame_.overlays.clear();
    Canvas windows(theme_, metrics_, frame_.windows), overlays(theme_, metrics_, frame_.overlays);
    frame(windows, overlays, width, height);
    return frame_;
}

InputTarget Editor::destination() const {
    auto* b = buffer(focused_window());
    return b ? b->input_target() : InputTarget::host;
}

InputTarget Editor::process_event(const KeyEvent& event, std::int64_t now) {
    return key(event, now) ? InputTarget::editor : destination();
}

InputTarget Editor::unmapped_key_target() const {
    return accepts_unmapped_keys() ? destination() : InputTarget::ignored;
}

InputTarget Editor::process_event(const MouseEvent& event, std::int64_t now) {
    auto& owner = pressed_[static_cast<std::size_t>(event.button)];
    if (event.kind == MouseEvent::Kind::up && owner) {
        const auto target = *owner;
        owner.reset();
        if (target == InputTarget::editor) {
            mouse(event, now);
        }
        return target;
    }
    if (event.kind == MouseEvent::Kind::move && !finder_open()) {
        for (const auto& button : pressed_) {
            if (button && *button != InputTarget::editor) {
                return *button;
            }
        }
    }
    const bool took = mouse(event, now);
    // Pointer motion the UI took without any visible change: nothing to redraw.
    if (took && event.kind == MouseEvent::Kind::move && !mouse_changed()) {
        return InputTarget::ignored;
    }
    auto target = took ? InputTarget::editor : destination();
    if (target == InputTarget::game && !game_->to_texture(event.x, event.y)) {
        target = InputTarget::editor;
    }
    if (event.kind == MouseEvent::Kind::down && event.button != MouseButton::none) {
        owner = target;
    }
    return target;
}

void Editor::cancel_pointer_capture() {
    pressed_ = {};
    cancel_drag();
}

} // namespace kr::ui
