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
             const std::unordered_map<std::uint64_t, bool>& wasOpen,
             Flat& out) {
    for (const auto& n : nodes) {
        TreeItem item;
        item.name = n.name;
        item.depth = depth;
        item.folder = !n.children.empty();
        if (item.folder) {
            const auto it = wasOpen.find(n.id);
            item.open = it == wasOpen.end() || it->second;
        }
        item.meta = n.meta;
        item.icon = n.icon;
        out.items.push_back(std::move(item));
        out.ids.push_back(n.id);
        flatten(n.children, depth + 1, wasOpen, out);
    }
}

int indexOf(const std::vector<std::uint64_t>& ids, std::uint64_t id) {
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

} // namespace

void Hierarchy::setScene(const std::vector<SceneNode>& roots) {
    std::unordered_map<std::uint64_t, bool> wasOpen;
    for (std::size_t i = 0; i < m_ids.size(); ++i) {
        if (m_view.items[i].folder) {
            wasOpen[m_ids[i]] = m_view.items[i].open;
        }
    }
    const std::uint64_t activeId = active(), cursorId = cursor();
    Flat flat;
    flatten(roots, 0, wasOpen, flat);
    m_view.items = std::move(flat.items);
    m_ids = std::move(flat.ids);
    m_view.active = activeId ? indexOf(m_ids, activeId) : -1;
    const int c = cursorId ? indexOf(m_ids, cursorId) : -1;
    m_view.cursor =
        std::clamp(c >= 0 ? c : m_view.cursor, 0, std::max(0, static_cast<int>(m_ids.size()) - 1));
    const auto visible = treeVisibleItems(m_view);
    if (!visible.empty()) {
        m_view.cursor = *std::prev(std::upper_bound(visible.begin(), visible.end(), m_view.cursor));
    }
    m_view.searching = m_view.pendingG = m_view.pendingZ = m_notFound = false;
    m_layout = {};
}

void Hierarchy::setActive(std::uint64_t id) {
    m_view.active = id ? indexOf(m_ids, id) : -1;
}

std::uint64_t Hierarchy::active() const {
    return m_view.active >= 0 && m_view.active < static_cast<int>(m_ids.size())
               ? m_ids[static_cast<std::size_t>(m_view.active)]
               : 0;
}

std::uint64_t Hierarchy::cursor() const {
    return m_view.cursor >= 0 && m_view.cursor < static_cast<int>(m_ids.size())
               ? m_ids[static_cast<std::size_t>(m_view.cursor)]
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
    if (m_view.searching) {
        s.name = "/" + m_view.search + "_";
    } else if (m_notFound) {
        s.name = "Pattern not found: " + m_view.search;
    } else if (m_view.active >= 0) {
        s.name += " " + m_view.items[static_cast<std::size_t>(m_view.active)].name;
    }
    s.fields = {std::to_string(m_ids.size()) + " nodes"};
    return s;
}

bool Hierarchy::key(const KeyEvent& key) {
    if (m_ids.empty()) {
        return false;
    }
    m_notFound = false;
    if (key.mods == ModNone && key.key == key::kEnter && !m_view.searching) {
        m_view.pendingG = m_view.pendingZ = false;
        m_view.active = m_view.cursor;
        if (onSelect) {
            onSelect(active());
        }
        return true;
    }
    const auto r = treeViewKey(m_view, key);
    m_notFound = r.notFound;
    if (r.activated >= 0) {
        m_view.active = r.activated;
        if (onSelect) {
            onSelect(active());
        }
    }
    return r.handled;
}

void Hierarchy::mouse(const MouseEvent& event) {
    const auto area = m_layout.area;
    if (event.x < area.x || event.x >= area.right() || event.y < area.y || event.y >= area.bottom()) {
        return;
    }
    if (event.kind == MouseEvent::Kind::Wheel) {
        const auto visible = treeVisibleItems(m_view);
        if (visible.empty()) {
            return;
        }
        const auto pos = std::find(visible.begin(), visible.end(), m_view.cursor) - visible.begin();
        const auto next =
            std::clamp<std::ptrdiff_t>(pos - event.wheel, 0, static_cast<std::ptrdiff_t>(visible.size()) - 1);
        m_view.cursor = visible[static_cast<std::size_t>(next)];
        return;
    }
    if (event.kind != MouseEvent::Kind::Down || event.button != MouseButton::Left) {
        return;
    }
    for (const auto& row : m_layout.rows) {
        if (event.y < row.y || event.y >= row.y + m_layout.rowH) {
            continue;
        }
        m_view.cursor = row.item;
        m_view.searching = m_view.pendingG = m_view.pendingZ = m_notFound = false;
        auto& item = m_view.items[static_cast<std::size_t>(row.item)];
        if (item.folder && event.x >= row.markerX && event.x < row.iconX) {
            item.open = !item.open;
            m_layout = {};
        } else {
            key({key::kEnter});
        }
        return;
    }
}

void Hierarchy::draw(Canvas& canvas, Rect px, bool focused) {
    canvas.fill(px, Token::Chrome); // a side panel
    m_view.focused = focused;
    m_layout = layoutTreeView(m_view, px, canvas.theme(), canvas.metrics());
    m_view.scroll = m_layout.scroll;
    drawTreeView(canvas, m_layout);
}

} // namespace kr::ui
