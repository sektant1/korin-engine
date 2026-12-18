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

void Workspace::add_settings() {
    // Shortcuts
    settings_.add({.path = "Shortcuts.leader",
                   .label = "leader key",
                   .help = "<leader> in mappings: a key such as <Space> or ,",
                   .value = key_notation({input_.options().leader}),
                   .apply = [this](const SettingValue& v) -> CommandResult {
                       const auto keys = parse_keys(std::get<std::string>(v));
                       if (keys.size() != 1 || (keys[0].key == U'<' && keys[0].mods == mod_none)) {
                           return {false, "leader must be one key"};
                       }
                       input_.options().leader = keys[0].key;
                       if (auto r = configure_actions(action_settings_); !r.ok) {
                           return r;
                       }
                       if (finder_mode_) {
                           map_finder();
                       }
                       return ok();
                   },
                   .read = [this] { return SettingValue{key_notation({input_.options().leader})}; },
                   .lua = [](const SettingValue& v) { return "vk.g.mapleader = " + lua_literal(v); }});
    settings_.add({.path = "Shortcuts.timeoutlen",
                   .label = "key sequence timeout (ms)",
                   .help = "how long to wait for the rest of a key sequence",
                   .value = input_.options().timeout_ms,
                   .range = std::pair{0, 5000},
                   .apply =
                       [this](const SettingValue& v) {
                           input_.options().timeout_ms = std::get<int>(v);
                           return ok();
                       },
                   .read = [this] { return SettingValue{input_.options().timeout_ms}; },
                   .lua = [](const SettingValue& v) { return "vk.o.timeoutlen = " + lua_literal(v); }});
    // Editor
    settings_.add({.path = "Editor.sidebar_width",
                   .label = "sidebar width",
                   .help = "the explorer column, in cells",
                   .value = 30,
                   .range = std::pair{10, 120},
                   .apply =
                       [this](const SettingValue& v) {
                           sidebar_width_ = std::get<int>(v);
                           if (explorer_ != kNoWindow && tree_.contains(explorer_)) {
                               tree_.set_size(explorer_, SplitAxis::vertical, *sidebar_width_, grid_);
                               relayout();
                           }
                           return ok();
                       },
                   .read =
                       [this] {
                           return SettingValue{
                               sidebar_width_.value_or(declaration_ ? declaration_->width : 30)};
                       }});
    settings_.add({.path = "Editor.explorer",
                   .label = "explorer on start",
                   .help = "open the file explorer when the editor starts",
                   .value = true,
                   .restart = true});
    // Finder
    settings_.add({.path = "Finder.skip",
                   .label = "skipped folders",
                   .help = "folder names Files never enters (a trailing * matches a prefix); "
                           "hidden ones are always skipped",
                   .value = std::string("build build-* out node_modules"),
                   .apply = [this](const SettingValue& v) {
                       std::istringstream in(std::get<std::string>(v));
                       skip_.clear();
                       for (std::string word; in >> word;) {
                           skip_.push_back(word);
                       }
                       file_cache_.clear(); // the next search lists the tree again
                       return ok();
                   }});
    // Text (the embedded Neovim)
    for (const auto& [option, label, on] : {std::tuple{"number", "line numbers", true},
                                            std::tuple{"relativenumber", "relative line numbers", false}}) {
        settings_.add({.path = std::string("Text.") + option,
                       .label = label,
                       .help = std::string("Neovim's '") + option + "' in every text window",
                       .value = on,
                       .apply = [this, name = std::string(option)](const SettingValue& v) {
                           set_text_option(name, std::get<bool>(v));
                           return ok();
                       }});
    }

    register_buffer("settings",
                    [this](std::string_view) { return std::make_shared<SettingsBuffer>(settings_); });
    registry_.add("Settings",
                  [this](const CommandArgs&) -> CommandResult {
                      for (const auto& [id, b] : buffers_) {
                          if (b->type() == "settings" && tree_.contains(id)) {
                              return focus(id);
                          }
                      }
                      return open(std::make_shared<SettingsBuffer>(settings_));
                  },
                  {.help = "shortcuts, editor and engine settings"});
}

void Workspace::add_action_setting(const Action& a) {
    settings_.add({.path = "Shortcuts." + a.name,
                   .label = a.label.empty() ? a.name : a.label,
                   .help = ":" + a.name + " in Normal mode (empty: no shortcut)",
                   .value = a.keys,
                   .apply =
                       [this, name = a.name](const SettingValue& v) {
                           auto next = action_settings_;
                           next[name].keys = std::get<std::string>(v);
                           return configure_actions(std::move(next));
                       },
                   .read =
                       [this, name = a.name] {
                           for (const auto& e : effective_actions(actions_, action_settings_)) {
                               if (e.name == name) {
                                   return SettingValue{e.keys};
                               }
                           }
                           return SettingValue{std::string()};
                       },
                   .lua =
                       [name = a.name](const SettingValue& v) {
                           return "vk.action.configure(\"" + name + "\", {keys = " + lua_literal(v) + "})";
                       }});
}

void Workspace::set_text_option(const std::string& name, bool on) {
    if (!text_) {
        return;
    }
    const auto line = "set " + std::string(on ? "" : "no") + name;
    auto apply = [&](const std::shared_ptr<TextBuffer>& t) {
        if (t) {
            t->command(line);
        }
    };
    for (const auto& [id, t] : texts_) {
        apply(t);
    }
    for (const auto& page : pages_) {
        for (const auto& [id, t] : page.texts) {
            apply(t);
        }
    }
    for (const auto& [id, docs] : hidden_) {
        for (const auto& t : docs) {
            apply(t);
        }
    }
}

bool Workspace::skipped(const std::string& name) const {
    if (name.starts_with('.')) {
        return true;
    }
    for (const auto& pattern : skip_) {
        if (pattern.ends_with('*') ? name.starts_with(std::string_view(pattern).substr(0, pattern.size() - 1))
                                   : name == pattern) {
            return true;
        }
    }
    return false;
}

} // namespace kr::ui
