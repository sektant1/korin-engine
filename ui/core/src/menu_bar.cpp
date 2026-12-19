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

char32_t firstChar(const std::string& s) {
    std::size_t i = 0;
    return s.empty() ? 0 : lower(nextCodepoint(s, i));
}

bool printable(char32_t k) {
    return k >= 0x20 && k < key::kNamed && k != 0x7F;
}

// The command name at the start of a command line: "BuildGame! x" -> "BuildGame".
std::string_view commandName(std::string_view line) {
    while (!line.empty() && (line.front() == ' ' || line.front() == ':')) {
        line.remove_prefix(1);
    }
    std::size_t n = 0;
    while (n < line.size() && std::isalnum(static_cast<unsigned char>(line[n]))) {
        ++n;
    }
    return line.substr(0, n);
}

const Menu* openMenu(const MenuBar& bar, const MenuBarState& st) {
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
    const Menu* menu = openMenu(bar, st);
    if (!menu || !selectable(*menu, entry)) {
        return {true, {}};
    }
    std::string cmd = menu->entries[static_cast<std::size_t>(entry)].command;
    menuBarClose(st);
    return {true, std::move(cmd)};
}

void switchMenu(const MenuBar& bar, MenuBarState& st, int dir) {
    const int n = static_cast<int>(bar.menus.size());
    if (n == 0) {
        return;
    }
    menuBarOpen(bar, st, ((st.open + dir) % n + n) % n);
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

MenuEntry& MenuBar::add(std::string_view menuLabel, MenuEntry entry) {
    auto& entries = menu(menuLabel).entries;
    entries.push_back(std::move(entry));
    return entries.back();
}

MenuEntry& MenuBar::addSeparator(std::string_view menuLabel, const void* owner) {
    MenuEntry e = MenuEntry::rule();
    e.owner = owner;
    return add(menuLabel, std::move(e));
}

bool MenuBar::remove(std::string_view menuLabel, std::string_view label) {
    for (auto& m : menus) {
        if (m.label != menuLabel) {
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

int MenuBar::removeOwnedBy(const void* owner) {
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

void syncMenuBar(MenuBar& bar, const CommandRegistry& registry) {
    for (auto& m : bar.menus) {
        for (auto& e : m.entries) {
            if (e.separator) {
                continue;
            }
            const auto name = commandName(e.command);
            e.enabled = !name.empty() && registry.find(name) != nullptr;
        }
    }
}

// --- Layout ------------------------------------------------------------------------------

int menuBarHeight(const Theme& theme, const CellMetrics& m) {
    const int one = m.px(theme.lines.border); // the design system's 1 px row padding
    return m.cellH() + 4 * one + m.px(theme.lines.border);
}

int menuKeyIndex(const Menu& menu) {
    if (menu.key == 0) {
        return 0;
    }
    std::size_t i = 0;
    for (int n = 0; i < menu.label.size(); ++n) {
        if (lower(nextCodepoint(menu.label, i)) == lower(menu.key)) {
            return n;
        }
    }
    return 0;
}

namespace {

void layoutPopup(
    MenuBarLayout& l, const Menu& menu, int selected, Rect screen, const Theme& theme, const CellMetrics& m) {
    const int border = m.px(theme.lines.border);
    const int pad = m.px(theme.spacing.s3);
    const int adv = std::max(1, m.grid.advance);
    const int sepH = 2 * m.px(theme.spacing.s2) + m.px(theme.lines.separator);

    bool toggles = false;
    int labelCols = 0, keysCols = 0;
    for (const auto& e : menu.entries) {
        if (e.separator) {
            continue;
        }
        toggles = toggles || static_cast<bool>(e.checked);
        labelCols = std::max(labelCols, codepointCount(e.label));
        keysCols = std::max(keysCols, codepointCount(e.keys));
    }
    const int markerCols = 2;              // "> "
    const int checkCols = toggles ? 4 : 0; // "[x] "
    const int keysGap = keysCols > 0 ? 2 : 0;
    const int cols = std::clamp(
        markerCols + checkCols + labelCols + keysGap + keysCols, kMenuPopupMinCols, kMenuPopupMaxCols);
    const int maxKeys = std::min(keysCols, cols / 3);
    const int labelRoom = cols - markerCols - checkCols - (maxKeys > 0 ? keysGap + maxKeys : 0);

    const int w = cols * adv + 2 * pad + 2 * border;
    int x = l.area.x + m.px(theme.spacing.s5);
    if (l.popupMenu < static_cast<int>(l.items.size())) {
        x = l.items[static_cast<std::size_t>(l.popupMenu)].rect.x;
    }
    x = std::max(screen.x, std::min(x, screen.right() - w));
    const int top = l.area.bottom() - border; // shares the bar's bottom border
    const int limit = screen.bottom() - border;

    int y = top + border;
    for (std::size_t i = 0; i < menu.entries.size(); ++i) {
        const MenuEntry& e = menu.entries[i];
        const int h = e.separator ? sepH : m.cellH();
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
            text += ellipsize(e.label, labelRoom);
            row.textX = row.rect.x + pad;
            row.text = std::move(text);
            if (maxKeys > 0 && !e.keys.empty()) {
                row.keys = ellipsize(e.keys, maxKeys);
                row.keysX = row.rect.x + pad + (cols - codepointCount(row.keys)) * adv;
            }
        }
        l.rows.push_back(std::move(row));
        y += h;
    }
    l.popup = {x, top, w, y + border - top};
}

} // namespace

MenuBarLayout layoutMenuBar(const MenuBar& bar,
                            const MenuBarState& state,
                            Rect area,
                            Rect screen,
                            const Theme& theme,
                            const CellMetrics& m) {
    MenuBarLayout l;
    l.area = area;
    const int border = m.px(theme.lines.border);
    const int one = m.px(theme.lines.border); // 1 px row padding, as in the design system
    const int barPad = m.px(theme.spacing.s2);
    const int pad = m.px(theme.spacing.s3);
    const int adv = std::max(1, m.grid.advance);
    l.bottomBorder = {area.x, area.bottom() - border, area.w, border};
    const int rowY = area.y + one;
    const int rowH = m.cellH() + 2 * one;
    l.textY = rowY + one;
    l.textH = m.cellH();

    const int right = area.right() - barPad;
    l.nameX = area.x + barPad + pad;
    l.name = ellipsize(bar.name, std::max(0, (right - pad - l.nameX) / adv - 1));
    l.markX = l.nameX + codepointCount(l.name) * adv;
    int x = l.markX + adv + pad + m.px(theme.spacing.s4);

    // The context label is kept only if it fits after every title.
    const std::string tagline = bar.tagline.empty() ? std::string() : "[" + bar.tagline + "]";
    const int tagW = codepointCount(tagline) * adv + 2 * pad;
    int itemsEnd = x;
    for (const auto& menu : bar.menus) {
        itemsEnd += 2 * pad + codepointCount(menu.label) * adv;
    }
    if (!tagline.empty() && itemsEnd + tagW <= right) {
        l.tagline = tagline;
        l.taglineX = right - tagW + pad;
    }

    for (std::size_t i = 0; i < bar.menus.size(); ++i) {
        const Menu& menu = bar.menus[i];
        const int w = 2 * pad + codepointCount(menu.label) * adv;
        if (x + w > right) {
            break;
        }
        MenuBarItem item;
        item.rect = {x, rowY, w, rowH};
        item.textX = x + pad;
        // Split the label around its key letter.
        const int k = menuKeyIndex(menu);
        std::size_t at = 0;
        for (int n = 0; n < k && at < menu.label.size(); ++n) {
            nextCodepoint(menu.label, at);
        }
        std::size_t end = at;
        if (end < menu.label.size()) {
            nextCodepoint(menu.label, end);
        }
        item.before = menu.label.substr(0, at);
        item.key = menu.label.substr(at, end - at);
        item.after = menu.label.substr(end);
        item.keyX = item.textX + k * adv;
        const int idx = static_cast<int>(i);
        item.current = state.isOpen() ? idx == state.open : idx == bar.current;
        item.hover = idx == state.hover && !item.current;
        if (item.current && !item.key.empty()) {
            const int base = l.textY + m.grid.baselineIn(l.textH);
            item.underline = {item.keyX, std::min(base + one, rowY + rowH - one), adv, one};
        }
        l.items.push_back(std::move(item));
        x += w;
    }

    if (const Menu* menu = openMenu(bar, state)) {
        l.popupMenu = state.open;
        layoutPopup(l, *menu, state.selected, screen, theme, m);
    }
    return l;
}

void drawMenuBar(Canvas& c, const MenuBarLayout& l) {
    c.fill(l.area, Token::Chrome);
    c.fill(l.bottomBorder, Token::Line);
    c.text(l.nameX, l.textY, l.textH, FontRole::Grid, Token::Text, l.name, true);
    c.text(l.markX, l.textY, l.textH, FontRole::Grid, Token::Accent, "_", true);
    for (const auto& item : l.items) {
        if (item.current) {
            c.fill(item.rect, Token::Line);
        } else if (item.hover) {
            c.fill(item.rect, Token::Raised);
        }
        int x = c.text(item.textX, l.textY, l.textH, FontRole::Grid, Token::Text, item.before);
        x = c.text(x, l.textY, l.textH, FontRole::Grid, item.current ? Token::Text : Token::Accent, item.key);
        c.text(x, l.textY, l.textH, FontRole::Grid, Token::Text, item.after);
        if (!item.underline.empty()) {
            c.fill(item.underline, Token::Text);
        }
    }
    if (!l.tagline.empty()) {
        c.text(l.taglineX, l.textY, l.textH, FontRole::Grid, Token::Muted, l.tagline);
    }
}

void drawMenuPopup(Canvas& c, const MenuBarLayout& l) {
    if (l.popupMenu < 0 || l.popup.empty()) {
        return;
    }
    const Theme& th = c.theme();
    const CellMetrics& m = c.metrics();
    c.fill(l.popup, Token::Chrome);
    c.outline(l.popup, th.lines.border, Token::Line);
    const int pad = m.px(th.spacing.s3);
    for (const auto& row : l.rows) {
        if (row.separator) {
            const int y = row.rect.y + m.px(th.spacing.s2);
            c.hline(row.rect.x + pad,
                    y,
                    row.rect.w - 2 * pad,
                    th.lines.separator,
                    Token::Line,
                    LineStyle::Dashed);
            continue;
        }
        if (row.selected) {
            c.fill(row.rect, Token::Line);
        }
        c.text(row.textX,
               row.rect.y,
               row.rect.h,
               FontRole::Grid,
               row.enabled ? Token::Text : Token::Muted,
               row.text);
        if (!row.keys.empty()) {
            c.text(row.keysX,
                   row.rect.y,
                   row.rect.h,
                   FontRole::Grid,
                   row.selected ? Token::Text : Token::Muted,
                   row.keys);
        }
    }
}

int menuBarHit(const MenuBarLayout& l, int x, int y) {
    for (std::size_t i = 0; i < l.items.size(); ++i) {
        if (contains(l.items[i].rect, x, y)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int menuPopupHit(const MenuBarLayout& l, int x, int y) {
    if (l.popupMenu < 0) {
        return -1;
    }
    for (const auto& row : l.rows) {
        if (contains(row.rect, x, y)) {
            return row.entry;
        }
    }
    return -1;
}

// --- Behaviour ---------------------------------------------------------------------------

void menuBarOpen(const MenuBar& bar, MenuBarState& st, int menu, bool selectFirst) {
    if (menu < 0 || menu >= static_cast<int>(bar.menus.size())) {
        return;
    }
    st.open = menu;
    st.selected = selectFirst ? step(bar.menus[static_cast<std::size_t>(menu)], -1, 1) : -1;
}

void menuBarClose(MenuBarState& st) {
    st.open = -1;
    st.selected = -1;
}

int menuBarFind(const MenuBar& bar, std::string_view prefix) {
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

int menuBarFindKey(const MenuBar& bar, char32_t key) {
    for (std::size_t i = 0; i < bar.menus.size(); ++i) {
        const Menu& menu = bar.menus[i];
        std::size_t at = 0;
        for (int n = 0, k = menuKeyIndex(menu); n <= k && at < menu.label.size(); ++n) {
            const char32_t c = nextCodepoint(menu.label, at);
            if (n == k && lower(c) == lower(key)) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

MenuAction menuBarKey(const MenuBar& bar, MenuBarState& st, const KeyEvent& ev) {
    auto altMenu = [&]() -> int {
        if (ev.mods != ModAlt || !printable(ev.key) || ev.key >= 0x80) {
            return -1;
        }
        return menuBarFindKey(bar, ev.key);
    };
    const Menu* menu = openMenu(bar, st);
    if (!menu) {
        if (st.open >= 0) {
            menuBarClose(st); // the menu went away under us
        }
        if (ev.key == key::f(10) && ev.mods == ModNone && !bar.menus.empty()) {
            menuBarOpen(bar, st, 0);
            return {true, {}};
        }
        if (const int i = altMenu(); i >= 0) {
            menuBarOpen(bar, st, i);
            return {true, {}};
        }
        return {};
    }

    const char32_t k = ev.key;
    const bool plain = ev.mods == ModNone;
    if (k == key::kEscape || (plain && (k == U'q' || k == key::f(10)))) {
        menuBarClose(st);
    } else if ((plain && (k == U'h' || k == key::kLeft))) {
        switchMenu(bar, st, -1);
    } else if ((plain && (k == U'l' || k == key::kRight))) {
        switchMenu(bar, st, 1);
    } else if (const int i = altMenu(); i >= 0) {
        menuBarOpen(bar, st, i);
    } else if ((plain && (k == U'j' || k == U'J' || k == key::kDown || k == key::kTab)) ||
               (ev.mods == ModShift && k == U'j') || (ev.ctrlOnly() && k == U'n')) {
        st.selected = step(*menu, st.selected, 1);
    } else if ((plain && (k == U'k' || k == U'K' || k == key::kUp)) ||
               (ev.mods == ModShift && (k == key::kTab || k == U'k')) || (ev.ctrlOnly() && k == U'p')) {
        st.selected = step(*menu, st.selected, -1);
    } else if (plain && (k == key::kEnter || k == U' ')) {
        return choose(bar, st, st.selected);
    } else if ((plain || ev.mods == ModShift) && printable(k)) {
        // Mnemonic: entries whose label starts with the letter.
        std::vector<int> hits;
        for (std::size_t e = 0; e < menu->entries.size(); ++e) {
            if (selectable(*menu, static_cast<int>(e)) && firstChar(menu->entries[e].label) == lower(k)) {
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

MenuAction menuBarMouse(const MenuBar& bar, MenuBarState& st, const MenuBarLayout& l, const MouseEvent& ev) {
    const int title = menuBarHit(l, ev.x, ev.y);
    const bool fresh = st.isOpen() && l.popupMenu == st.open; // layout shows this menu
    const bool inBar = contains(l.area, ev.x, ev.y);
    const bool inPopup = fresh && contains(l.popup, ev.x, ev.y);
    const int row = fresh ? menuPopupHit(l, ev.x, ev.y) : -1;
    const Menu* menu = openMenu(bar, st);

    switch (ev.kind) {
    case MouseEvent::Kind::Move:
        st.hover = title;
        if (st.isOpen() && title >= 0 && title != st.open) {
            menuBarOpen(bar, st, title, false);
        } else if (inPopup && menu && selectable(*menu, row)) {
            st.selected = row;
        }
        return {inBar || inPopup, {}};
    case MouseEvent::Kind::Down:
        if (title >= 0 && ev.button == MouseButton::Left) {
            if (st.open == title) {
                menuBarClose(st);
            } else {
                menuBarOpen(bar, st, title, false);
            }
            return {true, {}};
        }
        if (inPopup) {
            return {true, {}};
        }
        if (st.isOpen()) {
            menuBarClose(st);
            return {true, {}};
        }
        return {inBar, {}};
    case MouseEvent::Kind::Up:
        if (inPopup && ev.button == MouseButton::Left && menu && selectable(*menu, row)) {
            return choose(bar, st, row);
        }
        return {inBar || inPopup, {}};
    case MouseEvent::Kind::Wheel:
        return {inBar || inPopup || st.isOpen(), {}};
    }
    return {};
}

} // namespace kr::ui
