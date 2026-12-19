// The sandbox's editor: a kr::ui::Workspace with the embedded Neovim for text, the
// Lua config (init.lua) and a sample Build menu. Everything else (windows, keys,
// popups, the explorer) is the library's.
#pragma once

#include "korin/ui/editor.h"
#include "korin/ui/lua/runtime.h"
#include "korin/ui/neovim/session.h"
#include "korin/ui/workspace.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kr::ui::sandbox {

// A small stand-in for a game's scene: what the hierarchy lists and the inspector edits.
struct Entity {
    std::string name;
    std::array<float, 3> position{};
    bool visible = true;
    std::vector<std::uint64_t> children;
    TreeIcon icon = TreeIcon::Entity;
    int layer = 0;
    std::array<float, 4> tint{1, 1, 1, 1};
};

struct SampleScene {
    std::map<std::uint64_t, Entity> entities;
    std::vector<std::uint64_t> roots;
    std::uint64_t selected = 0;

    SampleScene();
    std::vector<SceneNode> nodes() const;
    Entity* find(std::uint64_t id);
};

class Editor : public kr::ui::Editor {
  public:
    // `settingsFile`: where :Settings saves and what loads before `config` (empty: none).
    explicit Editor(std::string config,
                    std::string file = {},
                    neovim::SessionOptions options = {},
                    std::filesystem::path settingsFile = {});
    ~Editor() override;

    // The sample scene (:Hierarchy lists it, the sandbox's :Inspector edits it).
    SampleScene& scene() { return m_scene; }

  private:
    SampleScene m_scene;
    std::string m_config;
    int m_fov = 90; // sample engine settings (:Settings > Game)
    bool m_vsync = true;
    std::unique_ptr<lua::Runtime> m_lua;
};

} // namespace kr::ui::sandbox
