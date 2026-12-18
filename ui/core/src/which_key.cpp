#include "korin/ui/which_key.h"

#include "korin/ui/key_notation.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

std::vector<WhichKeyItem>
which_key_items(const Keymap& map, const std::vector<KeyEvent>& prefix, const WhichKeyGroups& groups) {
    struct Next {
        const KeyAction* action = nullptr;
        int longer = 0;
    };

    std::map<KeyEvent, Next, KeyOrder> next;
    for (const auto& [lhs, action] : map.all()) {
        if (lhs.size() <= prefix.size() || !std::equal(prefix.begin(), prefix.end(), lhs.begin())) {
            continue;
        }
        Next& n = next[lhs[prefix.size()]];
        if (lhs.size() == prefix.size() + 1) {
            n.action = &action;
        } else {
            ++n.longer;
        }
    }
    std::vector<WhichKeyItem> out;
    for (const auto& [key, n] : next) {
        WhichKeyItem item;
        item.key = key_notation(key);
        if (n.action && (!n.action->desc.empty() || !n.action->fn)) {
            item.label = !n.action->desc.empty() ? n.action->desc : keys_notation(n.action->keys);
        } else if (n.longer > 0) {
            item.group = true;
            auto seq = prefix;
            seq.push_back(key);
            const auto g = groups.find(seq);
            item.label =
                "+" + (g != groups.end() ? g->second
                                         : std::to_string(n.longer) + (n.longer == 1 ? " key" : " keys"));
        } else {
            continue; // a callback with no description: nothing to say about it
        }
        out.push_back(std::move(item));
    }
    // Case-insensitive, lowercase first (b before B before c), named keys last.
    std::stable_sort(out.begin(), out.end(), [](const WhichKeyItem& a, const WhichKeyItem& b) {
        const bool na = a.key.size() > 1, nb = b.key.size() > 1;
        if (na != nb) {
            return nb;
        }
        std::string la = a.key, lb = b.key;
        for (auto& c : la) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        for (auto& c : lb) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (la != lb) {
            return la < lb;
        }
        return a.key > b.key; // 'b' (0x62) before 'B' (0x42)
    });
    return out;
}

WhichKeyLayout
layout_which_key(const WhichKey& wk, Rect anchor, Rect screen, const Theme& th, const CellMetrics& m) {
    WhichKeyLayout L;
    if (!wk.open) {
        return L;
    }
    const int adv = std::max(1, m.cell_w());
    const int sadv = std::max(1, m.small.advance);
    const int cell_h = std::max(1, m.cell_h());
    const int border = m.px(th.lines.border);
    const int pad_x = m.px(th.spacing.s3);
    const int gap = m.px(th.spacing.s2);     // key -> label
    const int col_gap = m.px(th.spacing.s6); // between columns
    const int grid_pad_y = m.px(th.spacing.s2);
    const int bar_pad_y = m.px(th.spacing.s1);
    const int small_h = m.small.line_h;
    L.text_h = cell_h;

    // Column width: the 6-cell key column, the gap and the longest label, at least 22 cells.
    int label_cols = 1;
    for (const auto& it : wk.items) {
        label_cols = std::max(label_cols, codepoint_count(it.label));
    }
    const int col_w = std::max(kWhichKeyMinColumnCols * adv, kWhichKeyKeyCols * adv + gap + label_cols * adv);
    const int max_inner = std::min(kWhichKeyMaxCols * adv, screen.w - 2 * border - 2 * pad_x);
    const int n = static_cast<int>(wk.items.size());
    int columns = std::max(1, std::min(n, (max_inner + col_gap) / (col_w + col_gap)));
    const int fixed_h = 2 * border + (small_h + 2 * bar_pad_y) + border /* title rule */ + 2 * grid_pad_y +
                        border /* foot rule */ + (small_h + 2 * bar_pad_y);
    const int max_rows = std::max(1, (screen.h - fixed_h) / cell_h);
    int rows = (n + columns - 1) / std::max(1, columns);
    rows = std::clamp(rows, 1, max_rows);
    const int inner_w =
        std::max(kWhichKeyMinCols * adv, std::min(max_inner, columns * col_w + (columns - 1) * col_gap));
    const int w = inner_w + 2 * pad_x + 2 * border;
    const int h = fixed_h + rows * cell_h;
    // Bottom right of the focused panel, s3 in from its edges, kept on screen.
    const int inset = m.px(th.spacing.s3);
    const int x = std::clamp(anchor.right() - inset - w, screen.x, std::max(screen.x, screen.right() - w));
    const int y = std::clamp(anchor.bottom() - inset - h, screen.y, std::max(screen.y, screen.bottom() - h));
    L.box = {x, y, w, h};

    const int ix = x + border + pad_x;
    const int iright = x + w - border - pad_x;
    L.title_bar = {x + border, y + border, w - 2 * border, small_h + 2 * bar_pad_y + border};
    L.title.push_back({ix, ellipsize(wk.title, (iright - ix) / sadv / 2), Token::text, true});
    if (!wk.prefix_text.empty()) {
        L.title.push_back(
            {iright - codepoint_count(wk.prefix_text) * sadv, wk.prefix_text, Token::muted, false});
    }

    const int grid_y = L.title_bar.bottom() + grid_pad_y;
    for (int i = 0; i < n && i < rows * columns; ++i) {
        const int col = i / rows, row = i % rows; // fill down, then the next column
        const auto& it = wk.items[static_cast<std::size_t>(i)];
        const int cx = ix + col * (col_w + col_gap);
        WhichKeyLayout::Cell cell;
        cell.y = grid_y + row * cell_h;
        const std::string key = ellipsize(it.key, kWhichKeyKeyCols);
        cell.key = {cx + (kWhichKeyKeyCols - codepoint_count(key)) * adv, key, Token::accent, false};
        const int room = (std::min(col_w, iright - cx) - kWhichKeyKeyCols * adv - gap) / adv;
        cell.label = {cx + kWhichKeyKeyCols * adv + gap,
                      ellipsize(it.label, room),
                      it.group ? Token::link : Token::text,
                      false};
        L.cells.push_back(std::move(cell));
    }

    L.foot = {
        x + border, grid_y + rows * cell_h + grid_pad_y, w - 2 * border, border + small_h + 2 * bar_pad_y};
    std::string foot = wk.prefix.size() > 1 ? "Esc close · BS up" : "Esc close";
    if (!wk.foot_extra.empty()) {
        foot += " · " + wk.foot_extra;
    }
    L.foot_runs.push_back({ix, foot, Token::muted, false});
    return L;
}

void draw_which_key(Canvas& c, const WhichKeyLayout& L) {
    if (L.box.empty()) {
        return;
    }
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    const int border = m.px(th.lines.border);
    const int bar_pad_y = m.px(th.spacing.s1);
    c.fill(L.box, Token::chrome);
    c.outline(L.box, th.lines.border, Token::line);
    // Title, then a solid rule under it.
    for (const auto& r : L.title) {
        c.text(r.x, L.title_bar.y + bar_pad_y, m.small.line_h, FontRole::small, r.color, r.text, r.bold);
    }
    c.fill({L.title_bar.x, L.title_bar.bottom() - border, L.title_bar.w, border}, Token::line);
    for (const auto& cell : L.cells) {
        c.text(cell.key.x, cell.y, L.text_h, FontRole::grid, cell.key.color, cell.key.text);
        c.text(cell.label.x, cell.y, L.text_h, FontRole::grid, cell.label.color, cell.label.text);
    }
    // Foot: a dashed rule, then the keys.
    c.hline(L.foot.x, L.foot.y, L.foot.w, th.lines.separator, Token::line, LineStyle::dashed);
    for (const auto& r : L.foot_runs) {
        c.text(r.x, L.foot.y + border + bar_pad_y, m.small.line_h, FontRole::small, r.color, r.text);
    }
}

} // namespace kr::ui
