#include "korin/ui/key_notation.h"

#include "korin/ui/draw_list.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>

namespace kr::ui {

namespace {

struct Named {
    std::string_view name;
    char32_t key;
};

// First spelling of each key is the one key_notation writes.
constexpr std::array<Named, 25> kNamed{{
    {"CR", key::enter},  {"Enter", key::enter},  {"Return", key::enter}, {"Esc", key::escape},
    {"Tab", key::tab},   {"BS", key::backspace}, {"Left", key::left},    {"Right", key::right},
    {"Up", key::up},     {"Down", key::down},    {"Space", U' '},        {"lt", U'<'},
    {"Bslash", U'\\'},   {"F1", key::f(1)},      {"F2", key::f(2)},      {"F3", key::f(3)},
    {"F4", key::f(4)},   {"F5", key::f(5)},      {"F6", key::f(6)},      {"F7", key::f(7)},
    {"F8", key::f(8)},   {"F9", key::f(9)},      {"F10", key::f(10)},    {"F11", key::f(11)},
    {"F12", key::f(12)},
}};

bool iequals(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

std::optional<char32_t> named_key(std::string_view name) {
    for (const auto& n : kNamed) {
        if (iequals(n.name, name)) {
            return n.key;
        }
    }
    return std::nullopt;
}

// Parses the inside of "<...>" (without the brackets).
std::optional<KeyEvent> parse_bracket(std::string_view body, char32_t leader) {
    if (iequals(body, "leader")) {
        return KeyEvent{leader};
    }
    KeyEvent ev;
    // Modifier prefixes: C-, M-, A-, S-, D- (any order, case-insensitive).
    while (body.size() > 2 && body[1] == '-') {
        switch (std::tolower(static_cast<unsigned char>(body[0]))) {
        case 'c':
            ev.mods |= mod_ctrl;
            break;
        case 'm':
        case 'a':
            ev.mods |= mod_alt;
            break;
        case 's':
            ev.mods |= mod_shift;
            break;
        case 'd':
            ev.mods |= mod_super;
            break;
        default:
            return std::nullopt;
        }
        body.remove_prefix(2);
    }
    if (auto k = named_key(body)) {
        ev.key = *k;
        return ev;
    }
    // A single code point after modifiers: <C-w>, <M-é>. Letters are stored lowercase,
    // as the platform backend delivers Ctrl chords.
    if (ev.mods == mod_none) {
        return std::nullopt;
    }
    const std::string s(body);
    std::size_t i = 0;
    const char32_t cp = next_codepoint(s, i);
    if (i != s.size()) {
        return std::nullopt;
    }
    ev.key = (cp < 0x80) ? static_cast<char32_t>(std::tolower(static_cast<int>(cp))) : cp;
    return ev;
}

} // namespace

std::string key_notation(const KeyEvent& ev) {
    std::string mods;
    if (ev.mods & mod_ctrl) {
        mods += "C-";
    }
    if (ev.mods & mod_alt) {
        mods += "M-";
    }
    if (ev.mods & mod_shift) {
        mods += "S-";
    }
    if (ev.mods & mod_super) {
        mods += "D-";
    }

    std::string name;
    for (const auto& n : kNamed) {
        if (n.key == ev.key && n.key != U'\\') {
            name = std::string(n.name);
            break;
        }
    }
    if (name.empty()) {
        std::string glyph;
        append_utf8(glyph, ev.key);
        if (mods.empty()) {
            return glyph;
        }
        return "<" + mods + glyph + ">";
    }
    return "<" + mods + name + ">";
}

std::string keys_notation(const std::vector<KeyEvent>& keys) {
    std::string out;
    for (const auto& k : keys) {
        out += key_notation(k);
    }
    return out;
}

std::vector<KeyEvent> parse_keys(std::string_view s, char32_t leader) {
    std::vector<KeyEvent> out;
    const std::string str(s);
    std::size_t i = 0;
    while (i < str.size()) {
        if (str[i] == '<') {
            const auto close = str.find('>', i + 1);
            if (close != std::string::npos) {
                if (auto ev = parse_bracket(std::string_view(str).substr(i + 1, close - i - 1), leader)) {
                    out.push_back(*ev);
                    i = close + 1;
                    continue;
                }
            }
            out.push_back({U'<'});
            ++i;
            continue;
        }
        out.push_back({next_codepoint(str, i)});
    }
    return out;
}

} // namespace kr::ui
