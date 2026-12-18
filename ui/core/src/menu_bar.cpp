#include "korin/ui/menu_bar.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

namespace {

bool contains(Rect r, int x, int y) {
    return x >= r.x && x < r.right() && y >= r.y && y < r.bottom();
}

char32_t lower(char32_t c) {
    return c < 0x80 ? static_cast<char32_t>(std::tolower(static_cast<int>(c))) : c;
}

char32_t first_char(const std::string& s) {
    std::size_t i = 0;
    return s.empty() ? 0 : lower(next_codepoint(s, i));
}

bool printable(char32_t k) {
    return k >= 0x20 && k < key::named && k != 0x7F;
}

// The command name at the start of a command line: "BuildGame! x" -> "BuildGame".
std::string_view command_name(std::string_view line) {
    while (!line.empty() && (line.front() == ' ' || line.front() == ':')) {
        line.remove_prefix(1);
    }
    std::size_t n = 0;
    while (n < line.size() && std::isalnum(static_cast<unsigned char>(line[n]))) {
        ++n;
    }
    return line.substr(0, n);
}

const Menu* open_menu(const MenuBar& bar, const MenuBarState& st) {
    if (st.open < 0 || st.open >= static_cast<int>(bar.menus.size())) {
        return nullptr;
    }
    return &bar.menus[static_cast<std::size_t>(st.open)];
}

bool selectable(const Menu& menu, int i) {
    return i >= 0 && i < static_cast<int>(menu.entries.size()) &&
           menu.entries[static_cast<std::size_t>(i)].selectable();
}

// Next selectable entry after `from` in direction `dir`, wrapping; -1 if none.
int step(const Menu& menu, int from, int dir) {
    const int n = static_cast<int>(menu.entries.size());
    if (n == 0) {
        return -1;
    }
    int i = from < 0 ? (dir > 0 ? -1 : n) : from;
    for (int k = 0; k < n; ++k) {
        i = ((i + dir) % n + n) % n;
        if (selectable(menu, i)) {
            return i;
        }
    }
    return -1;
}

MenuAction choose(const MenuBar& bar, MenuBarState& st, int entry) {
    const Menu* menu = open_menu(bar, st);
    if (!menu || !selectable(*menu, entry)) {
        return {true, {}};
    }
    std::string cmd = menu->entries[static_cast<std::size_t>(entry)].command;
    menu_bar_close(st);
    return {true, std::move(cmd)};
}

void switch_menu(const MenuBar& bar, MenuBarState& st, int dir) {
    const int n = static_cast<int>(bar.menus.size());
    if (n == 0) {
        return;
    }
    menu_bar_open(bar, st, ((st.open + dir) % n + n) % n);
}

} // namespace

// --- Model -------------------------------------------------------------------------------

Menu& MenuBar::menu(std::string_view label) {
    for (auto& m : menus) {
        if (m.label == label) {
            return m;
        }
    }
    menus.push_back({std::string(label), {}});
    return menus.back();
}

MenuEntry& MenuBar::add(std::string_view menu_label, MenuEntry entry) {
    auto& entries = menu(menu_label).entries;
    entries.push_back(std::move(entry));
    return entries.back();
}

MenuEntry& MenuBar::add_separator(std::string_view menu_label, const void* owner) {
    MenuEntry e = MenuEntry::rule();
    e.owner = owner;
    return add(menu_label, std::move(e));
}

bool MenuBar::remove(std::string_view menu_label, std::string_view label) {
    for (auto& m : menus) {
        if (m.label != menu_label) {
            continue;
        }
        const auto it = std::find_if(m.entries.begin(), m.entries.end(), [&](const MenuEntry& e) {
            return !e.separator && e.label == label;
        });
        if (it == m.entries.end()) {
            return false;
        }
        m.entries.erase(it);
        return true;
    }
    return false;
}

int MenuBar::remove_owned_by(const void* owner) {
    if (!owner) {
        return 0;
    }
    int removed = 0;
    for (auto it = menus.begin(); it != menus.end();) {
        const auto n = std::erase_if(it->entries, [&](const MenuEntry& e) { return e.owner == owner; });
        removed += static_cast<int>(n);
        if (n > 0 && it->entries.empty()) {
            it = menus.erase(it);
        } else {
            ++it;
        }
    }
    return removed;
}

void sync_menu_bar(MenuBar& bar, const CommandRegistry& registry) {
    for (auto& m : bar.menus) {
        for (auto& e : m.entries) {
            if (e.separator) {
                continue;
            }
            const auto name = command_name(e.command);
            e.enabled = !name.empty() && registry.find(name) != nullptr;
        }
    }
}

// --- Layout ------------------------------------------------------------------------------

int menu_bar_height(const Theme& theme, const CellMetrics& m) {
    const int one = m.px(theme.lines.border); // the design system's 1 px row padding
    return m.cell_h() + 4 * one + m.px(theme.lines.border);
}

int menu_key_index(const Menu& menu) {
    if (menu.key == 0) {
        return 0;
    }
    std::size_t i = 0;
    for (int n = 0; i < menu.label.size(); ++n) {
        if (lower(next_codepoint(menu.label, i)) == lower(menu.key)) {
            return n;
        }
    }
    return 0;
}

namespace {

void layout_popup(
    MenuBarLayout& L, const Menu& menu, int selected, Rect screen, const Theme& theme, const CellMetrics& m) {
    const int border = m.px(theme.lines.border);
    const int pad = m.px(theme.spacing.s3);
    const int adv = std::max(1, m.grid.advance);
    const int sep_h = 2 * m.px(theme.spacing.s2) + m.px(theme.lines.separator);

    bool toggles = false;
    int label_cols = 0, keys_cols = 0;
    for (const auto& e : menu.entries) {
        if (e.separator) {
            continue;
        }
        toggles = toggles || static_cast<bool>(e.checked);
        label_cols = std::max(label_cols, codepoint_count(e.label));
        keys_cols = std::max(keys_cols, codepoint_count(e.keys));
    }
    const int marker_cols = 2;              // "> "
    const int check_cols = toggles ? 4 : 0; // "[x] "
    const int keys_gap = keys_cols > 0 ? 2 : 0;
    const int cols = std::clamp(
        marker_cols + check_cols + label_cols + keys_gap + keys_cols, kMenuPopupMinCols, kMenuPopupMaxCols);
    const int max_keys = std::min(keys_cols, cols / 3);
    const int label_room = cols - marker_cols - check_cols - (max_keys > 0 ? keys_gap + max_keys : 0);

    const int w = cols * adv + 2 * pad + 2 * border;
    int x = L.area.x + m.px(theme.spacing.s5);
    if (L.popup_menu < static_cast<int>(L.items.size())) {
        x = L.items[static_cast<std::size_t>(L.popup_menu)].rect.x;
    }
    x = std::max(screen.x, std::min(x, screen.right() - w));
    const int top = L.area.bottom() - border; // shares the bar's bottom border
    const int limit = screen.bottom() - border;

    int y = top + border;
    for (std::size_t i = 0; i < menu.entries.size(); ++i) {
        const MenuEntry& e = menu.entries[i];
        const int h = e.separator ? sep_h : m.cell_h();
        if (y + h > limit) {
            break;
        }
        MenuPopupRow row;
        row.rect = {x + border, y, w - 2 * border, h};
        row.entry = static_cast<int>(i);
        row.separator = e.separator;
        if (!e.separator) {
            row.enabled = e.enabled;
            row.selected = static_cast<int>(i) == selected;
            std::string text = row.selected ? "> " : "  ";
            if (toggles) {
                text += !e.checked ? "    " : e.checked() ? "[x] " : "[ ] ";
            }
            text += ellipsize(e.label, label_room);
            row.text_x = row.rect.x + pad;
            row.text = std::move(text);
            if (max_keys > 0 && !e.keys.empty()) {
                row.keys = ellipsize(e.keys, max_keys);
                row.keys_x = row.rect.x + pad + (cols - codepoint_count(row.keys)) * adv;
            }
        }
        L.rows.push_back(std::move(row));
        y += h;
    }
    L.popup = {x, top, w, y + border - top};
}

} // namespace

MenuBarLayout layout_menu_bar(const MenuBar& bar,
                              const MenuBarState& state,
                              Rect area,
                              Rect screen,
                              const Theme& theme,
                              const CellMetrics& m) {
    MenuBarLayout L;
    L.area = area;
    const int border = m.px(theme.lines.border);
    const int one = m.px(theme.lines.border); // 1 px row padding, as in the design system
    const int bar_pad = m.px(theme.spacing.s2);
    const int pad = m.px(theme.spacing.s3);
    const int adv = std::max(1, m.grid.advance);
    L.bottom_border = {area.x, area.bottom() - border, area.w, border};
    const int row_y = area.y + one;
    const int row_h = m.cell_h() + 2 * one;
    L.text_y = row_y + one;
    L.text_h = m.cell_h();

    const int right = area.right() - bar_pad;
    L.name_x = area.x + bar_pad + pad;
    L.name = ellipsize(bar.name, std::max(0, (right - pad - L.name_x) / adv - 1));
    L.mark_x = L.name_x + codepoint_count(L.name) * adv;
    int x = L.mark_x + adv + pad + m.px(theme.spacing.s4);

    // The context label is kept only if it fits after every title.
    const std::string tagline = bar.tagline.empty() ? std::string() : "[" + bar.tagline + "]";
    const int tag_w = codepoint_count(tagline) * adv + 2 * pad;
    int items_end = x;
    for (const auto& menu : bar.menus) {
        items_end += 2 * pad + codepoint_count(menu.label) * adv;
    }
    if (!tagline.empty() && items_end + tag_w <= right) {
        L.tagline = tagline;
        L.tagline_x = right - tag_w + pad;
    }

    for (std::size_t i = 0; i < bar.menus.size(); ++i) {
        const Menu& menu = bar.menus[i];
        const int w = 2 * pad + codepoint_count(menu.label) * adv;
        if (x + w > right) {
            break;
        }
        MenuBarItem item;
        item.rect = {x, row_y, w, row_h};
        item.text_x = x + pad;
        // Split the label around its key letter.
        const int k = menu_key_index(menu);
        std::size_t at = 0;
        for (int n = 0; n < k && at < menu.label.size(); ++n) {
            next_codepoint(menu.label, at);
        }
        std::size_t end = at;
        if (end < menu.label.size()) {
            next_codepoint(menu.label, end);
        }
        item.before = menu.label.substr(0, at);
        item.key = menu.label.substr(at, end - at);
        item.after = menu.label.substr(end);
        item.key_x = item.text_x + k * adv;
        const int idx = static_cast<int>(i);
        item.current = state.is_open() ? idx == state.open : idx == bar.current;
        item.hover = idx == state.hover && !item.current;
        if (item.current && !item.key.empty()) {
            const int base = L.text_y + m.grid.baseline_in(L.text_h);
            item.underline = {item.key_x, std::min(base + one, row_y + row_h - one), adv, one};
        }
        L.items.push_back(std::move(item));
        x += w;
    }

    if (const Menu* menu = open_menu(bar, state)) {
        L.popup_menu = state.open;
        layout_popup(L, *menu, state.selected, screen, theme, m);
    }
    return L;
}

void draw_menu_bar(Canvas& c, const MenuBarLayout& L) {
    c.fill(L.area, Token::chrome);
    c.fill(L.bottom_border, Token::line);
    c.text(L.name_x, L.text_y, L.text_h, FontRole::grid, Token::text, L.name, true);
    c.text(L.mark_x, L.text_y, L.text_h, FontRole::grid, Token::accent, "_", true);
    for (const auto& item : L.items) {
        if (item.current) {
            c.fill(item.rect, Token::line);
        } else if (item.hover) {
            c.fill(item.rect, Token::raised);
        }
        int x = c.text(item.text_x, L.text_y, L.text_h, FontRole::grid, Token::text, item.before);
        x = c.text(
            x, L.text_y, L.text_h, FontRole::grid, item.current ? Token::text : Token::accent, item.key);
        c.text(x, L.text_y, L.text_h, FontRole::grid, Token::text, item.after);
        if (!item.underline.empty()) {
            c.fill(item.underline, Token::text);
        }
    }
    if (!L.tagline.empty()) {
        c.text(L.tagline_x, L.text_y, L.text_h, FontRole::grid, Token::muted, L.tagline);
    }
}

void draw_menu_popup(Canvas& c, const MenuBarLayout& L) {
    if (L.popup_menu < 0 || L.popup.empty()) {
        return;
    }
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    c.fill(L.popup, Token::chrome);
    c.outline(L.popup, th.lines.border, Token::line);
    const int pad = m.px(th.spacing.s3);
    for (const auto& row : L.rows) {
        if (row.separator) {
            const int y = row.rect.y + m.px(th.spacing.s2);
            c.hline(row.rect.x + pad,
                    y,
                    row.rect.w - 2 * pad,
                    th.lines.separator,
                    Token::line,
                    LineStyle::dashed);
            continue;
        }
        if (row.selected) {
            c.fill(row.rect, Token::line);
        }
        c.text(row.text_x,
               row.rect.y,
               row.rect.h,
               FontRole::grid,
               row.enabled ? Token::text : Token::muted,
               row.text);
        if (!row.keys.empty()) {
            c.text(row.keys_x,
                   row.rect.y,
                   row.rect.h,
                   FontRole::grid,
                   row.selected ? Token::text : Token::muted,
                   row.keys);
        }
    }
}

int menu_bar_hit(const MenuBarLayout& L, int x, int y) {
    for (std::size_t i = 0; i < L.items.size(); ++i) {
        if (contains(L.items[i].rect, x, y)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int menu_popup_hit(const MenuBarLayout& L, int x, int y) {
    if (L.popup_menu < 0) {
        return -1;
    }
    for (const auto& row : L.rows) {
        if (contains(row.rect, x, y)) {
            return row.entry;
        }
    }
    return -1;
}

// --- Behaviour ---------------------------------------------------------------------------

void menu_bar_open(const MenuBar& bar, MenuBarState& st, int menu, bool select_first) {
    if (menu < 0 || menu >= static_cast<int>(bar.menus.size())) {
        return;
    }
    st.open = menu;
    st.selected = select_first ? step(bar.menus[static_cast<std::size_t>(menu)], -1, 1) : -1;
}

void menu_bar_close(MenuBarState& st) {
    st.open = -1;
    st.selected = -1;
}

int menu_bar_find(const MenuBar& bar, std::string_view prefix) {
    for (std::size_t i = 0; i < bar.menus.size(); ++i) {
        const std::string& l = bar.menus[i].label;
        if (l.size() >= prefix.size() &&
            std::equal(prefix.begin(), prefix.end(), l.begin(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            })) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int menu_bar_find_key(const MenuBar& bar, char32_t key) {
    for (std::size_t i = 0; i < bar.menus.size(); ++i) {
        const Menu& menu = bar.menus[i];
        std::size_t at = 0;
        for (int n = 0, k = menu_key_index(menu); n <= k && at < menu.label.size(); ++n) {
            const char32_t c = next_codepoint(menu.label, at);
            if (n == k && lower(c) == lower(key)) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

MenuAction menu_bar_key(const MenuBar& bar, MenuBarState& st, const KeyEvent& ev) {
    auto alt_menu = [&]() -> int {
        if (ev.mods != mod_alt || !printable(ev.key) || ev.key >= 0x80) {
            return -1;
        }
        return menu_bar_find_key(bar, ev.key);
    };
    const Menu* menu = open_menu(bar, st);
    if (!menu) {
        if (st.open >= 0) {
            menu_bar_close(st); // the menu went away under us
        }
        if (ev.key == key::f(10) && ev.mods == mod_none && !bar.menus.empty()) {
            menu_bar_open(bar, st, 0);
            return {true, {}};
        }
        if (const int i = alt_menu(); i >= 0) {
            menu_bar_open(bar, st, i);
            return {true, {}};
        }
        return {};
    }

    const char32_t k = ev.key;
    const bool plain = ev.mods == mod_none;
    if (k == key::escape || (plain && (k == U'q' || k == key::f(10)))) {
        menu_bar_close(st);
    } else if ((plain && (k == U'h' || k == key::left))) {
        switch_menu(bar, st, -1);
    } else if ((plain && (k == U'l' || k == key::right))) {
        switch_menu(bar, st, 1);
    } else if (const int i = alt_menu(); i >= 0) {
        menu_bar_open(bar, st, i);
    } else if ((plain && (k == U'j' || k == U'J' || k == key::down || k == key::tab)) ||
               (ev.mods == mod_shift && k == U'j') || (ev.ctrl_only() && k == U'n')) {
        st.selected = step(*menu, st.selected, 1);
    } else if ((plain && (k == U'k' || k == U'K' || k == key::up)) ||
               (ev.mods == mod_shift && (k == key::tab || k == U'k')) || (ev.ctrl_only() && k == U'p')) {
        st.selected = step(*menu, st.selected, -1);
    } else if (plain && (k == key::enter || k == U' ')) {
        return choose(bar, st, st.selected);
    } else if ((plain || ev.mods == mod_shift) && printable(k)) {
        // Mnemonic: entries whose label starts with the letter.
        std::vector<int> hits;
        for (std::size_t e = 0; e < menu->entries.size(); ++e) {
            if (selectable(*menu, static_cast<int>(e)) && first_char(menu->entries[e].label) == lower(k)) {
                hits.push_back(static_cast<int>(e));
            }
        }
        if (hits.size() == 1) {
            return choose(bar, st, hits.front());
        }
        if (!hits.empty()) {
            const auto next = std::upper_bound(hits.begin(), hits.end(), st.selected);
            st.selected = next == hits.end() ? hits.front() : *next;
        }
    }
    return {true, {}};
}

MenuAction
menu_bar_mouse(const MenuBar& bar, MenuBarState& st, const MenuBarLayout& L, const MouseEvent& ev) {
    const int title = menu_bar_hit(L, ev.x, ev.y);
    const bool fresh = st.is_open() && L.popup_menu == st.open; // layout shows this menu
    const bool in_bar = contains(L.area, ev.x, ev.y);
    const bool in_popup = fresh && contains(L.popup, ev.x, ev.y);
    const int row = fresh ? menu_popup_hit(L, ev.x, ev.y) : -1;
    const Menu* menu = open_menu(bar, st);

    switch (ev.kind) {
    case MouseEvent::Kind::move:
        st.hover = title;
        if (st.is_open() && title >= 0 && title != st.open) {
            menu_bar_open(bar, st, title, false);
        } else if (in_popup && menu && selectable(*menu, row)) {
            st.selected = row;
        }
        return {in_bar || in_popup, {}};
    case MouseEvent::Kind::down:
        if (title >= 0 && ev.button == MouseButton::left) {
            if (st.open == title) {
                menu_bar_close(st);
            } else {
                menu_bar_open(bar, st, title, false);
            }
            return {true, {}};
        }
        if (in_popup) {
            return {true, {}};
        }
        if (st.is_open()) {
            menu_bar_close(st);
            return {true, {}};
        }
        return {in_bar, {}};
    case MouseEvent::Kind::up:
        if (in_popup && ev.button == MouseButton::left && menu && selectable(*menu, row)) {
            return choose(bar, st, row);
        }
        return {in_bar || in_popup, {}};
    case MouseEvent::Kind::wheel:
        return {in_bar || in_popup || st.is_open(), {}};
    }
    return {};
}

} // namespace kr::ui
