#pragma once

#include "korin/ui/font_atlas.h"
#include "korin/ui/game_view.h"
#include "korin/ui/hierarchy.h"
#include "korin/ui/workspace.h"

#include <array>

namespace kr::ui {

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
    std::vector<Action> actions; // registered before `setup`, so user settings can move them
    AssetCatalog catalog;
    std::string initialWorkspace, restorePath;
    std::function<CommandResult(Editor&)> setup;
    std::function<std::unique_ptr<TextBackend>(const Palette&)> text;
};

class Editor : public Workspace {
  public:
    explicit Editor(WorkspaceOptions options = {}, Theme theme = {}, int scale = 1);
    CommandResult start(const EditorConfig& config = {});
    void setGameTexture(TextureId texture, int width, int height);

    GameView& gameView() { return *m_game; }

    void setScene(SceneAdapter adapter);
    void sceneChanged();
    std::uint64_t selection() const;

    Hierarchy& hierarchy() { return *m_hierarchy; }

    void setInspector(BufferFactory factory, History local = {}, std::function<void(bool, bool)> reset = {});
    CommandResult setHistory(History host);

    InputTarget processEvent(const KeyEvent&, std::int64_t nowMs);
    InputTarget processEvent(const MouseEvent&, std::int64_t nowMs);
    InputTarget unmappedKeyTarget() const;
    void cancelPointerCapture();
    const EditorFrame& draw(int width, int height, std::int64_t nowMs);
    void setScale(int scale);

    FontAtlas& atlas() { return m_atlas; }

    const CellMetrics& metrics() const { return m_metrics; }

    const Theme& theme() const { return m_theme; }

  private:
    bool m_started = false;
    InputTarget destination() const;
    void syncSelection();
    Theme m_theme;
    FontAtlas m_atlas;
    CellMetrics m_metrics;
    EditorFrame m_frame;
    std::shared_ptr<GameView> m_game = std::make_shared<GameView>();
    std::shared_ptr<Hierarchy> m_hierarchy = std::make_shared<Hierarchy>();
    SceneAdapter m_scene;
    History m_host, m_local;
    std::function<void(bool, bool)> m_resetInspector;
    CommandResult replay(bool redo);
    std::array<std::optional<InputTarget>, 4> m_pressed{};
};

} // namespace kr::ui
