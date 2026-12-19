#include "korin/ui/key_help.h"

#include "korin/ui/draw_list.h"
#include "korin/ui/key_notation.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

std::vector<KeyHelpEntry> modalInputBuiltinKeys() {
    return {
        {"n", ":", "open the command line"},
        {"n", "i", "insert mode"},
        {"n", "~ `", "toggle the console"},
        {"i", "<Esc>", "back to normal mode"},
        {"c", "<CR>", "run the command line"},
        {"c", "<Esc>", "cancel the command line"},
    };
}

std::vector<KeyHelpEntry> keyHelpEntries(ModalInput& input, std::vector<KeyHelpEntry> extra) {
    std::vector<KeyHelpEntry> out = std::move(extra);
    const std::pair<Mode, const char*> modes[] = {
        {Mode::Normal, "n"}, {Mode::Insert, "i"}, {Mode::Command, "c"}};
    for (const auto& [mode, tag] : modes) {
        for (const auto& [lhs, action] : input.keymap(mode)->all()) {
            std::string desc = action.desc;
            if (desc.empty()) {
                desc = action.fn ? "<function>" : keysNotation(action.keys);
            }
            out.push_back({tag, keysNotation(lhs), std::move(desc)});
        }
    }
    auto rank = [](const std::string& m) { return m == "n" ? 0 : m == "i" ? 1 : 2; };
    // Within a mode: plain keys, then <C-x>, then <C-w> window keys, then the rest
    // (<leader> ones, <CR>...). Letters ignore case, lowercase first.
    const std::string leader = keyNotation({input.options().leader});
    auto family = [&](const std::string& k) {
        if (k.empty() || k[0] != '<' || k == "<lt>") {
            return 0;
        }
        if (k.starts_with("<C-w>")) {
            return 2;
        }
        if (k.starts_with("<C-") && k.find('>') == k.size() - 1) {
            return 1;
        }
        if (k.starts_with(leader)) {
            return 3;
        }
        return 4;
    };
    auto fold = [](std::string k) {
        for (auto& c : k) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return k;
    };
    std::stable_sort(out.begin(), out.end(), [&](const KeyHelpEntry& a, const KeyHelpEntry& b) {
        if (rank(a.mode) != rank(b.mode)) {
            return rank(a.mode) < rank(b.mode);
        }
        if (family(a.keys) != family(b.keys)) {
            return family(a.keys) < family(b.keys);
        }
        const auto fa = fold(a.keys), fb = fold(b.keys);
        if (fa != fb) {
            return fa < fb;
        }
        return a.keys > b.keys; // lowercase first
    });
    return out;
}

KeyHelpLayout layoutKeyHelp(const KeyHelp& h, Rect screen, const Theme& th, const CellMetrics& m) {
    KeyHelpLayout l;
    const int adv = std::max(1, m.cellW());
    const int cellH = std::max(1, m.cellH());
    const int sadv = std::max(1, m.small.advance);
    const int border = m.px(th.lines.border);
    const int margin = m.px(th.spacing.s6);
    const int padX = m.px(th.spacing.s5);
    const int padY = m.px(th.spacing.s3);
    l.textH = cellH;

    int keysCols = 1, descCols = 1;
    for (const auto& e : h.entries) {
        keysCols = std::max(keysCols, codepointCount(e.keys));
        descCols = std::max(descCols, codepointCount(e.desc));
    }
    keysCols = std::min(keysCols, kKeyHelpMaxKeyCols);
    const int modeCols = 3; // "n" and two spaces
    const int gapCols = 2;
    const std::string count = std::to_string(h.entries.size()) + " mappings · q close";

    // Width: the content, or the title if longer, capped to the screen.
    const int contentW = (modeCols + keysCols + gapCols + descCols) * adv;
    const int titleW = (7 + 2) * sadv + codepointCount(count) * sadv; // "keymaps" + gap
    const int wantW = 2 * border + 2 * padX + std::max(contentW, titleW);
    const int w = std::max(0, std::min(wantW, screen.w - 2 * margin));
    const int n = static_cast<int>(h.entries.size());
    const int fixedH = 2 * border + cellH + 2 * padY; // borders, title row, padding
    const int maxRows = std::max(0, (screen.h - 2 * margin - fixedH) / cellH);
    l.pageRows = std::min(std::max(1, n), maxRows);
    const int hgt = fixedH + l.pageRows * cellH;
    l.box = {screen.x + (screen.w - w) / 2, screen.y + (screen.h - hgt) / 2, w, hgt};
    l.titleBar = {l.box.x + border, l.box.y + border, std::max(0, w - 2 * border), cellH};
    l.scroll = std::clamp(h.scroll, 0, std::max(0, n - l.pageRows));

    const int innerX = l.box.x + border + padX;
    const int innerRight = l.box.right() - border - padX;
    const int cols = std::max(0, (innerRight - innerX) / adv);

    // Title: "keymaps" bold on the left, the count on the right if it fits.
    l.title.push_back({innerX, "keymaps", Token::Muted, true});
    const int countX = innerRight - codepointCount(count) * sadv;
    if (countX >= innerX + 9 * sadv) {
        l.title.push_back({countX, count, Token::Muted, false});
    }

    const int top = l.titleBar.bottom() + padY;
    for (int i = 0; i < l.pageRows && l.scroll + i < n; ++i) {
        const auto& e = h.entries[static_cast<std::size_t>(l.scroll + i)];
        KeyHelpLayout::Row row{top + i * cellH, {}};
        auto put = [&](int col, std::string text, int room, Token color) {
            room = std::min(room, cols - col);
            text = ellipsize(text, room);
            if (!text.empty()) {
                row.runs.push_back({innerX + col * adv, std::move(text), color, false});
            }
        };
        put(0, e.mode, modeCols - 1, Token::Muted);
        put(modeCols, e.keys, keysCols, Token::Text);
        put(modeCols + keysCols + gapCols, e.desc, descCols, Token::Muted);
        l.rows.push_back(std::move(row));
    }
    return l;
}

void drawKeyHelp(Canvas& c, const KeyHelpLayout& l) {
    if (l.box.empty()) {
        return;
    }
    c.fill(l.box, Token::Chrome);
    c.fill(l.titleBar, Token::Bar);
    c.outline(l.box, c.theme().lines.border, Token::Line);
    for (const auto& r : l.title) {
        c.text(r.x, l.titleBar.y, l.titleBar.h, FontRole::Small, r.color, r.text, r.bold);
    }
    for (const auto& row : l.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, l.textH, FontRole::Grid, r.color, r.text, r.bold);
        }
    }
}

bool keyHelpKey(KeyHelp& h, const KeyEvent& ev, const KeyHelpLayout& l) {
    if (!h.open) {
        return false;
    }
    const int n = static_cast<int>(h.entries.size());
    const int maxScroll = std::max(0, n - l.pageRows);
    const int half = std::max(1, l.pageRows / 2);
    const bool g = h.pendingG;
    h.pendingG = false;
    const bool plain = ev.mods == ModNone;
    int to = std::clamp(h.scroll, 0, maxScroll);
    if (plain && (ev.key == U'q' || ev.key == key::kEscape)) {
        h.open = false;
        return true;
    }
    if (plain && (ev.key == U'j' || ev.key == key::kDown)) {
        to += 1;
    } else if (plain && (ev.key == U'k' || ev.key == key::kUp)) {
        to -= 1;
    } else if (ev.ctrlOnly() && ev.key == U'd') {
        to += half;
    } else if (ev.ctrlOnly() && ev.key == U'u') {
        to -= half;
    } else if (plain && ev.key == U'G') {
        to = maxScroll;
    } else if (plain && ev.key == U'g') {
        if (g) {
            to = 0;
        } else {
            h.pendingG = true;
        }
    }
    h.scroll = std::clamp(to, 0, maxScroll);
    return true;
}

} // namespace kr::ui
