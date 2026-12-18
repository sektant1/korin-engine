#include "korin/ui/key_help.h"

#include "korin/ui/draw_list.h"
#include "korin/ui/key_notation.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

std::vector<KeyHelpEntry> modal_input_builtin_keys() {
    return {
        {"n", ":", "open the command line"},
        {"n", "i", "insert mode"},
        {"n", "~ `", "toggle the console"},
        {"i", "<Esc>", "back to normal mode"},
        {"c", "<CR>", "run the command line"},
        {"c", "<Esc>", "cancel the command line"},
    };
}

std::vector<KeyHelpEntry> key_help_entries(ModalInput& input, std::vector<KeyHelpEntry> extra) {
    std::vector<KeyHelpEntry> out = std::move(extra);
    const std::pair<Mode, const char*> modes[] = {
        {Mode::normal, "n"}, {Mode::insert, "i"}, {Mode::command, "c"}};
    for (const auto& [mode, tag] : modes) {
        for (const auto& [lhs, action] : input.keymap(mode)->all()) {
            std::string desc = action.desc;
            if (desc.empty()) {
                desc = action.fn ? "<function>" : keys_notation(action.keys);
            }
            out.push_back({tag, keys_notation(lhs), std::move(desc)});
        }
    }
    auto rank = [](const std::string& m) { return m == "n" ? 0 : m == "i" ? 1 : 2; };
    // Within a mode: plain keys, then <C-x>, then <C-w> window keys, then the rest
    // (<leader> ones, <CR>...). Letters ignore case, lowercase first.
    const std::string leader = key_notation({input.options().leader});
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

KeyHelpLayout layout_key_help(const KeyHelp& h, Rect screen, const Theme& th, const CellMetrics& m) {
    KeyHelpLayout L;
    const int adv = std::max(1, m.cell_w());
    const int cell_h = std::max(1, m.cell_h());
    const int sadv = std::max(1, m.small.advance);
    const int border = m.px(th.lines.border);
    const int margin = m.px(th.spacing.s6);
    const int pad_x = m.px(th.spacing.s5);
    const int pad_y = m.px(th.spacing.s3);
    L.text_h = cell_h;

    int keys_cols = 1, desc_cols = 1;
    for (const auto& e : h.entries) {
        keys_cols = std::max(keys_cols, codepoint_count(e.keys));
        desc_cols = std::max(desc_cols, codepoint_count(e.desc));
    }
    keys_cols = std::min(keys_cols, kKeyHelpMaxKeyCols);
    const int mode_cols = 3; // "n" and two spaces
    const int gap_cols = 2;
    const std::string count = std::to_string(h.entries.size()) + " mappings · q close";

    // Width: the content, or the title if longer, capped to the screen.
    const int content_w = (mode_cols + keys_cols + gap_cols + desc_cols) * adv;
    const int title_w = (7 + 2) * sadv + codepoint_count(count) * sadv; // "keymaps" + gap
    const int want_w = 2 * border + 2 * pad_x + std::max(content_w, title_w);
    const int w = std::max(0, std::min(want_w, screen.w - 2 * margin));
    const int n = static_cast<int>(h.entries.size());
    const int fixed_h = 2 * border + cell_h + 2 * pad_y; // borders, title row, padding
    const int max_rows = std::max(0, (screen.h - 2 * margin - fixed_h) / cell_h);
    L.page_rows = std::min(std::max(1, n), max_rows);
    const int hgt = fixed_h + L.page_rows * cell_h;
    L.box = {screen.x + (screen.w - w) / 2, screen.y + (screen.h - hgt) / 2, w, hgt};
    L.title_bar = {L.box.x + border, L.box.y + border, std::max(0, w - 2 * border), cell_h};
    L.scroll = std::clamp(h.scroll, 0, std::max(0, n - L.page_rows));

    const int inner_x = L.box.x + border + pad_x;
    const int inner_right = L.box.right() - border - pad_x;
    const int cols = std::max(0, (inner_right - inner_x) / adv);

    // Title: "keymaps" bold on the left, the count on the right if it fits.
    L.title.push_back({inner_x, "keymaps", Token::muted, true});
    const int count_x = inner_right - codepoint_count(count) * sadv;
    if (count_x >= inner_x + 9 * sadv) {
        L.title.push_back({count_x, count, Token::muted, false});
    }

    const int top = L.title_bar.bottom() + pad_y;
    for (int i = 0; i < L.page_rows && L.scroll + i < n; ++i) {
        const auto& e = h.entries[static_cast<std::size_t>(L.scroll + i)];
        KeyHelpLayout::Row row{top + i * cell_h, {}};
        auto put = [&](int col, std::string text, int room, Token color) {
            room = std::min(room, cols - col);
            text = ellipsize(text, room);
            if (!text.empty()) {
                row.runs.push_back({inner_x + col * adv, std::move(text), color, false});
            }
        };
        put(0, e.mode, mode_cols - 1, Token::muted);
        put(mode_cols, e.keys, keys_cols, Token::text);
        put(mode_cols + keys_cols + gap_cols, e.desc, desc_cols, Token::muted);
        L.rows.push_back(std::move(row));
    }
    return L;
}

void draw_key_help(Canvas& c, const KeyHelpLayout& L) {
    if (L.box.empty()) {
        return;
    }
    c.fill(L.box, Token::chrome);
    c.fill(L.title_bar, Token::bar);
    c.outline(L.box, c.theme().lines.border, Token::line);
    for (const auto& r : L.title) {
        c.text(r.x, L.title_bar.y, L.title_bar.h, FontRole::small, r.color, r.text, r.bold);
    }
    for (const auto& row : L.rows) {
        for (const auto& r : row.runs) {
            c.text(r.x, row.y, L.text_h, FontRole::grid, r.color, r.text, r.bold);
        }
    }
}

bool key_help_key(KeyHelp& h, const KeyEvent& ev, const KeyHelpLayout& L) {
    if (!h.open) {
        return false;
    }
    const int n = static_cast<int>(h.entries.size());
    const int max_scroll = std::max(0, n - L.page_rows);
    const int half = std::max(1, L.page_rows / 2);
    const bool g = h.pending_g;
    h.pending_g = false;
    const bool plain = ev.mods == mod_none;
    int to = std::clamp(h.scroll, 0, max_scroll);
    if (plain && (ev.key == U'q' || ev.key == key::escape)) {
        h.open = false;
        return true;
    }
    if (plain && (ev.key == U'j' || ev.key == key::down)) {
        to += 1;
    } else if (plain && (ev.key == U'k' || ev.key == key::up)) {
        to -= 1;
    } else if (ev.ctrl_only() && ev.key == U'd') {
        to += half;
    } else if (ev.ctrl_only() && ev.key == U'u') {
        to -= half;
    } else if (plain && ev.key == U'G') {
        to = max_scroll;
    } else if (plain && ev.key == U'g') {
        if (g) {
            to = 0;
        } else {
            h.pending_g = true;
        }
    }
    h.scroll = std::clamp(to, 0, max_scroll);
    return true;
}

} // namespace kr::ui
