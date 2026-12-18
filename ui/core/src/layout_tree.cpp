#include "korin/ui/layout_tree.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace kr::ui {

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
    if (!n) {
        return nullptr;
    }
    if (n->leaf()) {
        return n->id == id ? n : nullptr;
    }
    if (Node* r = find_leaf(n->first.get(), id)) {
        return r;
    }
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
    if (avail <= 0) {
        return {0, 0};
    }
    if (avail == 1) {
        return {1, 0};
    }
    const int wanted =
        first_cells > 0 ? first_cells : static_cast<int>(std::lround(static_cast<float>(avail) * ratio));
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
    out.separators.push_back({n->axis, sep, area});
    place(n->second.get(), b, out);
}

using Areas = std::unordered_map<const Node*, CellRect>;

// The area of every node, as place() lays them out.
void areas(const Node* n, CellRect area, Areas& out) {
    out[n] = area;
    if (n->leaf()) {
        return;
    }
    CellRect a = area, b = area;
    if (n->axis == SplitAxis::vertical) {
        const auto [fa, fb] = share(area.cols, n->ratio, n->first_cells);
        a.cols = fa;
        b.col = area.col + fa + std::min(1, std::max(0, area.cols - fa));
        b.cols = fb;
    } else {
        const auto [fa, fb] = share(area.rows, n->ratio, n->first_cells);
        a.rows = fa;
        b.row = area.row + fa + std::min(1, std::max(0, area.rows - fa));
        b.rows = fb;
    }
    areas(n->first.get(), a, out);
    areas(n->second.get(), b, out);
}

int extent(CellRect r, SplitAxis axis) {
    return axis == SplitAxis::vertical ? r.cols : r.rows;
}

// Moves the separator of `n` so its first child gets `first` cells (clamped). Fixed-size
// splits stay fixed; the others keep a share, so they follow window resizes.
bool set_first(Node* n, int first, CellRect area) {
    const int avail = extent(area, n->axis) - 1;
    if (avail < 2) {
        return false;
    }
    const int now = share(extent(area, n->axis), n->ratio, n->first_cells).first;
    first = std::clamp(first, 1, avail - 1);
    if (first == now) {
        return false;
    }
    if (n->first_cells > 0) {
        n->first_cells = first;
    } else {
        n->ratio = (static_cast<float>(first) + 0.25f) / static_cast<float>(avail);
    }
    return true;
}

// Inner nodes in the order place() emits their separators (in-order).
void inner_nodes(Node* n, std::vector<Node*>& out) {
    if (n->leaf()) {
        return;
    }
    inner_nodes(n->first.get(), out);
    out.push_back(n);
    inner_nodes(n->second.get(), out);
}

// Windows across `axis`: how many sit side by side along it.
int weight(const Node* n, SplitAxis axis) {
    if (n->leaf()) {
        return 1;
    }
    const int a = weight(n->first.get(), axis), b = weight(n->second.get(), axis);
    return n->axis == axis ? a + b : std::max(a, b);
}

Node* edge_leaf(Node* n, bool first) {
    while (!n->leaf()) {
        n = first ? n->first.get() : n->second.get();
    }
    return n;
}

} // namespace

const WindowRect* Layout::find(WindowId id) const {
    for (const auto& w : windows) {
        if (w.id == id) {
            return &w;
        }
    }
    return nullptr;
}

LayoutTree::LayoutTree() : root_(std::make_unique<Node>()) {
    root_->id = next_id_++;
}

LayoutTree::~LayoutTree() = default;
LayoutTree::LayoutTree(LayoutTree&&) noexcept = default;
LayoutTree& LayoutTree::operator=(LayoutTree&&) noexcept = default;

bool LayoutTree::pinned_root() const {
    return pinned_ != kNoWindow && !root_->leaf() && root_->first->leaf() && root_->first->id == pinned_;
}

// Where the unpinned windows hang: the root, or the right side of a pinned root.
std::unique_ptr<LayoutTree::Node>& LayoutTree::content_slot() {
    return pinned_root() ? root_->second : root_;
}

WindowId LayoutTree::split(WindowId target, SplitAxis axis, int new_cells) {
    if (target != kNoWindow && target == pinned_) {
        return kNoWindow;
    }
    Node* leaf = find_leaf(root_.get(), target);
    if (!leaf) {
        return kNoWindow;
    }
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

namespace {
// Replaces `slot` with a split of [a, b]; returns the new inner node.
// `parent` is the node that owns `slot` (null for the root).
Node* wrap(std::unique_ptr<Node>& slot,
           Node* parent,
           std::unique_ptr<Node> a,
           std::unique_ptr<Node> b,
           SplitAxis axis,
           int first_cells) {
    auto node = std::make_unique<Node>();
    node->parent = parent;
    node->axis = axis;
    node->first_cells = std::max(0, first_cells);
    a->parent = b->parent = node.get();
    node->first = std::move(a);
    node->second = std::move(b);
    slot = std::move(node);
    return slot.get();
}

// Takes a leaf out of the tree; its sibling takes the parent's place. The leaf must
// have a parent.
std::unique_ptr<Node> detach(std::unique_ptr<Node>& root, Node* leaf) {
    Node* parent = leaf->parent;
    const bool first = parent->first.get() == leaf;
    std::unique_ptr<Node> out = std::move(first ? parent->first : parent->second);
    std::unique_ptr<Node> sibling = std::move(first ? parent->second : parent->first);
    sibling->parent = parent->parent;
    if (!parent->parent) {
        root = std::move(sibling);
    } else {
        Node* gp = parent->parent;
        (gp->first.get() == parent ? gp->first : gp->second) = std::move(sibling);
    }
    out->parent = nullptr;
    return out;
}
} // namespace

WindowId LayoutTree::split_root(SplitAxis axis, int new_cells) {
    auto fresh = std::make_unique<Node>();
    fresh->id = next_id_++;
    const WindowId id = fresh->id;
    if (pinned_ != kNoWindow && root_->leaf() && root_->id == pinned_) {
        // Only the pinned window is left: the new one goes to its right.
        auto pinned = std::move(root_);
        wrap(root_, nullptr, std::move(pinned), std::move(fresh), SplitAxis::vertical, pinned_cols_);
        return id;
    }
    std::unique_ptr<Node>& slot = content_slot();
    Node* parent = slot->parent;
    auto old = std::move(slot);
    wrap(slot, parent, std::move(fresh), std::move(old), axis, new_cells);
    return id;
}

WindowId LayoutTree::pin_left(int cols) {
    if (pinned_ != kNoWindow) {
        return pinned_;
    }
    pinned_cols_ = std::max(1, cols);
    auto fresh = std::make_unique<Node>();
    fresh->id = next_id_++;
    pinned_ = fresh->id;
    auto old = std::move(root_);
    wrap(root_, nullptr, std::move(fresh), std::move(old), SplitAxis::vertical, pinned_cols_);
    return pinned_;
}

bool LayoutTree::close(WindowId id) {
    Node* leaf = find_leaf(root_.get(), id);
    if (!leaf || !leaf->parent) {
        return false; // unknown, or the last window
    }
    detach(root_, leaf);
    if (id == pinned_) {
        pinned_ = kNoWindow;
    }
    return true;
}

bool LayoutTree::resize(WindowId id, SplitAxis axis, int delta, CellRect area) {
    Node* leaf = find_leaf(root_.get(), id);
    if (!leaf || delta == 0) {
        return false;
    }
    Areas a;
    areas(root_.get(), area, a);
    const int target = extent(a[leaf], axis) + delta;
    bool changed = false;
    // Nearest split along `axis` first; what it can't give comes from the next one up.
    // Moving an outer split rescales the inner ones, so walk again until the window has
    // its size or nothing moves.
    for (int pass = 0; pass < 8; ++pass) {
        int d = target - extent(a[leaf], axis);
        if (d == 0) {
            break;
        }
        bool moved_any = false;
        for (Node* child = leaf; child->parent && d != 0; child = child->parent) {
            Node* n = child->parent;
            if (n->axis != axis) {
                continue;
            }
            // The pinned width changes only when the pinned window itself is resized.
            if (n == root_.get() && pinned_root() && id != pinned_) {
                continue;
            }
            const int first = extent(a[n->first.get()], axis);
            const bool in_first = n->first.get() == child;
            if (!set_first(n, in_first ? first + d : first - d, a[n])) {
                continue;
            }
            moved_any = true;
            areas(root_.get(), area, a);
            d = target - extent(a[leaf], axis);
        }
        if (!moved_any) {
            break;
        }
        changed = true;
    }
    return changed;
}

bool LayoutTree::set_size(WindowId id, SplitAxis axis, int cells, CellRect area) {
    const Layout l = layout(area);
    const WindowRect* w = l.find(id);
    if (!w) {
        return false;
    }
    return resize(id, axis, std::clamp(cells, 1, 1 << 20) - extent(w->rect, axis), area);
}

void LayoutTree::equalize() {
    std::vector<Node*> nodes;
    inner_nodes(root_.get(), nodes);
    for (Node* n : nodes) {
        if (pinned_root() && n == root_.get()) {
            continue; // the pinned width stays
        }
        const int a = weight(n->first.get(), n->axis), b = weight(n->second.get(), n->axis);
        n->first_cells = 0;
        n->ratio = static_cast<float>(a) / static_cast<float>(a + b);
    }
}

bool LayoutTree::drag_separator(std::size_t index, int delta, CellRect area) {
    std::vector<Node*> nodes;
    inner_nodes(root_.get(), nodes);
    if (index >= nodes.size() || delta == 0) {
        return false;
    }
    Areas a;
    areas(root_.get(), area, a);
    Node* n = nodes[index];
    return set_first(n, extent(a[n->first.get()], n->axis) + delta, a[n]);
}

WindowId LayoutTree::exchange(WindowId id) {
    Node* leaf = find_leaf(root_.get(), id);
    if (!leaf || !leaf->parent || id == pinned_) {
        return kNoWindow;
    }
    Node* parent = leaf->parent;
    const bool first = parent->first.get() == leaf;
    Node* other = first ? edge_leaf(parent->second.get(), true) : edge_leaf(parent->first.get(), false);
    if (other->id == pinned_) {
        return kNoWindow;
    }
    std::swap(leaf->id, other->id);
    return leaf->id;
}

bool LayoutTree::move_to_edge(WindowId id, SplitAxis axis, bool first) {
    Node* leaf = find_leaf(root_.get(), id);
    if (!leaf || id == pinned_) {
        return false;
    }
    std::unique_ptr<Node>& slot = content_slot();
    if (slot.get() == leaf) {
        return false; // already the whole (unpinned) layout
    }
    auto node = detach(root_, leaf);
    std::unique_ptr<Node>& rest = content_slot();
    Node* parent = rest->parent;
    auto old = std::move(rest);
    if (first) {
        wrap(rest, parent, std::move(node), std::move(old), axis, 0);
    } else {
        wrap(rest, parent, std::move(old), std::move(node), axis, 0);
    }
    return true;
}

bool LayoutTree::contains(WindowId id) const {
    return find_leaf(root_.get(), id) != nullptr;
}

std::size_t LayoutTree::window_count() const {
    return windows().size();
}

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

namespace {

void write(const Node* n, std::ostringstream& out) {
    if (n->leaf()) {
        out << "window " << n->id << '\n';
        return;
    }
    out << "split " << (n->axis == SplitAxis::vertical ? 'v' : 'h') << ' ' << n->ratio << ' '
        << n->first_cells << '\n';
    write(n->first.get(), out);
    write(n->second.get(), out);
}

std::unique_ptr<Node> read(std::istringstream& in, Node* parent, std::set<WindowId>& ids, int depth) {
    if (depth > 256) {
        return nullptr; // a hostile file, not a layout
    }
    std::string word;
    if (!(in >> word)) {
        return nullptr;
    }
    auto n = std::make_unique<Node>();
    n->parent = parent;
    if (word == "window") {
        long long id = 0;
        if (!(in >> id) || id <= 0 || id > 0xFFFFFFFFll) {
            return nullptr;
        }
        n->id = static_cast<WindowId>(id);
        if (!ids.insert(n->id).second) {
            return nullptr;
        }
        return n;
    }
    if (word != "split") {
        return nullptr;
    }
    std::string axis;
    float ratio = 0.0f;
    int cells = 0;
    if (!(in >> axis >> ratio >> cells) || (axis != "v" && axis != "h") || !(ratio > 0.0f && ratio < 1.0f) ||
        cells < 0) {
        return nullptr;
    }
    n->axis = axis == "v" ? SplitAxis::vertical : SplitAxis::horizontal;
    n->ratio = ratio;
    n->first_cells = cells;
    n->first = read(in, n.get(), ids, depth + 1);
    if (!n->first) {
        return nullptr;
    }
    n->second = read(in, n.get(), ids, depth + 1);
    if (!n->second) {
        return nullptr;
    }
    return n;
}

} // namespace

std::string LayoutTree::serialize() const {
    std::ostringstream out;
    out.precision(6);
    if (pinned_ != kNoWindow) {
        out << "pinned " << pinned_ << ' ' << pinned_cols_ << '\n';
    }
    write(root_.get(), out);
    return out.str();
}

std::optional<LayoutTree> LayoutTree::parse(std::string_view text) {
    std::istringstream in{std::string(text)};
    LayoutTree t;
    std::set<WindowId> ids;
    const auto start = in.tellg();
    std::string word;
    long long pinned = 0;
    int cols = 0;
    if (in >> word && word == "pinned") {
        if (!(in >> pinned >> cols) || pinned <= 0 || cols <= 0) {
            return std::nullopt;
        }
    } else {
        in.clear();
        in.seekg(start);
    }
    t.root_ = read(in, nullptr, ids, 0);
    if (!t.root_ || (in >> word)) {
        return std::nullopt; // nothing may follow the tree
    }
    if (pinned > 0) {
        t.pinned_ = static_cast<WindowId>(pinned);
        t.pinned_cols_ = cols;
        if (!t.pinned_root()) {
            return std::nullopt;
        }
    }
    t.next_id_ = *ids.rbegin() + 1;
    return t;
}

} // namespace kr::ui
