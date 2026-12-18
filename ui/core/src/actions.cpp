// Workspace actions (one owner for a command, its menu item and its shortcut) and
// palette overrides from user settings.
#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>

namespace kr::ui {

namespace {

bool valid_action_name(std::string_view n) {
    return !n.empty() && n[0] >= 'A' && n[0] <= 'Z' && std::all_of(n.begin(), n.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    });
}

bool one_line(std::string_view s) {
    return s.find_first_of("\r\n") == std::string_view::npos;
}

// Key notation that parses completely: "<Bogus>" would otherwise become literal keys.
bool valid_keys(const std::vector<KeyEvent>& keys) {
    return !keys.empty() && std::none_of(keys.begin(), keys.end(), [](const KeyEvent& k) {
        return k.key == U'<' && k.mods == mod_none;
    });
}

} // namespace

std::vector<Action>
Workspace::effective_actions(const std::vector<Action>& actions,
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

CommandResult Workspace::check_actions(const std::vector<Action>& actions) const {
    const char32_t leader = input_.options().leader;
    std::map<std::vector<KeyEvent>, std::string, KeyOrder> taken;
    for (const auto& a : actions) {
        if (!one_line(a.label) || !one_line(a.menu) || !one_line(a.help)) {
            return {false, "Action " + a.name + ": text must be one line"};
        }
        if (a.keys.empty()) {
            continue;
        }
        const auto keys = parse_keys(a.keys, leader);
        if (!valid_keys(keys)) {
            return {false, "Action " + a.name + ": invalid keys " + a.keys};
        }
        if (const auto [it, fresh] = taken.emplace(keys, a.name); !fresh) {
            return {false, "Shortcut " + a.keys + " is used by actions " + it->second + " and " + a.name};
        }
        if (const KeyAction* m = input_.keymap(Mode::normal)->find(keys); m && m->owner != &actions_) {
            return {false,
                    "Shortcut " + a.keys + " is already mapped" +
                        (m->desc.empty() ? std::string() : " (" + m->desc + ")")};
        }
    }
    return {};
}

void Workspace::bind_actions(const std::vector<Action>& actions) {
    input_.unmap_owned_by(&actions_);
    bar_.remove_owned_by(&actions_);
    for (const auto& a : actions) {
        if (!a.keys.empty()) {
            input_.map(
                Mode::normal,
                a.keys,
                KeyAction{
                    {}, [this, name = a.name](int) { return registry_.run(name); }, a.label, &actions_});
        }
        if (!a.menu.empty()) {
            bar_.add(a.menu, {.label = a.label, .command = a.name, .keys = a.keys, .owner = &actions_});
        }
    }
    sync_menu_bar(bar_, registry_);
}

CommandResult Workspace::register_action(Action action) {
    if (!valid_action_name(action.name)) {
        return {false, "Invalid action name: " + action.name + " (uppercase letters and digits)"};
    }
    if (!action.run) {
        return {false, "Action " + action.name + " has no function"};
    }
    if (const auto* c = registry_.find(action.name); c && c->name == action.name) {
        return {false, "Command already exists: " + action.name};
    }
    auto next = actions_;
    next.push_back(action);
    auto effective = effective_actions(next, action_settings_);
    if (auto r = check_actions(effective); !r.ok) {
        return r;
    }
    const auto help = !action.help.empty() ? action.help : !action.label.empty() ? action.label : action.name;
    registry_.add(action.name, action.run, {.help = help, .owner = &actions_});
    actions_ = std::move(next);
    bind_actions(effective);
    add_action_setting(action);
    return {};
}

CommandResult Workspace::configure_actions(std::map<std::string, ActionSettings> settings) {
    for (const auto& [name, s] : settings) {
        if (std::none_of(actions_.begin(), actions_.end(), [&](const Action& a) { return a.name == name; })) {
            return {false, "Unknown action: " + name};
        }
    }
    auto effective = effective_actions(actions_, settings);
    if (auto r = check_actions(effective); !r.ok) {
        return r;
    }
    action_settings_ = std::move(settings);
    bind_actions(effective);
    return {};
}

CommandResult Workspace::configure_palette(std::map<std::string, Rgb8> overrides) {
    for (const auto& [name, rgb] : overrides) {
        bool known = false;
        for (int t = 0; t < kTokenCount; ++t) {
            known |= token_name(static_cast<Token>(t)) == name;
        }
        if (!known) {
            return {false, "Unknown palette color: " + name};
        }
    }
    if (overrides == palette_) {
        return {};
    }
    if (palette_locked_) {
        return {true, "note: palette changes apply after a restart"};
    }
    palette_ = std::move(overrides);
    return {};
}

Palette Workspace::palette(Palette base) const {
    Rgb8* slots[kTokenCount] = {&base.desk,
                                &base.code_bg,
                                &base.editor,
                                &base.chrome,
                                &base.raised,
                                &base.bar,
                                &base.line,
                                &base.text,
                                &base.muted,
                                &base.accent,
                                &base.link,
                                &base.code_text,
                                &base.code_kw,
                                &base.code_ty,
                                &base.code_fn,
                                &base.code_str,
                                &base.code_num,
                                &base.code_cm};
    for (int t = 0; t < kTokenCount; ++t) {
        if (const auto it = palette_.find(std::string(token_name(static_cast<Token>(t))));
            it != palette_.end()) {
            *slots[t] = it->second;
        }
    }
    return base;
}

} // namespace kr::ui
