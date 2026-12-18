// Hierarchy: the scene tree as a window's content (CLAUDE.md, architecture 1), drawn by
// the TreeView widget. The host gives the scene as nodes with stable ids, again whenever
// it changes; open nodes, the cursor and the active node follow their ids.
//
//   auto h = std::make_shared<vimkorin::Hierarchy>();
//   h->on_select = [&](std::uint64_t id) { engine.select(id); inspector.show(id); };
//   h->set_scene(engine.scene_nodes());       // on every scene change
//   ws.open(h);
//
// Keys are TreeView's (j/k, gg/G, l/h, za, zM/zR, /, n/N) except <CR>: it selects the
// node under the cursor, parents included, and marks it `>`. Nodes with children are
// shown open the first time they appear.
#pragma once

#include "vimkorin/buffer.hpp"
#include "vimkorin/tree_view.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vimkorin {

struct SceneNode {
    std::uint64_t id = 0;
    std::string name;
    std::string meta;                 // right-hand text: a component count, a type
    std::vector<SceneNode> children;
    TreeIcon icon = TreeIcon::entity;
};

class Hierarchy : public Buffer {
public:
    void set_scene(const std::vector<SceneNode>& roots);
    // Marks `id` active (`>`) without calling on_select; 0 clears it.
    void set_active(std::uint64_t id);
    std::uint64_t active() const;
    std::uint64_t cursor() const;
    std::size_t node_count() const { return ids_.size(); }
    const TreeView& view() const { return view_; }

    // Called when <CR> selects a node.
    std::function<void(std::uint64_t id)> on_select;

    std::string title() const override { return "hierarchy"; }
    std::string type() const override { return "hierarchy"; }
    std::vector<HelpKey> help() const override;
    StatusLine status() const override;
    bool key(const KeyEvent& key) override;
    void mouse(const MouseEvent& event) override;
    void draw(Canvas& canvas, Rect px, bool focused) override;

private:
    TreeView view_;
    TreeLayout layout_;
    bool not_found_ = false;
    std::vector<std::uint64_t> ids_;  // per view_.items index
};

}  // namespace vimkorin
