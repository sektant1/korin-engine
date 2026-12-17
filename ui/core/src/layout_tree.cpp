#include "vimkorin/layout_tree.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vimkorin {

struct LayoutTree::Node {
    // Leaf when `first` is null.
    WindowId id = kNoWindow;
    SplitAxis axis = SplitAxis::vertical;
    float ratio = 0.5f;  // share of the first child
    int first_cells = 0; // fixed size of the first child in cells; 0 uses `ratio`
    std::unique_ptr<Node> first, second;
    Node* parent = nullptr;

    bool leaf() const { return !first; }
};

namespace {

using Node = LayoutTree::Node;

Node* find_leaf(Node* n, WindowId id) {
    if (!n) return nullptr;
    if (n->leaf()) return n->id == id ? n : nullptr;
    if (Node* r = find_leaf(n->first.get(), id)) return r;
    return find_leaf(n->second.get(), id);
}

void collect(const Node* n, std::vector<WindowId>& out) {
    if (n->leaf()) {
        out.push_back(n->id);
        return;
    }
    collect(n->first.get(), out);
    collect(n->second.get(), out);
}

// Splits `total` cells into first + 1 separator + second.
std::pair<int, int> share(int total, float ratio, int first_cells) {
    const int avail = total - 1;
    if (avail <= 0) return {0, 0};
    if (avail == 1) return {1, 0};
    const int wanted = first_cells > 0 ? first_cells
                                       : static_cast<int>(std::lround(static_cast<float>(avail) * ratio));
    const int first = std::clamp(wanted, 1, avail - 1);
    return {first, avail - first};
}

void place(const Node* n, CellRect area, Layout& out) {
    if (n->leaf()) {
        out.windows.push_back({n->id, area});
        return;
    }
    CellRect a = area, b = area, sep = area;
    if (n->axis == SplitAxis::vertical) {
        const auto [fa, fb] = share(area.cols, n->ratio, n->first_cells);
        a.cols = fa;
        sep.col = area.col + fa;
        sep.cols = area.cols > 0 ? std::min(1, area.cols - fa) : 0;
        b.col = sep.col + sep.cols;
        b.cols = fb;
    } else {
        const auto [fa, fb] = share(area.rows, n->ratio, n->first_cells);
        a.rows = fa;
        sep.row = area.row + fa;
        sep.rows = area.rows > 0 ? std::min(1, area.rows - fa) : 0;
        b.row = sep.row + sep.rows;
        b.rows = fb;
    }
    place(n->first.get(), a, out);
    out.separators.push_back({n->axis, sep});
    place(n->second.get(), b, out);
}

}  // namespace

const WindowRect* Layout::find(WindowId id) const {
    for (const auto& w : windows)
        if (w.id == id) return &w;
    return nullptr;
}

LayoutTree::LayoutTree() : root_(std::make_unique<Node>()) { root_->id = next_id_++; }
LayoutTree::~LayoutTree() = default;
LayoutTree::LayoutTree(LayoutTree&&) noexcept = default;
LayoutTree& LayoutTree::operator=(LayoutTree&&) noexcept = default;

WindowId LayoutTree::split(WindowId target, SplitAxis axis, int new_cells) {
    Node* leaf = find_leaf(root_.get(), target);
    if (!leaf) return kNoWindow;
    // The leaf becomes an inner node: [new window, old window].
    auto fresh = std::make_unique<Node>();
    fresh->id = next_id_++;
    auto old = std::make_unique<Node>();
    old->id = leaf->id;
    fresh->parent = old->parent = leaf;
    leaf->id = kNoWindow;
    leaf->axis = axis;
    leaf->ratio = 0.5f;
    leaf->first_cells = std::max(0, new_cells);
    leaf->first = std::move(fresh);
    leaf->second = std::move(old);
    return leaf->first->id;
}

WindowId LayoutTree::split_root(SplitAxis axis, int new_cells) {
    // A new root: [new window, the old root].
    auto root = std::make_unique<Node>();
    auto fresh = std::make_unique<Node>();
    fresh->id = next_id_++;
    fresh->parent = root.get();
    root_->parent = root.get();
    root->axis = axis;
    root->first_cells = std::max(0, new_cells);
    root->first = std::move(fresh);
    root->second = std::move(root_);
    root_ = std::move(root);
    return root_->first->id;
}

bool LayoutTree::close(WindowId id) {
    Node* leaf = find_leaf(root_.get(), id);
    if (!leaf || !leaf->parent) return false;  // unknown, or the last window
    Node* parent = leaf->parent;
    std::unique_ptr<Node> sibling =
        parent->first.get() == leaf ? std::move(parent->second) : std::move(parent->first);
    // The sibling replaces its parent in place.
    sibling->parent = parent->parent;
    if (!parent->parent) {
        root_ = std::move(sibling);
    } else {
        Node* gp = parent->parent;
        (gp->first.get() == parent ? gp->first : gp->second) = std::move(sibling);
    }
    // Children of the moved subtree keep valid parent pointers (they point to it).
    return true;
}

bool LayoutTree::contains(WindowId id) const { return find_leaf(root_.get(), id) != nullptr; }

std::size_t LayoutTree::window_count() const { return windows().size(); }

std::vector<WindowId> LayoutTree::windows() const {
    std::vector<WindowId> out;
    collect(root_.get(), out);
    return out;
}

Layout LayoutTree::layout(CellRect area) const {
    Layout out;
    place(root_.get(), area, out);
    return out;
}

}  // namespace vimkorin
