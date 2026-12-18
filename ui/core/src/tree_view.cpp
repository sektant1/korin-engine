#include "korin/ui/tree_view.h"

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace kr::ui {

namespace {

using Icon = std::array<unsigned, 12>;

Icon pixels(TreeIcon icon) {
    switch (icon) {
    case TreeIcon::world:
        return {0x0F0, 0x318, 0x52A, 0x52A, 0xA25, 0xFFF, 0xA25, 0xA25, 0x52A, 0x52A, 0x318, 0x0F0};
    case TreeIcon::entity:
        return {0x0F0, 0x108, 0x108, 0x108, 0x0F0, 0x000, 0x1F8, 0x204, 0x402, 0x402, 0x402, 0x7FE};
    case TreeIcon::camera:
        return {0, 0, 0xFF0, 0x813, 0x815, 0x819, 0x819, 0x815, 0x813, 0xFF0, 0, 0};
    case TreeIcon::weapon:
        return {0x007, 0x00F, 0x01F, 0x03E, 0x07C, 0x0F8, 0x4F0, 0x2E0, 0x1C0, 0x360, 0x630, 0xC00};
    case TreeIcon::light:
        return {0x060, 0x462, 0x204, 0x0F0, 0x108, 0xD0B, 0xD0B, 0x108, 0x0F0, 0x204, 0x462, 0x060};
    case TreeIcon::mesh:
        return {0x060, 0x198, 0x606, 0x801, 0xE07, 0x999, 0x861, 0x861, 0x861, 0x666, 0x198, 0x060};
    case TreeIcon::ui:
        return {0, 0xFFF, 0x801, 0xFFF, 0x901, 0x901, 0x901, 0x901, 0x901, 0x901, 0xFFF, 0};
    default:
        return {};
    }
}

void draw_icon(Canvas& canvas, const TreeRow& row, int height) {
    const auto mask = pixels(row.icon);
    constexpr int size = static_cast<int>(Icon{}.size());
    const int unit = std::min(canvas.metrics().scale, std::min(height, 2 * canvas.metrics().cell_w()) / size);
    if (!unit) {
        return;
    }
    const int top = row.y + (height - size * unit) / 2;
    for (int y = 0; y < size; ++y) {
        const auto bits = mask[static_cast<std::size_t>(y)];
        int x = 0;
        while (x < size) {
            if (!(bits & (1u << (size - x - 1)))) {
                ++x;
                continue;
            }
            const int start = x;
            while (x < size && (bits & (1u << (size - x - 1)))) {
                ++x;
            }
            canvas.fill({row.icon_x + start * unit, top + y * unit, (x - start) * unit, unit},
                        row.marker_color);
        }
    }
}

int count(const TreeView& t) {
    return static_cast<int>(t.items.size());
}

// The item itself if visible, else its nearest visible ancestor (it sits inside a
// closed folder). -1 for an empty tree.
int visible_anchor(const TreeView& t, int i) {
    if (t.items.empty()) {
        return -1;
    }
    i = std::clamp(i, 0, count(t) - 1);
    const auto vis = tree_visible_items(t);
    int best = vis.front();
    for (int v : vis) {
        if (v > i) {
            break;
        }
        best = v;
    }
    return best;
}

int parent_of(const TreeView& t, int i) {
    const int d = t.items[static_cast<std::size_t>(i)].depth;
    for (int j = i - 1; j >= 0; --j) {
        if (t.items[static_cast<std::size_t>(j)].depth < d) {
            return j;
        }
    }
    return -1;
}

} // namespace

std::vector<int> tree_visible_items(const TreeView& t) {
    std::vector<int> out;
    int hide_deeper_than = -1; // depth of the closed folder we are inside, or -1
    for (int i = 0; i < count(t); ++i) {
        const auto& it = t.items[static_cast<std::size_t>(i)];
        if (hide_deeper_than >= 0) {
            if (it.depth > hide_deeper_than) {
                continue;
            }
            hide_deeper_than = -1;
        }
        out.push_back(i);
        if (it.folder && !it.open) {
            hide_deeper_than = it.depth;
        }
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
    if (cursor >= 0 && P > 0) {
        scroll = std::clamp(scroll, cur_row - (P - 1 - so), cur_row - so);
    }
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
        for (int k = 0; k < it.depth && area.x + k * indent + adv + line_w <= area.right(); ++k) {
            r.guides.push_back({area.x + k * indent + adv, r.y, line_w, L.row_h});
        }

        const bool has_icon = it.icon != TreeIcon::none;
        r.marker_x = x0 + (has_icon ? std::max(adv, pad) : pad);
        if (it.folder) {
            r.marker = it.open ? "▾" : "▸";
        } else if (!has_icon && idx == t.active) {
            r.marker = ">";
        }
        r.name_x = r.marker_x + th.tree.marker_cells * adv + gap;
        r.icon_x = r.name_x;
        if (has_icon) {
            r.selected = idx == t.active && area.x + adv <= area.right();
            if (r.icon_x + 2 * adv <= area.right()) {
                r.icon = it.icon;
            }
            r.name_x += 2 * adv;
        }
        if (r.marker_x + adv > area.right()) {
            r.marker.clear();
        }

        // Meta (then `[+]`) right-aligned in the small font; the name gets what is left.
        int right = area.right() - pad;
        if (it.dirty) {
            r.dirty = true;
            r.dirty_x = right - 3 * sadv;
            right = r.dirty_x - (it.meta.empty() ? 0 : sadv);
        }
        if (!it.meta.empty() &&
            (!has_icon || right - codepoint_count(it.meta) * sadv >= r.name_x + adv + gap)) {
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
        if (on_cursor) { // nothing in accent or muted reads on `line`
            r.background_color = Token::line;
            r.marker_color = r.name_color = r.meta_color = r.dirty_color = Token::text;
        }
        if (active || on_cursor) {
            r.background = {x0, r.y, std::max(0, area.right() - x0), L.row_h};
        }
        L.rows.push_back(std::move(r));
    }
    return L;
}

void draw_tree_view(Canvas& c, const TreeLayout& L) {
    for (const auto& r : L.rows) {
        if (!r.background.empty()) {
            c.fill(r.background, r.background_color);
        }
        for (const auto& g : r.guides) {
            c.fill(g, Token::line);
        }
    }
    for (const auto& r : L.rows) {
        if (r.selected) {
            c.text(L.area.x, r.y, L.row_h, FontRole::grid, r.marker_color, ">", true);
        }
        if (r.icon != TreeIcon::none) {
            draw_icon(c, r, L.row_h);
        }
        if (!r.marker.empty()) {
            c.text(r.marker_x, r.y, L.row_h, FontRole::grid, r.marker_color, r.marker, r.bold);
        }
        if (!r.name.empty()) {
            c.text(r.name_x, r.y, L.row_h, FontRole::grid, r.name_color, r.name, r.bold);
        }
        if (!r.meta.empty()) {
            c.text(r.meta_x, r.y, L.row_h, FontRole::small, r.meta_color, r.meta);
        }
        if (r.dirty) {
            c.text(r.dirty_x, r.y, L.row_h, FontRole::small, r.dirty_color, "[+]");
        }
    }
}

namespace {

std::string lower_ascii(std::string s) {
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// Opens every folder around item `i` so it shows.
void reveal(TreeView& t, int i) {
    for (int p = parent_of(t, i); p >= 0; p = parent_of(t, p)) {
        t.items[static_cast<std::size_t>(p)].open = true;
    }
}

// The next match after `from` (or before it, backwards), wrapping; -1 if none.
int next_match(const TreeView& t, int from, bool forward, bool include_from) {
    const auto hits = tree_search(t, t.search);
    if (hits.empty()) {
        return -1;
    }
    if (forward) {
        for (int h : hits) {
            if (h > from || (include_from && h == from)) {
                return h;
            }
        }
        return hits.front();
    }
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (*it < from || (include_from && *it == from)) {
            return *it;
        }
    }
    return hits.back();
}

} // namespace

std::vector<int> tree_search(const TreeView& t, const std::string& pattern) {
    std::vector<int> out;
    if (pattern.empty()) {
        return out;
    }
    const std::string p = lower_ascii(pattern);
    for (int i = 0; i < count(t); ++i) {
        if (lower_ascii(t.items[static_cast<std::size_t>(i)].name).find(p) != std::string::npos) {
            out.push_back(i);
        }
    }
    return out;
}

TreeKeyResult tree_view_key(TreeView& t, const KeyEvent& ev) {
    TreeKeyResult res;
    if (t.items.empty()) {
        return res;
    }
    const bool plain = ev.mods == mod_none;
    if (t.searching) { // typing the pattern: the cursor follows the first match
        res.handled = true;
        if (ev.mods == mod_none && ev.key == key::escape) {
            t.searching = false;
            t.cursor = t.search_from;
            return res;
        }
        if (ev.mods == mod_none && ev.key == key::enter) {
            t.searching = false;
            res.not_found = !t.search.empty() && tree_search(t, t.search).empty();
            return res;
        }
        if (ev.mods == mod_none && ev.key == key::backspace) {
            if (t.search.empty()) {
                t.searching = false;
                t.cursor = t.search_from;
                return res;
            }
            while (!t.search.empty() && (static_cast<unsigned char>(t.search.back()) & 0xC0) == 0x80) {
                t.search.pop_back();
            }
            if (!t.search.empty()) {
                t.search.pop_back();
            }
        } else if (plain && ev.key >= 0x20 && ev.key < key::named) {
            append_utf8(t.search, ev.key);
        } else {
            return res;
        }
        const int hit = t.search.empty() ? -1 : next_match(t, t.search_from, true, true);
        if (hit >= 0) {
            reveal(t, hit);
            t.cursor = hit;
        } else {
            t.cursor = t.search_from;
        }
        return res;
    }
    const bool g = t.pending_g, z = t.pending_z;
    t.pending_g = t.pending_z = false;
    const auto vis = tree_visible_items(t);
    const int cur = visible_anchor(t, t.cursor);
    const auto pos = static_cast<int>(std::find(vis.begin(), vis.end(), cur) - vis.begin());
    const int last = static_cast<int>(vis.size()) - 1;
    auto& item = t.items[static_cast<std::size_t>(cur)];
    res.handled = true;

    if (z) {
        if (plain && ev.key == U'a') {
            const int f = item.folder ? cur : parent_of(t, cur);
            if (f >= 0) {
                auto& folder = t.items[static_cast<std::size_t>(f)];
                folder.open = !folder.open;
                t.cursor = f;
            }
        } else if (plain && ev.key == U'M') {
            for (auto& it : t.items) {
                if (it.folder) {
                    it.open = false;
                }
            }
            int top = cur;
            while (parent_of(t, top) >= 0) {
                top = parent_of(t, top);
            }
            t.cursor = top;
        } else if (plain && ev.key == U'R') {
            for (auto& it : t.items) {
                if (it.folder) {
                    it.open = true;
                }
            }
            res.expanded_all = true;
        }
        return res; // z then anything else: both keys are taken
    }
    if (plain && ev.key == U'z') {
        t.pending_z = true;
    } else if (plain && ev.key == U'/') {
        t.searching = true;
        t.search.clear();
        t.search_from = cur;
    } else if (plain && (ev.key == U'n' || ev.key == U'N')) {
        const int hit = t.search.empty() ? -1 : next_match(t, cur, ev.key == U'n', false);
        if (hit < 0) {
            res.not_found = true;
        } else {
            reveal(t, hit);
            t.cursor = hit;
        }
    } else if (plain && ev.key == U'-') {
        if (const int p = parent_of(t, cur); p >= 0) {
            t.cursor = p;
        }
    } else if (plain && (ev.key == U'j' || ev.key == key::down)) {
        t.cursor = vis[static_cast<std::size_t>(std::min(pos + 1, last))];
    } else if (plain && (ev.key == U'k' || ev.key == key::up)) {
        t.cursor = vis[static_cast<std::size_t>(std::max(pos - 1, 0))];
    } else if (plain && ev.key == U'G') {
        t.cursor = vis.back();
    } else if (plain && ev.key == U'g') {
        if (g) {
            t.cursor = vis.front();
        } else {
            t.pending_g = true;
        }
    } else if (plain && (ev.key == U'l' || ev.key == key::right)) {
        t.cursor = cur;
        if (item.folder && !item.open) {
            item.open = true;
        } else if (item.folder && cur + 1 < count(t) &&
                   t.items[static_cast<std::size_t>(cur + 1)].depth > item.depth) {
            t.cursor = cur + 1;
        }
    } else if (plain && (ev.key == U'h' || ev.key == key::left)) {
        t.cursor = cur;
        if (item.folder && item.open) {
            item.open = false;
        } else if (const int p = parent_of(t, cur); p >= 0) {
            t.cursor = p;
        }
    } else if (plain && ev.key == key::enter) {
        t.cursor = cur;
        if (item.folder) {
            item.open = !item.open;
        } else {
            res.activated = t.active = cur;
        }
    } else {
        res.handled = false;
    }
    return res;
}

} // namespace kr::ui
