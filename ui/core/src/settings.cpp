#include "korin/ui/settings.h"

#include <algorithm>
#include <fstream>

namespace kr::ui {

std::string luaLiteral(const SettingValue& v) {
    if (const auto* b = std::get_if<bool>(&v)) {
        return *b ? "true" : "false";
    }
    if (const auto* n = std::get_if<int>(&v)) {
        return std::to_string(*n);
    }
    std::string out = "\"";
    for (const char c : std::get<std::string>(v)) {
        if (c == '"' || c == '\\') {
            out += '\\';
        }
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        out += c;
    }
    return out + "\"";
}

std::string settingText(const SettingValue& v) {
    if (const auto* b = std::get_if<bool>(&v)) {
        return *b ? "[x]" : "[ ]";
    }
    if (const auto* n = std::get_if<int>(&v)) {
        return std::to_string(*n);
    }
    return std::get<std::string>(v);
}

CommandResult Settings::check(const Entry& e, const SettingValue& v) const {
    const auto& s = e.setting;
    if (v.index() != e.fallback.index()) {
        return {false, s.path + ": wrong type"};
    }
    if (const auto* n = std::get_if<int>(&v); n && s.range && (*n < s.range->first || *n > s.range->second)) {
        return {false,
                s.path + ": must be between " + std::to_string(s.range->first) + " and " +
                    std::to_string(s.range->second)};
    }
    if (const auto* t = std::get_if<std::string>(&v)) {
        if (t->find_first_of("\r\n") != std::string::npos) {
            return {false, s.path + ": one line only"};
        }
        if (!s.choices.empty() && std::find(s.choices.begin(), s.choices.end(), *t) == s.choices.end()) {
            return {false, s.path + ": not one of the choices"};
        }
    }
    return {};
}

CommandResult Settings::add(Setting setting) {
    const auto dot = setting.path.find('.');
    if (dot == 0 || dot == std::string::npos || dot + 1 == setting.path.size() ||
        setting.path.find_first_of(" \t\r\n\"") != std::string::npos) {
        return {false, "Setting path must be Section.name: " + setting.path};
    }
    if (find(setting.path)) {
        return {false, "Duplicate setting: " + setting.path};
    }
    if (setting.range && setting.range->first > setting.range->second) {
        return {false, setting.path + ": invalid range"};
    }
    Entry e{setting, setting.value, setting.value};
    if (auto r = check(e, setting.value); !r.ok) {
        return r;
    }
    // After the last setting of its section, so a section added to later stays one group.
    const auto section = e.setting.path.substr(0, e.setting.path.find('.') + 1);
    auto at = m_entries.end();
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        if (it->setting.path.starts_with(section)) {
            at = it + 1;
        }
    }
    m_entries.insert(at, std::move(e));
    return {};
}

bool Settings::remove(std::string_view path) {
    return std::erase_if(m_entries, [&](const Entry& e) { return e.setting.path == path; }) > 0;
}

Settings::Entry* Settings::entry(std::string_view path) {
    for (auto& e : m_entries) {
        if (e.setting.path == path) {
            return &e;
        }
    }
    return nullptr;
}

const Settings::Entry* Settings::find(std::string_view path) const {
    for (const auto& e : m_entries) {
        if (e.setting.path == path) {
            return &e;
        }
    }
    return nullptr;
}

SettingValue Settings::value(const Entry& e) const {
    return e.setting.read ? e.setting.read() : e.stored;
}

std::optional<SettingValue> Settings::value(std::string_view path) const {
    const Entry* e = find(path);
    return e ? std::optional<SettingValue>(value(*e)) : std::nullopt;
}

CommandResult Settings::set(std::string_view path, SettingValue v) {
    Entry* e = entry(path);
    if (!e) {
        return {false, "Unknown setting: " + std::string(path)};
    }
    if (auto r = check(*e, v); !r.ok) {
        return r;
    }
    if (value(*e) == v) {
        return {};
    }
    if (e->setting.apply) {
        if (auto r = e->setting.apply(v); !r.ok) {
            return r;
        }
    }
    e->stored = std::move(v);
    m_dirty = true;
    return {true, e->setting.restart ? "note: " + e->setting.path + " applies after a restart" : ""};
}

CommandResult Settings::reset(std::string_view path) {
    const Entry* e = find(path);
    if (!e) {
        return {false, "Unknown setting: " + std::string(path)};
    }
    return set(path, e->fallback);
}

bool Settings::setDefault(std::string_view path, SettingValue v) {
    Entry* e = entry(path);
    if (!e || v.index() != e->fallback.index() || !check(*e, v).ok) {
        return false;
    }
    if (!e->setting.read && e->stored == e->fallback) {
        e->stored = v;
    }
    e->fallback = std::move(v);
    return true;
}

std::string Settings::lua() const {
    std::string out =
        "-- Written by korin's settings panel (:Settings); loaded before init.lua.\n"
        "-- Settings at their defaults are left out. Edits here are kept until the next save.\n";
    for (const auto& e : m_entries) {
        const auto v = value(e);
        if (v == e.fallback) {
            continue;
        }
        out += e.setting.lua ? e.setting.lua(v)
                             : "vk.settings.set(\"" + e.setting.path + "\", " + luaLiteral(v) + ")";
        out += "\n";
    }
    return out;
}

CommandResult Settings::save() {
    if (file.empty()) {
        return {false, "No settings file"};
    }
    std::error_code ec;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), ec);
    }
    const auto temp = file.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!(out << lua())) {
            return {false, "Cannot write " + temp};
        }
    }
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        return {false, "Cannot write " + file.string() + ": " + ec.message()};
    }
    m_dirty = false;
    return {true, "\"" + file.string() + "\" written"};
}

} // namespace kr::ui
