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
    {"CR", key::kEnter}, {"Enter", key::kEnter},  {"Return", key::kEnter}, {"Esc", key::kEscape},
    {"Tab", key::kTab},  {"BS", key::kBackspace}, {"Left", key::kLeft},    {"Right", key::kRight},
    {"Up", key::kUp},    {"Down", key::kDown},    {"Space", U' '},         {"lt", U'<'},
    {"Bslash", U'\\'},   {"F1", key::f(1)},       {"F2", key::f(2)},       {"F3", key::f(3)},
    {"F4", key::f(4)},   {"F5", key::f(5)},       {"F6", key::f(6)},       {"F7", key::f(7)},
    {"F8", key::f(8)},   {"F9", key::f(9)},       {"F10", key::f(10)},     {"F11", key::f(11)},
    {"F12", key::f(12)},
}};

bool iequals(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

std::optional<char32_t> namedKey(std::string_view name) {
    for (const auto& n : kNamed) {
        if (iequals(n.name, name)) {
            return n.key;
        }
    }
    return std::nullopt;
}

// Parses the inside of "<...>" (without the brackets).
std::optional<KeyEvent> parseBracket(std::string_view body, char32_t leader) {
    if (iequals(body, "leader")) {
        return KeyEvent{leader};
    }
    KeyEvent ev;
    // Modifier prefixes: C-, M-, A-, S-, D- (any order, case-insensitive).
    while (body.size() > 2 && body[1] == '-') {
        switch (std::tolower(static_cast<unsigned char>(body[0]))) {
        case 'c':
            ev.mods |= ModCtrl;
            break;
        case 'm':
        case 'a':
            ev.mods |= ModAlt;
            break;
        case 's':
            ev.mods |= ModShift;
            break;
        case 'd':
            ev.mods |= ModSuper;
            break;
        default:
            return std::nullopt;
        }
        body.remove_prefix(2);
    }
    if (auto k = namedKey(body)) {
        ev.key = *k;
        return ev;
    }
    // A single code point after modifiers: <C-w>, <M-é>. Letters are stored lowercase,
    // as the platform backend delivers Ctrl chords.
    if (ev.mods == ModNone) {
        return std::nullopt;
    }
    const std::string s(body);
    std::size_t i = 0;
    const char32_t cp = nextCodepoint(s, i);
    if (i != s.size()) {
        return std::nullopt;
    }
    ev.key = (cp < 0x80) ? static_cast<char32_t>(std::tolower(static_cast<int>(cp))) : cp;
    return ev;
}

} // namespace

std::string keyNotation(const KeyEvent& ev) {
    std::string mods;
    if (ev.mods & ModCtrl) {
        mods += "C-";
    }
    if (ev.mods & ModAlt) {
        mods += "M-";
    }
    if (ev.mods & ModShift) {
        mods += "S-";
    }
    if (ev.mods & ModSuper) {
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
        appendUtf8(glyph, ev.key);
        if (mods.empty()) {
            return glyph;
        }
        return "<" + mods + glyph + ">";
    }
    return "<" + mods + name + ">";
}

std::string keysNotation(const std::vector<KeyEvent>& keys) {
    std::string out;
    for (const auto& k : keys) {
        out += keyNotation(k);
    }
    return out;
}

std::vector<KeyEvent> parseKeys(std::string_view s, char32_t leader) {
    std::vector<KeyEvent> out;
    const std::string str(s);
    std::size_t i = 0;
    while (i < str.size()) {
        if (str[i] == '<') {
            const auto close = str.find('>', i + 1);
            if (close != std::string::npos) {
                if (auto ev = parseBracket(std::string_view(str).substr(i + 1, close - i - 1), leader)) {
                    out.push_back(*ev);
                    i = close + 1;
                    continue;
                }
            }
            out.push_back({U'<'});
            ++i;
            continue;
        }
        out.push_back({nextCodepoint(str, i)});
    }
    return out;
}

} // namespace kr::ui
