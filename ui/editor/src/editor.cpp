#include "korin/ui/editor.h"

#include <algorithm>

namespace kr::ui {

Editor::Editor(WorkspaceOptions options, Theme theme, int scale)
    : Workspace(std::move(options)), m_theme(std::move(theme)),
      m_metrics(measureCellMetrics(m_atlas, m_theme, std::max(1, scale))) {
    registerWorkspaceTab("GameView", "game", "inspector");
    commands().add("Undo", [this](const CommandArgs&) { return replay(false); }, {.help = "undo scene edit"});
    commands().add("Redo", [this](const CommandArgs&) { return replay(true); }, {.help = "redo scene edit"});
    registerBuffer("game", [this](std::string_view) -> std::shared_ptr<Buffer> {
        return m_game->ready() ? m_game : nullptr;
    });
    commands().add("Editor",
                   [this](const CommandArgs&) { return showWorkspaceTab("Editor"); },
                   {.help = "return to the editor workspace"});
    commands().add("GameView",
                   [this](const CommandArgs&) {
                       if (!m_game->ready()) {
                           return CommandResult{false, "GameView: no render target"};
                       }
                       return showView("game");
                   },
                   {.help = "show the game render target"});
}

CommandResult Editor::start(const EditorConfig& config) {
    if (m_started) {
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
    if (auto r = setHistory(config.history); !r.ok) {
        return r;
    }
    for (const auto& a : config.actions) {
        if (auto r = registerAction(a); !r.ok) {
            return r;
        }
    }
    for (const auto& [name, make] : config.views) {
        registerBuffer(name, make);
    }
    for (const auto& [name, make] : config.sidebar) {
        registerSidebarTab(name, make);
    }
    if (config.scene.nodes) {
        setScene(config.scene);
    }
    // User settings (a Lua init.lua) run here: they see the actions and factories, and a
    // layout they declare replaces config.layout.
    if (config.setup) {
        if (auto r = config.setup(*this); !r.ok) {
            return r;
        }
    }
    m_theme.palette = palette(m_theme.palette);
    lockPalette();
    if (config.text) {
        attachText(config.text(m_theme.palette));
    }
    if (config.layout != WorkspaceLayout{} && !layoutDeclared()) {
        if (auto r = configureLayout(config.layout); !r.ok) {
            return r;
        }
    }
    if (auto r = configureNavigation(config.root, config.resources, config.catalog); !r.ok) {
        return r;
    }
    m_started = true;
    if (!config.restorePath.empty()) {
        auto r = commands().run("LoadLayout " + config.restorePath);
        if (r.ok) {
            return r;
        }
        return {true, r.message};
    }
    if (!config.initialWorkspace.empty()) {
        auto r = showWorkspaceTab(config.initialWorkspace);
        if (!r.ok) {
            return {true, r.message};
        }
    }
    return {};
}

void Editor::setGameTexture(TextureId texture, int width, int height) {
    m_game->setTexture(texture, width, height);
}

void Editor::setScene(SceneAdapter adapter) {
    if (m_resetInspector) {
        m_resetInspector(!m_host.undo, true);
    }
    m_scene = std::move(adapter);
    m_hierarchy->onSelect = [this](std::uint64_t id) {
        if (m_scene.select) {
            m_scene.select(id);
        }
        syncSelection();
    };
    registerSidebarTab("hierarchy", [tree = m_hierarchy](std::string_view) { return tree; });
    commands().add("Hierarchy",
                   [this](const CommandArgs&) { return showSidebarTab("hierarchy"); },
                   {.help = "show the scene hierarchy"});
    sceneChanged();
}

std::uint64_t Editor::selection() const {
    return m_scene.selected ? m_scene.selected() : m_hierarchy->active();
}

void Editor::syncSelection() {
    const auto id = selection();
    if (m_hierarchy->active() != id) {
        m_hierarchy->setActive(id);
    }
}

void Editor::sceneChanged() {
    const auto id = selection();
    m_hierarchy->setScene(m_scene.nodes ? m_scene.nodes() : std::vector<SceneNode>{});
    m_hierarchy->setActive(id);
    if (id && !m_hierarchy->active() && m_scene.select) {
        m_scene.select(0);
    }
}

CommandResult Editor::setHistory(History host) {
    if (bool(host.undo) != bool(host.redo)) {
        return {false, "Provide both undo and redo"};
    }
    m_host = std::move(host);
    if (m_resetInspector) {
        m_resetInspector(!m_host.undo, false);
    }
    return {};
}

CommandResult Editor::replay(bool redo) {
    auto& provider = m_host.undo ? m_host : m_local;
    auto action = redo ? provider.redo : provider.undo;
    if (!action) {
        return {false, "No scene history"};
    }
    auto result = action();
    if (result.ok && m_host.undo) {
        sceneChanged();
    }
    return result;
}

void Editor::setInspector(BufferFactory factory, History local, std::function<void(bool, bool)> reset) {
    if (factory) {
        replacePanels("inspector", factory);
    }
    m_local = std::move(local);
    m_resetInspector = std::move(reset);
    if (m_resetInspector) {
        m_resetInspector(!m_host.undo, true);
    }
    registerBuffer("inspector", std::move(factory));
    commands().add("Inspector",
                   [this](const CommandArgs&) { return showView("inspector"); },
                   {.help = "inspect the selected entity"});
}

void Editor::setScale(int scale) {
    scale = std::max(1, scale);
    if (scale == m_metrics.scale) {
        return;
    }
    m_atlas.reset();
    m_metrics = measureCellMetrics(m_atlas, m_theme, scale);
}

const EditorFrame& Editor::draw(int width, int height, std::int64_t now) {
    tick(now);
    syncSelection();
    m_game->m_image = {};
    m_frame.windows.clear();
    m_frame.overlays.clear();
    Canvas windows(m_theme, m_metrics, m_frame.windows), overlays(m_theme, m_metrics, m_frame.overlays);
    frame(windows, overlays, width, height);
    return m_frame;
}

InputTarget Editor::destination() const {
    auto* b = buffer(focusedWindow());
    return b ? b->inputTarget() : InputTarget::Host;
}

InputTarget Editor::processEvent(const KeyEvent& event, std::int64_t now) {
    return key(event, now) ? InputTarget::Editor : destination();
}

InputTarget Editor::unmappedKeyTarget() const {
    return acceptsUnmappedKeys() ? destination() : InputTarget::Ignored;
}

InputTarget Editor::processEvent(const MouseEvent& event, std::int64_t now) {
    auto& owner = m_pressed[static_cast<std::size_t>(event.button)];
    if (event.kind == MouseEvent::Kind::Up && owner) {
        const auto target = *owner;
        owner.reset();
        if (target == InputTarget::Editor) {
            mouse(event, now);
        }
        return target;
    }
    if (event.kind == MouseEvent::Kind::Move && !finderOpen()) {
        for (const auto& button : m_pressed) {
            if (button && *button != InputTarget::Editor) {
                return *button;
            }
        }
    }
    const bool took = mouse(event, now);
    // Pointer motion the UI took without any visible change: nothing to redraw.
    if (took && event.kind == MouseEvent::Kind::Move && !mouseChanged()) {
        return InputTarget::Ignored;
    }
    auto target = took ? InputTarget::Editor : destination();
    if (target == InputTarget::Game && !m_game->toTexture(event.x, event.y)) {
        target = InputTarget::Editor;
    }
    if (event.kind == MouseEvent::Kind::Down && event.button != MouseButton::None) {
        owner = target;
    }
    return target;
}

void Editor::cancelPointerCapture() {
    m_pressed = {};
    cancelDrag();
}

} // namespace kr::ui
