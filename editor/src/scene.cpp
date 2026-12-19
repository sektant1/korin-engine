#include "scene.h"

#include <functional>

namespace kr::editor {

Scene Scene::starter() {
    Scene s;
    const auto world = s.add(0, {.name = "World", .icon = ui::TreeIcon::World});
    s.add(world,
          {.name = "Camera", .icon = ui::TreeIcon::Camera, .position = {0, 2, -6}, .rotation = {15, 0, 0}});
    s.add(world, {.name = "Sun", .icon = ui::TreeIcon::Light, .rotation = {50, -30, 0}});
    s.add(world, {.name = "Ground", .icon = ui::TreeIcon::Mesh, .scale = {64, 1, 64}});
    return s;
}

std::uint64_t Scene::add(std::uint64_t parent, Entity e) {
    const auto id = m_next++;
    m_entities.emplace(id, std::move(e));
    if (auto* p = find(parent)) {
        p->children.push_back(id);
    } else {
        m_roots.push_back(id);
    }
    return id;
}

std::vector<ui::SceneNode> Scene::nodes() const {
    const std::function<ui::SceneNode(std::uint64_t)> node = [&](std::uint64_t id) {
        const Entity& e = m_entities.at(id);
        ui::SceneNode n{id, e.name, e.visible ? "" : "hidden", {}, e.icon};
        for (const auto child : e.children) {
            n.children.push_back(node(child));
        }
        return n;
    };
    std::vector<ui::SceneNode> out;
    for (const auto id : m_roots) {
        out.push_back(node(id));
    }
    return out;
}

Entity* Scene::find(std::uint64_t id) {
    const auto it = m_entities.find(id);
    return it == m_entities.end() ? nullptr : &it->second;
}

const Entity* Scene::find(std::uint64_t id) const {
    const auto it = m_entities.find(id);
    return it == m_entities.end() ? nullptr : &it->second;
}

} // namespace kr::editor
