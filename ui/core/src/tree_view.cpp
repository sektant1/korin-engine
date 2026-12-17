#include "vimkorin/tree_view.hpp"

#include "vimkorin/draw_list.hpp"

#include <algorithm>

namespace vimkorin {

namespace {

int count(const TreeView& t) { return static_cast<int>(t.items.size()); }

// The item itself if visible, else its nearest visible ancestor (it sits inside a
// closed folder). -1 for an empty tree.
int visible_anchor(const TreeView& t, int i) {
    if (t.items.empty()) return -1;
    i = std::clamp(i, 0, count(t) - 1);
    const auto vis = tree_visible_items(t);
    int best = vis.front();
    for (int v : vis) {
        if (v > i) break;
        best = v;
    }
    return best;
}

int parent_of(const TreeView& t, int i) {
    const int d = t.items[static_cast<std::size_t>(i)].depth;
    for (int j = i - 1; j >= 0; --j)
        if (t.items[static_cast<std::size_t>(j)].depth < d) return j;
    return -1;
}

}  // namespace

std::vector<int> tree_visible_items(const TreeView& t) {
    std::vector<int> out;
    int hide_deeper_than = -1;  // depth of the closed folder we are inside, or -1
    for (int i = 0; i < count(t); ++i) {
        const auto& it = t.items[static_cast<std::size_t>(i)];
        if (hide_deeper_than >= 0) {
            if (it.depth > hide_deeper_than) continue;
            hide_deeper_than = -1;
        }
        out.push_back(i);
        if (it.folder && !it.open) hide_deeper_than = it.depth;
    }
    return out;
}

TreeLayout layout_tree_view(const TreeView& t, Rect area, const Theme& th, const CellMetrics& m) {
    TreeLayout L;
    L.area = area;
    L.row_h = std::max(1, m.cell_h());
    L.page_rows = std::max(0, area.h / L.row_h);

    const auto vis = tree_visible_items(t);
    const int n = static_cast<int>(vis.size());
    const int cursor = visible_anchor(t, t.cursor);
    const int cur_row = static_cast<int>(std::find(vis.begin(), vis.end(), cursor) - vis.begin());

    // Keep the cursor `scrolloff` rows from either edge, then never past the end.
    const int P = L.page_rows;
    const int so = std::clamp(th.scrolloff, 0, std::max(0, (P - 1) / 2));
    int scroll = t.scroll;
    if (cursor >= 0 && P > 0) scroll = std::clamp(scroll, cur_row - (P - 1 - so), cur_row - so);
    L.scroll = std::clamp(scroll, 0, std::max(0, n - P));

    const int adv = std::max(1, m.cell_w());
    const int sadv = std::max(1, m.small.advance);
    const int pad = m.px(th.spacing.s3);
    const int gap = m.px(th.spacing.s2);
    const int line_w = m.px(th.lines.border);
    const int indent = th.tree.indent_cells * adv;

    for (int row = 0; row < P && L.scroll + row < n; ++row) {
        const int idx = vis[static_cast<std::size_t>(L.scroll + row)];
        const auto& it = t.items[static_cast<std::size_t>(idx)];
        TreeRow r;
        r.item = idx;
        r.y = area.y + row * L.row_h;
        const int x0 = area.x + it.depth * indent;
        for (int k = 0; k < it.depth; ++k)
            r.guides.push_back({area.x + k * indent + adv, r.y, line_w, L.row_h});

        r.marker_x = x0 + pad;
        if (it.folder) r.marker = it.open ? "▾" : "▸";
        else if (idx == t.active) r.marker = ">";
        r.name_x = r.marker_x + th.tree.marker_cells * adv + gap;

        // Meta (then `[+]`) right-aligned in the small font; the name gets what is left.
        int right = area.right() - pad;
        if (it.dirty) {
            r.dirty = true;
            r.dirty_x = right - 3 * sadv;
            right = r.dirty_x - (it.meta.empty() ? 0 : sadv);
        }
        if (!it.meta.empty()) {
            r.meta = it.meta;
            r.meta_x = right - codepoint_count(it.meta) * sadv;
            right = r.meta_x;
        }
        const int name_end = (it.dirty || !it.meta.empty()) ? right - gap : right;
        r.name = ellipsize(it.name, std::max(0, (name_end - r.name_x) / adv));
        r.name_color = it.folder ? Token::link : Token::text;

        const bool active = idx == t.active;
        const bool on_cursor = t.focused && idx == cursor;
        if (active) {
            r.background_color = Token::raised;
            r.marker_color = r.name_color = Token::accent;
            r.bold = true;
        }
        if (on_cursor) {  // nothing in accent or muted reads on `line`
            r.background_color = Token::line;
            r.marker_color = r.name_color = r.meta_color = r.dirty_color = Token::text;
        }
        if (active || on_cursor) r.background = {x0, r.y, std::max(0, area.right() - x0), L.row_h};
        L.rows.push_back(std::move(r));
    }
    return L;
}

void draw_tree_view(Canvas& c, const TreeLayout& L) {
    for (const auto& r : L.rows) {
        if (!r.background.empty()) c.fill(r.background, r.background_color);
        for (const auto& g : r.guides) c.fill(g, Token::line);
    }
    for (const auto& r : L.rows) {
        if (!r.marker.empty())
            c.text(r.marker_x, r.y, L.row_h, FontRole::grid, r.marker_color, r.marker, r.bold);
        if (!r.name.empty())
            c.text(r.name_x, r.y, L.row_h, FontRole::grid, r.name_color, r.name, r.bold);
        if (!r.meta.empty())
            c.text(r.meta_x, r.y, L.row_h, FontRole::small, r.meta_color, r.meta);
        if (r.dirty) c.text(r.dirty_x, r.y, L.row_h, FontRole::small, r.dirty_color, "[+]");
    }
}

TreeKeyResult tree_view_key(TreeView& t, const KeyEvent& ev) {
    TreeKeyResult res;
    if (t.items.empty()) return res;
    const bool g = t.pending_g;
    t.pending_g = false;
    const auto vis = tree_visible_items(t);
    const int cur = visible_anchor(t, t.cursor);
    const auto pos = static_cast<int>(std::find(vis.begin(), vis.end(), cur) - vis.begin());
    const int last = static_cast<int>(vis.size()) - 1;
    auto& item = t.items[static_cast<std::size_t>(cur)];
    const bool plain = ev.mods == mod_none;
    res.handled = true;

    if (plain && (ev.key == U'j' || ev.key == key::down)) t.cursor = vis[static_cast<std::size_t>(std::min(pos + 1, last))];
    else if (plain && (ev.key == U'k' || ev.key == key::up)) t.cursor = vis[static_cast<std::size_t>(std::max(pos - 1, 0))];
    else if (plain && ev.key == U'G') t.cursor = vis.back();
    else if (plain && ev.key == U'g') {
        if (g) t.cursor = vis.front();
        else t.pending_g = true;
    } else if (plain && (ev.key == U'l' || ev.key == key::right)) {
        t.cursor = cur;
        if (item.folder && !item.open) item.open = true;
        else if (item.folder && cur + 1 < count(t) &&
                 t.items[static_cast<std::size_t>(cur + 1)].depth > item.depth)
            t.cursor = cur + 1;
    } else if (plain && (ev.key == U'h' || ev.key == key::left)) {
        t.cursor = cur;
        if (item.folder && item.open) item.open = false;
        else if (const int p = parent_of(t, cur); p >= 0) t.cursor = p;
    } else if (plain && ev.key == key::enter) {
        t.cursor = cur;
        if (item.folder) item.open = !item.open;
        else res.activated = t.active = cur;
    } else {
        res.handled = false;
    }
    return res;
}

}  // namespace vimkorin
