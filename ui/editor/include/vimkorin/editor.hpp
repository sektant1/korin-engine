#pragma once

#include <vimkorin/font_atlas.hpp>
#include <vimkorin/game_view.hpp>
#include <vimkorin/hierarchy.hpp>
#include <vimkorin/workspace.hpp>

#include <array>

namespace vimkorin {

struct SceneAdapter {
    std::function<std::vector<SceneNode>()> nodes;
    std::function<std::uint64_t()> selected;
    std::function<void(std::uint64_t)> select;
};

struct EditorFrame {
    DrawList windows;
    DrawList overlays;
};

struct History {
    std::function<CommandResult()> undo, redo;
};

class Editor;
struct EditorConfig {
    SceneAdapter scene;
    WorkspaceLayout layout;
    std::map<std::string, BufferFactory> views, sidebar;
    History history;
    std::filesystem::path root;
    std::vector<ResourceRoute> resources;
    std::vector<Action> actions;  // registered before `setup`, so user settings can move them
    AssetCatalog catalog;
    std::string initial_workspace, restore_path;
    std::function<CommandResult(Editor&)> setup;
    std::function<std::unique_ptr<TextBackend>(const Palette&)> text;
};

class Editor : public Workspace {
public:
    explicit Editor(WorkspaceOptions options = {}, Theme theme = {}, int scale = 1);
    CommandResult start(const EditorConfig& config = {});
    void set_game_texture(TextureId texture, int width, int height);
    GameView& game_view() { return *game_; }
    void set_scene(SceneAdapter adapter);
    void scene_changed();
    std::uint64_t selection() const;
    Hierarchy& hierarchy() { return *hierarchy_; }
    void set_inspector(BufferFactory factory, History local = {},
                       std::function<void(bool, bool)> reset = {});
    CommandResult set_history(History host);

    InputTarget process_event(const KeyEvent&, std::int64_t now_ms);
    InputTarget process_event(const MouseEvent&, std::int64_t now_ms);
    InputTarget unmapped_key_target() const;
    void cancel_pointer_capture();
    const EditorFrame& draw(int width, int height, std::int64_t now_ms);
    void set_scale(int scale);
    FontAtlas& atlas() { return atlas_; }
    const CellMetrics& metrics() const { return metrics_; }
    const Theme& theme() const { return theme_; }

private:
    bool started_ = false;
    InputTarget destination() const;
    void sync_selection();
    Theme theme_;
    FontAtlas atlas_;
    CellMetrics metrics_;
    EditorFrame frame_;
    std::shared_ptr<GameView> game_ = std::make_shared<GameView>();
    std::shared_ptr<Hierarchy> hierarchy_ = std::make_shared<Hierarchy>();
    SceneAdapter scene_;
    History host_, local_;
    std::function<void(bool, bool)> reset_inspector_;
    CommandResult replay(bool redo);
    std::array<std::optional<InputTarget>, 4> pressed_{};
};

}
