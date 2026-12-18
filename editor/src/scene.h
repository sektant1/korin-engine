// The editor's scene until the world exists (Phase 8, docs/building-path/phase-08-world-ecs.md):
// named entities with a transform, in a parent tree. It is what the hierarchy lists and
// the inspector edits; M2 replaces it with the ECS World behind the same adapter.
#pragma once

#include "korin/ui/hierarchy.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace kr::editor {

struct Entity {
    std::string name{};
    ui::TreeIcon icon = ui::TreeIcon::entity;
    bool visible = true;
    std::array<float, 3> position{};
    std::array<float, 3> rotation{}; // Euler, degrees
    std::array<float, 3> scale{1, 1, 1};
    std::vector<std::uint64_t> children{};
};

class Scene {
  public:
    // An empty level: a world root with a camera and a sun.
    static Scene starter();

    std::vector<ui::SceneNode> nodes() const;
    Entity* find(std::uint64_t id);
    const Entity* find(std::uint64_t id) const;

    std::uint64_t selected() const { return m_selected; }

    void select(std::uint64_t id) { m_selected = find(id) ? id : 0; }

    std::size_t size() const { return m_entities.size(); }

  private:
    std::uint64_t add(std::uint64_t parent, Entity e);
    std::map<std::uint64_t, Entity> m_entities;
    std::vector<std::uint64_t> m_roots;
    std::uint64_t m_next = 1;
    std::uint64_t m_selected = 0;
};

} // namespace kr::editor
