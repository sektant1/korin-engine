#include "korin/ui/hierarchy.h"

#include <algorithm>
#include <unordered_map>

namespace kr::ui {

namespace {

struct Flat {
    std::vector<TreeItem> items;
    std::vector<std::uint64_t> ids;
};

void flatten(const std::vector<SceneNode>& nodes,
             int depth,
             const std::unordered_map<std::uint64_t, bool>& was_open,
             Flat& out) {
    for (const auto& n : nodes) {
        TreeItem item;
        item.name = n.name;
        item.depth = depth;
        item.folder = !n.children.empty();
        if (item.folder) {
            const auto it = was_open.find(n.id);
            item.open = it == was_open.end() || it->second;
        }
        item.meta = n.meta;
        item.icon = n.icon;
        out.items.push_back(std::move(item));
        out.ids.push_back(n.id);
        flatten(n.children, depth + 1, was_open, out);
    }
}

int index_of(const std::vector<std::uint64_t>& ids, std::uint64_t id) {
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

} // namespace

void Hierarchy::set_scene(const std::vector<SceneNode>& roots) {
    std::unordered_map<std::uint64_t, bool> was_open;
    for (std::size_t i = 0; i < ids_.size(); ++i) {
        if (view_.items[i].folder) {
            was_open[ids_[i]] = view_.items[i].open;
        }
    }
    const std::uint64_t active_id = active(), cursor_id = cursor();
    Flat flat;
    flatten(roots, 0, was_open, flat);
    view_.items = std::move(flat.items);
    ids_ = std::move(flat.ids);
    view_.active = active_id ? index_of(ids_, active_id) : -1;
    const int c = cursor_id ? index_of(ids_, cursor_id) : -1;
    view_.cursor = std::clamp(c >= 0 ? c : view_.cursor, 0, std::max(0, static_cast<int>(ids_.size()) - 1));
    const auto visible = tree_visible_items(view_);
    if (!visible.empty()) {
        view_.cursor = *std::prev(std::upper_bound(visible.begin(), visible.end(), view_.cursor));
    }
    view_.searching = view_.pending_g = view_.pending_z = not_found_ = false;
    layout_ = {};
}

void Hierarchy::set_active(std::uint64_t id) {
    view_.active = id ? index_of(ids_, id) : -1;
}

std::uint64_t Hierarchy::active() const {
    return view_.active >= 0 && view_.active < static_cast<int>(ids_.size())
               ? ids_[static_cast<std::size_t>(view_.active)]
               : 0;
}

std::uint64_t Hierarchy::cursor() const {
    return view_.cursor >= 0 && view_.cursor < static_cast<int>(ids_.size())
               ? ids_[static_cast<std::size_t>(view_.cursor)]
               : 0;
}

std::vector<HelpKey> Hierarchy::help() const {
    return {{"j k", "down / up"},
            {"gg G", "first / last node"},
            {"l h", "open / close a node"},
            {"<CR>", "select the node"},
            {"za", "open / close a node"},
            {"zM zR", "close / open every node"},
            {"/", "search names"},
            {"n N", "next / previous match"}};
}

StatusLine Hierarchy::status() const {
    StatusLine s;
    s.name = "[hierarchy]";
    if (view_.searching) {
        s.name = "/" + view_.search + "_";
    } else if (not_found_) {
        s.name = "Pattern not found: " + view_.search;
    } else if (view_.active >= 0) {
        s.name += " " + view_.items[static_cast<std::size_t>(view_.active)].name;
    }
    s.fields = {std::to_string(ids_.size()) + " nodes"};
    return s;
}

bool Hierarchy::key(const KeyEvent& key) {
    if (ids_.empty()) {
        return false;
    }
    not_found_ = false;
    if (key.mods == mod_none && key.key == key::enter && !view_.searching) {
        view_.pending_g = view_.pending_z = false;
        view_.active = view_.cursor;
        if (on_select) {
            on_select(active());
        }
        return true;
    }
    const auto r = tree_view_key(view_, key);
    not_found_ = r.not_found;
    if (r.activated >= 0) {
        view_.active = r.activated;
        if (on_select) {
            on_select(active());
        }
    }
    return r.handled;
}

void Hierarchy::mouse(const MouseEvent& event) {
    const auto area = layout_.area;
    if (event.x < area.x || event.x >= area.right() || event.y < area.y || event.y >= area.bottom()) {
        return;
    }
    if (event.kind == MouseEvent::Kind::wheel) {
        const auto visible = tree_visible_items(view_);
        if (visible.empty()) {
            return;
        }
        const auto pos = std::find(visible.begin(), visible.end(), view_.cursor) - visible.begin();
        const auto next =
            std::clamp<std::ptrdiff_t>(pos - event.wheel, 0, static_cast<std::ptrdiff_t>(visible.size()) - 1);
        view_.cursor = visible[static_cast<std::size_t>(next)];
        return;
    }
    if (event.kind != MouseEvent::Kind::down || event.button != MouseButton::left) {
        return;
    }
    for (const auto& row : layout_.rows) {
        if (event.y < row.y || event.y >= row.y + layout_.row_h) {
            continue;
        }
        view_.cursor = row.item;
        view_.searching = view_.pending_g = view_.pending_z = not_found_ = false;
        auto& item = view_.items[static_cast<std::size_t>(row.item)];
        if (item.folder && event.x >= row.marker_x && event.x < row.icon_x) {
            item.open = !item.open;
            layout_ = {};
        } else {
            key({key::enter});
        }
        return;
    }
}

void Hierarchy::draw(Canvas& canvas, Rect px, bool focused) {
    canvas.fill(px, Token::chrome); // a side panel
    view_.focused = focused;
    layout_ = layout_tree_view(view_, px, canvas.theme(), canvas.metrics());
    view_.scroll = layout_.scroll;
    draw_tree_view(canvas, layout_);
}

} // namespace kr::ui
