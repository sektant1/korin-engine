#include "korin/ui/which_key.h"

#include "korin/ui/key_notation.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

std::vector<WhichKeyItem>
whichKeyItems(const Keymap& map, const std::vector<KeyEvent>& prefix, const WhichKeyGroups& groups) {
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
        item.key = keyNotation(key);
        if (n.action && (!n.action->desc.empty() || !n.action->fn)) {
            item.label = !n.action->desc.empty() ? n.action->desc : keysNotation(n.action->keys);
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
layoutWhichKey(const WhichKey& wk, Rect anchor, Rect screen, const Theme& th, const CellMetrics& m) {
    WhichKeyLayout l;
    if (!wk.open) {
        return l;
    }
    const int adv = std::max(1, m.cellW());
    const int sadv = std::max(1, m.small.advance);
    const int cellH = std::max(1, m.cellH());
    const int border = m.px(th.lines.border);
    const int padX = m.px(th.spacing.s3);
    const int gap = m.px(th.spacing.s2);    // key -> label
    const int colGap = m.px(th.spacing.s6); // between columns
    const int gridPadY = m.px(th.spacing.s2);
    const int barPadY = m.px(th.spacing.s1);
    const int smallH = m.small.lineH;
    l.textH = cellH;

    // Column width: the 6-cell key column, the gap and the longest label, at least 22 cells.
    int labelCols = 1;
    for (const auto& it : wk.items) {
        labelCols = std::max(labelCols, codepointCount(it.label));
    }
    const int colW = std::max(kWhichKeyMinColumnCols * adv, kWhichKeyKeyCols * adv + gap + labelCols * adv);
    const int maxInner = std::min(kWhichKeyMaxCols * adv, screen.w - 2 * border - 2 * padX);
    const int n = static_cast<int>(wk.items.size());
    int columns = std::max(1, std::min(n, (maxInner + colGap) / (colW + colGap)));
    const int fixedH = 2 * border + (smallH + 2 * barPadY) + border /* title rule */ + 2 * gridPadY +
                       border /* foot rule */ + (smallH + 2 * barPadY);
    const int maxRows = std::max(1, (screen.h - fixedH) / cellH);
    int rows = (n + columns - 1) / std::max(1, columns);
    rows = std::clamp(rows, 1, maxRows);
    const int innerW =
        std::max(kWhichKeyMinCols * adv, std::min(maxInner, columns * colW + (columns - 1) * colGap));
    const int w = innerW + 2 * padX + 2 * border;
    const int h = fixedH + rows * cellH;
    // Bottom right of the focused panel, s3 in from its edges, kept on screen.
    const int inset = m.px(th.spacing.s3);
    const int x = std::clamp(anchor.right() - inset - w, screen.x, std::max(screen.x, screen.right() - w));
    const int y = std::clamp(anchor.bottom() - inset - h, screen.y, std::max(screen.y, screen.bottom() - h));
    l.box = {x, y, w, h};

    const int ix = x + border + padX;
    const int iright = x + w - border - padX;
    l.titleBar = {x + border, y + border, w - 2 * border, smallH + 2 * barPadY + border};
    l.title.push_back({ix, ellipsize(wk.title, (iright - ix) / sadv / 2), Token::Text, true});
    if (!wk.prefixText.empty()) {
        l.title.push_back(
            {iright - codepointCount(wk.prefixText) * sadv, wk.prefixText, Token::Muted, false});
    }

    const int gridY = l.titleBar.bottom() + gridPadY;
    for (int i = 0; i < n && i < rows * columns; ++i) {
        const int col = i / rows, row = i % rows; // fill down, then the next column
        const auto& it = wk.items[static_cast<std::size_t>(i)];
        const int cx = ix + col * (colW + colGap);
        WhichKeyLayout::Cell cell;
        cell.y = gridY + row * cellH;
        const std::string key = ellipsize(it.key, kWhichKeyKeyCols);
        cell.key = {cx + (kWhichKeyKeyCols - codepointCount(key)) * adv, key, Token::Accent, false};
        const int room = (std::min(colW, iright - cx) - kWhichKeyKeyCols * adv - gap) / adv;
        cell.label = {cx + kWhichKeyKeyCols * adv + gap,
                      ellipsize(it.label, room),
                      it.group ? Token::Link : Token::Text,
                      false};
        l.cells.push_back(std::move(cell));
    }

    l.foot = {x + border, gridY + rows * cellH + gridPadY, w - 2 * border, border + smallH + 2 * barPadY};
    std::string foot = wk.prefix.size() > 1 ? "Esc close · BS up" : "Esc close";
    if (!wk.footExtra.empty()) {
        foot += " · " + wk.footExtra;
    }
    l.footRuns.push_back({ix, foot, Token::Muted, false});
    return l;
}

void drawWhichKey(Canvas& c, const WhichKeyLayout& l) {
    if (l.box.empty()) {
        return;
    }
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    const int border = m.px(th.lines.border);
    const int barPadY = m.px(th.spacing.s1);
    c.fill(l.box, Token::Chrome);
    c.outline(l.box, th.lines.border, Token::Line);
    // Title, then a solid rule under it.
    for (const auto& r : l.title) {
        c.text(r.x, l.titleBar.y + barPadY, m.small.lineH, FontRole::Small, r.color, r.text, r.bold);
    }
    c.fill({l.titleBar.x, l.titleBar.bottom() - border, l.titleBar.w, border}, Token::Line);
    for (const auto& cell : l.cells) {
        c.text(cell.key.x, cell.y, l.textH, FontRole::Grid, cell.key.color, cell.key.text);
        c.text(cell.label.x, cell.y, l.textH, FontRole::Grid, cell.label.color, cell.label.text);
    }
    // Foot: a dashed rule, then the keys.
    c.hline(l.foot.x, l.foot.y, l.foot.w, th.lines.separator, Token::Line, LineStyle::Dashed);
    for (const auto& r : l.footRuns) {
        c.text(r.x, l.foot.y + border + barPadY, m.small.lineH, FontRole::Small, r.color, r.text);
    }
}

} // namespace kr::ui
