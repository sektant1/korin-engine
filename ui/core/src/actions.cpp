// Workspace actions (one owner for a command, its menu item and its shortcut) and
// palette overrides from user settings.
#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>

namespace kr::ui {

namespace {

bool validActionName(std::string_view n) {
    return !n.empty() && n[0] >= 'A' && n[0] <= 'Z' && std::all_of(n.begin(), n.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    });
}

bool oneLine(std::string_view s) {
    return s.find_first_of("\r\n") == std::string_view::npos;
}

// Key notation that parses completely: "<Bogus>" would otherwise become literal keys.
bool validKeys(const std::vector<KeyEvent>& keys) {
    return !keys.empty() && std::none_of(keys.begin(), keys.end(), [](const KeyEvent& k) {
        return k.key == U'<' && k.mods == ModNone;
    });
}

} // namespace

std::vector<Action> Workspace::effectiveActions(const std::vector<Action>& actions,
                                                const std::map<std::string, ActionSettings>& settings) const {
    std::vector<Action> out = actions;
    for (auto& a : out) {
        if (a.label.empty()) {
            a.label = a.name;
        }
        const auto it = settings.find(a.name);
        if (it == settings.end()) {
            continue;
        }
        if (it->second.keys) {
            a.keys = *it->second.keys;
        }
        if (it->second.menu) {
            a.menu = *it->second.menu;
        }
        if (it->second.label) {
            a.label = it->second.label->empty() ? a.name : *it->second.label;
        }
    }
    return out;
}

CommandResult Workspace::checkActions(const std::vector<Action>& actions) const {
    const char32_t leader = m_input.options().leader;
    std::map<std::vector<KeyEvent>, std::string, KeyOrder> taken;
    for (const auto& a : actions) {
        if (!oneLine(a.label) || !oneLine(a.menu) || !oneLine(a.help)) {
            return {false, "Action " + a.name + ": text must be one line"};
        }
        if (a.keys.empty()) {
            continue;
        }
        const auto keys = parseKeys(a.keys, leader);
        if (!validKeys(keys)) {
            return {false, "Action " + a.name + ": invalid keys " + a.keys};
        }
        if (const auto [it, fresh] = taken.emplace(keys, a.name); !fresh) {
            return {false, "Shortcut " + a.keys + " is used by actions " + it->second + " and " + a.name};
        }
        if (const KeyAction* m = m_input.keymap(Mode::Normal)->find(keys); m && m->owner != &m_actions) {
            return {false,
                    "Shortcut " + a.keys + " is already mapped" +
                        (m->desc.empty() ? std::string() : " (" + m->desc + ")")};
        }
    }
    return {};
}

void Workspace::bindActions(const std::vector<Action>& actions) {
    m_input.unmapOwnedBy(&m_actions);
    m_bar.removeOwnedBy(&m_actions);
    for (const auto& a : actions) {
        if (!a.keys.empty()) {
            m_input.map(
                Mode::Normal,
                a.keys,
                KeyAction{
                    {}, [this, name = a.name](int) { return m_registry.run(name); }, a.label, &m_actions});
        }
        if (!a.menu.empty()) {
            m_bar.add(a.menu, {.label = a.label, .command = a.name, .keys = a.keys, .owner = &m_actions});
        }
    }
    syncMenuBar(m_bar, m_registry);
}

CommandResult Workspace::registerAction(Action action) {
    if (!validActionName(action.name)) {
        return {false, "Invalid action name: " + action.name + " (uppercase letters and digits)"};
    }
    if (!action.run) {
        return {false, "Action " + action.name + " has no function"};
    }
    if (const auto* c = m_registry.find(action.name); c && c->name == action.name) {
        return {false, "Command already exists: " + action.name};
    }
    auto next = m_actions;
    next.push_back(action);
    auto effective = effectiveActions(next, m_actionSettings);
    if (auto r = checkActions(effective); !r.ok) {
        return r;
    }
    const auto help = !action.help.empty() ? action.help : !action.label.empty() ? action.label : action.name;
    m_registry.add(action.name, action.run, {.help = help, .owner = &m_actions});
    m_actions = std::move(next);
    bindActions(effective);
    addActionSetting(action);
    return {};
}

CommandResult Workspace::configureActions(std::map<std::string, ActionSettings> settings) {
    for (const auto& [name, s] : settings) {
        if (std::none_of(
                m_actions.begin(), m_actions.end(), [&](const Action& a) { return a.name == name; })) {
            return {false, "Unknown action: " + name};
        }
    }
    auto effective = effectiveActions(m_actions, settings);
    if (auto r = checkActions(effective); !r.ok) {
        return r;
    }
    m_actionSettings = std::move(settings);
    bindActions(effective);
    return {};
}

CommandResult Workspace::configurePalette(std::map<std::string, Rgb8> overrides) {
    for (const auto& [name, rgb] : overrides) {
        bool known = false;
        for (int t = 0; t < kTokenCount; ++t) {
            known |= tokenName(static_cast<Token>(t)) == name;
        }
        if (!known) {
            return {false, "Unknown palette color: " + name};
        }
    }
    if (overrides == m_palette) {
        return {};
    }
    if (m_paletteLocked) {
        return {true, "note: palette changes apply after a restart"};
    }
    m_palette = std::move(overrides);
    return {};
}

Palette Workspace::palette(Palette base) const {
    Rgb8* slots[kTokenCount] = {&base.desk,
                                &base.codeBg,
                                &base.editor,
                                &base.chrome,
                                &base.raised,
                                &base.bar,
                                &base.line,
                                &base.text,
                                &base.muted,
                                &base.accent,
                                &base.link,
                                &base.codeText,
                                &base.codeKw,
                                &base.codeTy,
                                &base.codeFn,
                                &base.codeStr,
                                &base.codeNum,
                                &base.codeCm};
    for (int t = 0; t < kTokenCount; ++t) {
        if (const auto it = m_palette.find(std::string(tokenName(static_cast<Token>(t))));
            it != m_palette.end()) {
            *slots[t] = it->second;
        }
    }
    return base;
}

} // namespace kr::ui
