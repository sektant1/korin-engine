// The Workspace's built-in settings and :Settings (korin/ui/settings.h).
#include "korin/ui/key_notation.h"
#include "korin/ui/settings_view.h"
#include "korin/ui/workspace.h"

#include <sstream>

namespace kr::ui {

namespace {
CommandResult ok() {
    return {};
}
} // namespace

void Workspace::addSettings() {
    // Shortcuts
    m_settings.add({.path = "Shortcuts.leader",
                    .label = "leader key",
                    .help = "<leader> in mappings: a key such as <Space> or ,",
                    .value = keyNotation({m_input.options().leader}),
                    .apply = [this](const SettingValue& v) -> CommandResult {
                        const auto keys = parseKeys(std::get<std::string>(v));
                        if (keys.size() != 1 || (keys[0].key == U'<' && keys[0].mods == ModNone)) {
                            return {false, "leader must be one key"};
                        }
                        m_input.options().leader = keys[0].key;
                        if (auto r = configureActions(m_actionSettings); !r.ok) {
                            return r;
                        }
                        if (m_finderMode) {
                            mapFinder();
                        }
                        return ok();
                    },
                    .read = [this] { return SettingValue{keyNotation({m_input.options().leader})}; },
                    .lua = [](const SettingValue& v) { return "vk.g.mapleader = " + luaLiteral(v); }});
    m_settings.add({.path = "Shortcuts.timeoutlen",
                    .label = "key sequence timeout (ms)",
                    .help = "how long to wait for the rest of a key sequence",
                    .value = m_input.options().timeoutMs,
                    .range = std::pair{0, 5000},
                    .apply =
                        [this](const SettingValue& v) {
                            m_input.options().timeoutMs = std::get<int>(v);
                            return ok();
                        },
                    .read = [this] { return SettingValue{m_input.options().timeoutMs}; },
                    .lua = [](const SettingValue& v) { return "vk.o.timeoutlen = " + luaLiteral(v); }});
    // Editor
    m_settings.add({.path = "Editor.sidebar_width",
                    .label = "sidebar width",
                    .help = "the explorer column, in cells",
                    .value = 30,
                    .range = std::pair{10, 120},
                    .apply =
                        [this](const SettingValue& v) {
                            m_sidebarWidth = std::get<int>(v);
                            if (m_explorer != kNoWindow && m_tree.contains(m_explorer)) {
                                m_tree.setSize(m_explorer, SplitAxis::Vertical, *m_sidebarWidth, m_grid);
                                relayout();
                            }
                            return ok();
                        },
                    .read =
                        [this] {
                            return SettingValue{
                                m_sidebarWidth.value_or(m_declaration ? m_declaration->width : 30)};
                        }});
    m_settings.add({.path = "Editor.explorer",
                    .label = "explorer on start",
                    .help = "open the file explorer when the editor starts",
                    .value = true,
                    .restart = true});
    // Finder
    m_settings.add({.path = "Finder.skip",
                    .label = "skipped folders",
                    .help = "folder names Files never enters (a trailing * matches a prefix); "
                            "hidden ones are always skipped",
                    .value = std::string("build build-* out node_modules"),
                    .apply = [this](const SettingValue& v) {
                        std::istringstream in(std::get<std::string>(v));
                        m_skip.clear();
                        for (std::string word; in >> word;) {
                            m_skip.push_back(word);
                        }
                        m_fileCache.clear(); // the next search lists the tree again
                        return ok();
                    }});
    // Text (the embedded Neovim)
    for (const auto& [option, label, on] : {std::tuple{"number", "line numbers", true},
                                            std::tuple{"relativenumber", "relative line numbers", false}}) {
        m_settings.add({.path = std::string("Text.") + option,
                        .label = label,
                        .help = std::string("Neovim's '") + option + "' in every text window",
                        .value = on,
                        .apply = [this, name = std::string(option)](const SettingValue& v) {
                            setTextOption(name, std::get<bool>(v));
                            return ok();
                        }});
    }

    registerBuffer("settings",
                   [this](std::string_view) { return std::make_shared<SettingsBuffer>(m_settings); });
    m_registry.add("Settings",
                   [this](const CommandArgs&) -> CommandResult {
                       for (const auto& [id, b] : m_buffers) {
                           if (b->type() == "settings" && m_tree.contains(id)) {
                               return focus(id);
                           }
                       }
                       return open(std::make_shared<SettingsBuffer>(m_settings));
                   },
                   {.help = "shortcuts, editor and engine settings"});
}

void Workspace::addActionSetting(const Action& a) {
    m_settings.add({.path = "Shortcuts." + a.name,
                    .label = a.label.empty() ? a.name : a.label,
                    .help = ":" + a.name + " in Normal mode (empty: no shortcut)",
                    .value = a.keys,
                    .apply =
                        [this, name = a.name](const SettingValue& v) {
                            auto next = m_actionSettings;
                            next[name].keys = std::get<std::string>(v);
                            return configureActions(std::move(next));
                        },
                    .read =
                        [this, name = a.name] {
                            for (const auto& e : effectiveActions(m_actions, m_actionSettings)) {
                                if (e.name == name) {
                                    return SettingValue{e.keys};
                                }
                            }
                            return SettingValue{std::string()};
                        },
                    .lua =
                        [name = a.name](const SettingValue& v) {
                            return "vk.action.configure(\"" + name + "\", {keys = " + luaLiteral(v) + "})";
                        }});
}

void Workspace::setTextOption(const std::string& name, bool on) {
    if (!m_text) {
        return;
    }
    const auto line = "set " + std::string(on ? "" : "no") + name;
    auto apply = [&](const std::shared_ptr<TextBuffer>& t) {
        if (t) {
            t->command(line);
        }
    };
    for (const auto& [id, t] : m_texts) {
        apply(t);
    }
    for (const auto& page : m_pages) {
        for (const auto& [id, t] : page.texts) {
            apply(t);
        }
    }
    for (const auto& [id, docs] : m_hidden) {
        for (const auto& t : docs) {
            apply(t);
        }
    }
}

bool Workspace::skipped(const std::string& name) const {
    if (name.starts_with('.')) {
        return true;
    }
    for (const auto& pattern : m_skip) {
        if (pattern.ends_with('*') ? name.starts_with(std::string_view(pattern).substr(0, pattern.size() - 1))
                                   : name == pattern) {
            return true;
        }
    }
    return false;
}

} // namespace kr::ui
