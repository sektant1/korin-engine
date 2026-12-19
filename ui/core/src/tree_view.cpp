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
    case TreeIcon::World:
        return {0x0F0, 0x318, 0x52A, 0x52A, 0xA25, 0xFFF, 0xA25, 0xA25, 0x52A, 0x52A, 0x318, 0x0F0};
    case TreeIcon::Entity:
        return {0x0F0, 0x108, 0x108, 0x108, 0x0F0, 0x000, 0x1F8, 0x204, 0x402, 0x402, 0x402, 0x7FE};
    case TreeIcon::Camera:
        return {0, 0, 0xFF0, 0x813, 0x815, 0x819, 0x819, 0x815, 0x813, 0xFF0, 0, 0};
    case TreeIcon::Weapon:
        return {0x007, 0x00F, 0x01F, 0x03E, 0x07C, 0x0F8, 0x4F0, 0x2E0, 0x1C0, 0x360, 0x630, 0xC00};
    case TreeIcon::Light:
        return {0x060, 0x462, 0x204, 0x0F0, 0x108, 0xD0B, 0xD0B, 0x108, 0x0F0, 0x204, 0x462, 0x060};
    case TreeIcon::Mesh:
        return {0x060, 0x198, 0x606, 0x801, 0xE07, 0x999, 0x861, 0x861, 0x861, 0x666, 0x198, 0x060};
    case TreeIcon::Ui:
        return {0, 0xFFF, 0x801, 0xFFF, 0x901, 0x901, 0x901, 0x901, 0x901, 0x901, 0xFFF, 0};
    default:
        return {};
    }
}

void drawIcon(Canvas& canvas, const TreeRow& row, int height) {
    const auto mask = pixels(row.icon);
    constexpr int kSize = static_cast<int>(Icon{}.size());
    const int unit = std::min(canvas.metrics().scale, std::min(height, 2 * canvas.metrics().cellW()) / kSize);
    if (!unit) {
        return;
    }
    const int top = row.y + (height - kSize * unit) / 2;
    for (int y = 0; y < kSize; ++y) {
        const auto bits = mask[static_cast<std::size_t>(y)];
        int x = 0;
        while (x < kSize) {
            if (!(bits & (1u << (kSize - x - 1)))) {
                ++x;
                continue;
            }
            const int start = x;
            while (x < kSize && (bits & (1u << (kSize - x - 1)))) {
                ++x;
            }
            canvas.fill({row.iconX + start * unit, top + y * unit, (x - start) * unit, unit},
                        row.markerColor);
        }
    }
}

int count(const TreeView& t) {
    return static_cast<int>(t.items.size());
}

// The item itself if visible, else its nearest visible ancestor (it sits inside a
// closed folder). -1 for an empty tree.
int visibleAnchor(const TreeView& t, int i) {
    if (t.items.empty()) {
        return -1;
    }
    i = std::clamp(i, 0, count(t) - 1);
    const auto vis = treeVisibleItems(t);
    int best = vis.front();
    for (int v : vis) {
        if (v > i) {
            break;
        }
        best = v;
    }
    return best;
}

int parentOf(const TreeView& t, int i) {
    const int d = t.items[static_cast<std::size_t>(i)].depth;
    for (int j = i - 1; j >= 0; --j) {
        if (t.items[static_cast<std::size_t>(j)].depth < d) {
            return j;
        }
    }
    return -1;
}

} // namespace

std::vector<int> treeVisibleItems(const TreeView& t) {
    std::vector<int> out;
    int hideDeeperThan = -1; // depth of the closed folder we are inside, or -1
    for (int i = 0; i < count(t); ++i) {
        const auto& it = t.items[static_cast<std::size_t>(i)];
        if (hideDeeperThan >= 0) {
            if (it.depth > hideDeeperThan) {
                continue;
            }
            hideDeeperThan = -1;
        }
        out.push_back(i);
        if (it.folder && !it.open) {
            hideDeeperThan = it.depth;
        }
    }
    return out;
}

TreeLayout layoutTreeView(const TreeView& t, Rect area, const Theme& th, const CellMetrics& m) {
    TreeLayout l;
    l.area = area;
    l.rowH = std::max(1, m.cellH());
    l.pageRows = std::max(0, area.h / l.rowH);

    const auto vis = treeVisibleItems(t);
    const int n = static_cast<int>(vis.size());
    const int cursor = visibleAnchor(t, t.cursor);
    const int curRow = static_cast<int>(std::find(vis.begin(), vis.end(), cursor) - vis.begin());

    // Keep the cursor `scrolloff` rows from either edge, then never past the end.
    const int p = l.pageRows;
    const int so = std::clamp(th.scrolloff, 0, std::max(0, (p - 1) / 2));
    int scroll = t.scroll;
    if (cursor >= 0 && p > 0) {
        scroll = std::clamp(scroll, curRow - (p - 1 - so), curRow - so);
    }
    l.scroll = std::clamp(scroll, 0, std::max(0, n - p));

    const int adv = std::max(1, m.cellW());
    const int sadv = std::max(1, m.small.advance);
    const int pad = m.px(th.spacing.s3);
    const int gap = m.px(th.spacing.s2);
    const int lineW = m.px(th.lines.border);
    const int indent = th.tree.indentCells * adv;

    for (int row = 0; row < p && l.scroll + row < n; ++row) {
        const int idx = vis[static_cast<std::size_t>(l.scroll + row)];
        const auto& it = t.items[static_cast<std::size_t>(idx)];
        TreeRow r;
        r.item = idx;
        r.y = area.y + row * l.rowH;
        const int x0 = area.x + it.depth * indent;
        for (int k = 0; k < it.depth && area.x + k * indent + adv + lineW <= area.right(); ++k) {
            r.guides.push_back({area.x + k * indent + adv, r.y, lineW, l.rowH});
        }

        const bool hasIcon = it.icon != TreeIcon::None;
        r.markerX = x0 + (hasIcon ? std::max(adv, pad) : pad);
        if (it.folder) {
            r.marker = it.open ? "▾" : "▸";
        } else if (!hasIcon && idx == t.active) {
            r.marker = ">";
        }
        r.nameX = r.markerX + th.tree.markerCells * adv + gap;
        r.iconX = r.nameX;
        if (hasIcon) {
            r.selected = idx == t.active && area.x + adv <= area.right();
            if (r.iconX + 2 * adv <= area.right()) {
                r.icon = it.icon;
            }
            r.nameX += 2 * adv;
        }
        if (r.markerX + adv > area.right()) {
            r.marker.clear();
        }

        // Meta (then `[+]`) right-aligned in the small font; the name gets what is left.
        int right = area.right() - pad;
        if (it.dirty) {
            r.dirty = true;
            r.dirtyX = right - 3 * sadv;
            right = r.dirtyX - (it.meta.empty() ? 0 : sadv);
        }
        if (!it.meta.empty() && (!hasIcon || right - codepointCount(it.meta) * sadv >= r.nameX + adv + gap)) {
            r.meta = it.meta;
            r.metaX = right - codepointCount(it.meta) * sadv;
            right = r.metaX;
        }
        const int nameEnd = (it.dirty || !it.meta.empty()) ? right - gap : right;
        r.name = ellipsize(it.name, std::max(0, (nameEnd - r.nameX) / adv));
        r.nameColor = it.folder ? Token::Link : Token::Text;

        const bool active = idx == t.active;
        const bool onCursor = t.focused && idx == cursor;
        if (active) {
            r.backgroundColor = Token::Raised;
            r.markerColor = r.nameColor = Token::Accent;
            r.bold = true;
        }
        if (onCursor) { // nothing in accent or muted reads on `line`
            r.backgroundColor = Token::Line;
            r.markerColor = r.nameColor = r.metaColor = r.dirtyColor = Token::Text;
        }
        if (active || onCursor) {
            r.background = {x0, r.y, std::max(0, area.right() - x0), l.rowH};
        }
        l.rows.push_back(std::move(r));
    }
    return l;
}

void drawTreeView(Canvas& c, const TreeLayout& l) {
    for (const auto& r : l.rows) {
        if (!r.background.empty()) {
            c.fill(r.background, r.backgroundColor);
        }
        for (const auto& g : r.guides) {
            c.fill(g, Token::Line);
        }
    }
    for (const auto& r : l.rows) {
        if (r.selected) {
            c.text(l.area.x, r.y, l.rowH, FontRole::Grid, r.markerColor, ">", true);
        }
        if (r.icon != TreeIcon::None) {
            drawIcon(c, r, l.rowH);
        }
        if (!r.marker.empty()) {
            c.text(r.markerX, r.y, l.rowH, FontRole::Grid, r.markerColor, r.marker, r.bold);
        }
        if (!r.name.empty()) {
            c.text(r.nameX, r.y, l.rowH, FontRole::Grid, r.nameColor, r.name, r.bold);
        }
        if (!r.meta.empty()) {
            c.text(r.metaX, r.y, l.rowH, FontRole::Small, r.metaColor, r.meta);
        }
        if (r.dirty) {
            c.text(r.dirtyX, r.y, l.rowH, FontRole::Small, r.dirtyColor, "[+]");
        }
    }
}

namespace {

std::string lowerAscii(std::string s) {
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// Opens every folder around item `i` so it shows.
void reveal(TreeView& t, int i) {
    for (int p = parentOf(t, i); p >= 0; p = parentOf(t, p)) {
        t.items[static_cast<std::size_t>(p)].open = true;
    }
}

// The next match after `from` (or before it, backwards), wrapping; -1 if none.
int nextMatch(const TreeView& t, int from, bool forward, bool includeFrom) {
    const auto hits = treeSearch(t, t.search);
    if (hits.empty()) {
        return -1;
    }
    if (forward) {
        for (int h : hits) {
            if (h > from || (includeFrom && h == from)) {
                return h;
            }
        }
        return hits.front();
    }
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (*it < from || (includeFrom && *it == from)) {
            return *it;
        }
    }
    return hits.back();
}

} // namespace

std::vector<int> treeSearch(const TreeView& t, const std::string& pattern) {
    std::vector<int> out;
    if (pattern.empty()) {
        return out;
    }
    const std::string p = lowerAscii(pattern);
    for (int i = 0; i < count(t); ++i) {
        if (lowerAscii(t.items[static_cast<std::size_t>(i)].name).find(p) != std::string::npos) {
            out.push_back(i);
        }
    }
    return out;
}

TreeKeyResult treeViewKey(TreeView& t, const KeyEvent& ev) {
    TreeKeyResult res;
    if (t.items.empty()) {
        return res;
    }
    const bool plain = ev.mods == ModNone;
    if (t.searching) { // typing the pattern: the cursor follows the first match
        res.handled = true;
        if (ev.mods == ModNone && ev.key == key::kEscape) {
            t.searching = false;
            t.cursor = t.searchFrom;
            return res;
        }
        if (ev.mods == ModNone && ev.key == key::kEnter) {
            t.searching = false;
            res.notFound = !t.search.empty() && treeSearch(t, t.search).empty();
            return res;
        }
        if (ev.mods == ModNone && ev.key == key::kBackspace) {
            if (t.search.empty()) {
                t.searching = false;
                t.cursor = t.searchFrom;
                return res;
            }
            while (!t.search.empty() && (static_cast<unsigned char>(t.search.back()) & 0xC0) == 0x80) {
                t.search.pop_back();
            }
            if (!t.search.empty()) {
                t.search.pop_back();
            }
        } else if (plain && ev.key >= 0x20 && ev.key < key::kNamed) {
            appendUtf8(t.search, ev.key);
        } else {
            return res;
        }
        const int hit = t.search.empty() ? -1 : nextMatch(t, t.searchFrom, true, true);
        if (hit >= 0) {
            reveal(t, hit);
            t.cursor = hit;
        } else {
            t.cursor = t.searchFrom;
        }
        return res;
    }
    const bool g = t.pendingG, z = t.pendingZ;
    t.pendingG = t.pendingZ = false;
    const auto vis = treeVisibleItems(t);
    const int cur = visibleAnchor(t, t.cursor);
    const auto pos = static_cast<int>(std::find(vis.begin(), vis.end(), cur) - vis.begin());
    const int last = static_cast<int>(vis.size()) - 1;
    auto& item = t.items[static_cast<std::size_t>(cur)];
    res.handled = true;

    if (z) {
        if (plain && ev.key == U'a') {
            const int f = item.folder ? cur : parentOf(t, cur);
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
            while (parentOf(t, top) >= 0) {
                top = parentOf(t, top);
            }
            t.cursor = top;
        } else if (plain && ev.key == U'R') {
            for (auto& it : t.items) {
                if (it.folder) {
                    it.open = true;
                }
            }
            res.expandedAll = true;
        }
        return res; // z then anything else: both keys are taken
    }
    if (plain && ev.key == U'z') {
        t.pendingZ = true;
    } else if (plain && ev.key == U'/') {
        t.searching = true;
        t.search.clear();
        t.searchFrom = cur;
    } else if (plain && (ev.key == U'n' || ev.key == U'N')) {
        const int hit = t.search.empty() ? -1 : nextMatch(t, cur, ev.key == U'n', false);
        if (hit < 0) {
            res.notFound = true;
        } else {
            reveal(t, hit);
            t.cursor = hit;
        }
    } else if (plain && ev.key == U'-') {
        if (const int p = parentOf(t, cur); p >= 0) {
            t.cursor = p;
        }
    } else if (plain && (ev.key == U'j' || ev.key == key::kDown)) {
        t.cursor = vis[static_cast<std::size_t>(std::min(pos + 1, last))];
    } else if (plain && (ev.key == U'k' || ev.key == key::kUp)) {
        t.cursor = vis[static_cast<std::size_t>(std::max(pos - 1, 0))];
    } else if (plain && ev.key == U'G') {
        t.cursor = vis.back();
    } else if (plain && ev.key == U'g') {
        if (g) {
            t.cursor = vis.front();
        } else {
            t.pendingG = true;
        }
    } else if (plain && (ev.key == U'l' || ev.key == key::kRight)) {
        t.cursor = cur;
        if (item.folder && !item.open) {
            item.open = true;
        } else if (item.folder && cur + 1 < count(t) &&
                   t.items[static_cast<std::size_t>(cur + 1)].depth > item.depth) {
            t.cursor = cur + 1;
        }
    } else if (plain && (ev.key == U'h' || ev.key == key::kLeft)) {
        t.cursor = cur;
        if (item.folder && item.open) {
            item.open = false;
        } else if (const int p = parentOf(t, cur); p >= 0) {
            t.cursor = p;
        }
    } else if (plain && ev.key == key::kEnter) {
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
