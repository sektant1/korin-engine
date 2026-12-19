// kr::ui::Settings: the editor's and the engine's options as data, for the settings
// panel (SettingsBuffer, :Settings) and the generated settings file.
//
//   ws.settings().add({.path = "Game.fov", .label = "field of view", .value = 90,
//                      .range = std::pair{60, 120},
//                      .apply = [&](const SettingValue& v) { game.fov = std::get<int>(v);
//                                                            return CommandResult{}; }});
//
// A setting's `value` at add() is its default. set() validates (type, range, choices),
// then calls `apply`, and keeps the value only if that succeeds. A setting with `read`
// shows where the value really lives (an input option, an action's keys), so a value
// set elsewhere, such as in init.lua, is what the panel shows.
//
// save() writes, to `file`, one Lua line per setting that differs from its default:
// `lua` when the setting gives one (vk.o.timeoutlen = 500), else
// vk.settings.set("Game.fov", 100). The host loads that file before init.lua, so
// hand-written settings win. Nothing here needs Lua.
#pragma once

#include "korin/ui/command_registry.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kr::ui {

using SettingValue = std::variant<bool, int, std::string>;

struct Setting {
    std::string path{};                         // "Section.name": the panel groups by section
    std::string label{};                        // shown in the panel; empty: the name
    std::string help{};                         // one line, shown under the selected row
    SettingValue value{};                       // the default, and the setting's type
    std::optional<std::pair<int, int>> range{}; // int settings
    std::vector<std::string> choices{};         // string settings: one of these
    bool restart = false;                       // takes effect on the next start (shown as such)
    std::function<CommandResult(const SettingValue&)> apply{};
    std::function<SettingValue()> read{};
    std::function<std::string(const SettingValue&)> lua{};
};

// A Lua literal for a value: true, 42, "text" (escaped).
std::string luaLiteral(const SettingValue&);
// The value as the panel shows it: [x] / [ ], 42, text.
std::string settingText(const SettingValue&);

class Settings {
  public:
    struct Entry {
        Setting setting;
        SettingValue fallback; // the default
        SettingValue stored;   // the value when the setting has no `read`
    };

    // Fails on a malformed or duplicate path, or a default outside its range/choices.
    CommandResult add(Setting setting);
    bool remove(std::string_view path);
    // Validates, applies, stores. A failure keeps the old value.
    CommandResult set(std::string_view path, SettingValue value);
    CommandResult reset(std::string_view path);
    // Changes a default (an engine's own default, known later than the setting).
    bool setDefault(std::string_view path, SettingValue value);
    const Entry* find(std::string_view path) const;
    SettingValue value(const Entry&) const;
    std::optional<SettingValue> value(std::string_view path) const;

    bool changed(const Entry& e) const { return value(e) != e.fallback; }

    const std::vector<Entry>& entries() const { return m_entries; }

    std::filesystem::path file; // where save() writes
    std::string lua() const;    // the settings file's text
    CommandResult save();

    // Settings changed (through set/reset) since the last save().
    bool dirty() const { return m_dirty; }

  private:
    std::vector<Entry> m_entries;
    bool m_dirty = false;
    Entry* entry(std::string_view path);
    CommandResult check(const Entry&, const SettingValue&) const;
};

} // namespace kr::ui
