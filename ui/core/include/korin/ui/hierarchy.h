// Hierarchy: the scene tree as a window's content (CLAUDE.md, architecture 1), drawn by
// the TreeView widget. The host gives the scene as nodes with stable ids, again whenever
// it changes; open nodes, the cursor and the active node follow their ids.
//
//   auto h = std::make_shared<kr::ui::Hierarchy>();
//   h->onSelect = [&](std::uint64_t id) { engine.select(id); inspector.show(id); };
//   h->setScene(engine.scene_nodes());       // on every scene change
//   ws.open(h);
//
// Keys are TreeView's (j/k, gg/G, l/h, za, zM/zR, /, n/N) except <CR>: it selects the
// node under the cursor, parents included, and marks it `>`. Nodes with children are
// shown open the first time they appear.
#pragma once

#include "korin/ui/buffer.h"
#include "korin/ui/tree_view.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace kr::ui {

struct SceneNode {
    std::uint64_t id = 0;
    std::string name;
    std::string meta; // right-hand text: a component count, a type
    std::vector<SceneNode> children;
    TreeIcon icon = TreeIcon::Entity;
};

class Hierarchy : public Buffer {
  public:
    void setScene(const std::vector<SceneNode>& roots);
    // Marks `id` active (`>`) without calling on_select; 0 clears it.
    void setActive(std::uint64_t id);
    std::uint64_t active() const;
    std::uint64_t cursor() const;

    std::size_t nodeCount() const { return m_ids.size(); }

    const TreeView& view() const { return m_view; }

    // Called when <CR> selects a node.
    std::function<void(std::uint64_t id)> onSelect;

    std::string title() const override { return "hierarchy"; }

    std::string type() const override { return "hierarchy"; }

    std::vector<HelpKey> help() const override;
    StatusLine status() const override;
    bool key(const KeyEvent& key) override;
    void mouse(const MouseEvent& event) override;
    void draw(Canvas& canvas, Rect px, bool focused) override;

  private:
    TreeView m_view;
    TreeLayout m_layout;
    bool m_notFound = false;
    std::vector<std::uint64_t> m_ids; // per view_.items index
};

} // namespace kr::ui
