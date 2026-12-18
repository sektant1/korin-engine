#include "korin/ui/command_registry.h"

#include <algorithm>
#include <cctype>

namespace kr::ui {

namespace {

bool is_upper(char c) {
    return c >= 'A' && c <= 'Z';
}

bool is_lower(char c) {
    return c >= 'a' && c <= 'z';
}

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_space(char c) {
    return c == ' ' || c == '\t';
}

bool valid_name(std::string_view n) {
    if (n.empty()) {
        return false;
    }
    if (is_upper(n[0])) {
        return std::all_of(
            n.begin(), n.end(), [](char c) { return is_upper(c) || is_lower(c) || is_digit(c); });
    }
    return std::all_of(n.begin(), n.end(), is_lower);
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && is_space(s.front())) {
        s.remove_prefix(1);
    }
    while (!s.empty() && is_space(s.back())) {
        s.remove_suffix(1);
    }
    return s;
}

} // namespace

bool CommandRegistry::add(std::string name, CommandFn fn, CommandOptions opts) {
    if (!valid_name(name) || !fn) {
        return false;
    }
    if (opts.min_abbrev < 0 || opts.min_abbrev > static_cast<int>(name.size())) {
        return false;
    }
    if (is_upper(name[0])) {
        opts.min_abbrev = 0;
    }
    CommandInfo info{name, opts.min_abbrev, std::move(opts.help), std::move(fn), opts.owner};
    commands_.insert_or_assign(std::move(name), std::move(info));
    return true;
}

bool CommandRegistry::remove(std::string_view name) {
    const auto it = commands_.find(name);
    if (it == commands_.end()) {
        return false;
    }
    commands_.erase(it);
    return true;
}

int CommandRegistry::remove_owned_by(const void* owner) {
    if (!owner) {
        return 0;
    }
    return static_cast<int>(
        std::erase_if(commands_, [owner](const auto& kv) { return kv.second.owner == owner; }));
}

const CommandInfo* CommandRegistry::find(std::string_view typed) const {
    if (typed.empty()) {
        return nullptr;
    }
    if (const auto it = commands_.find(typed); it != commands_.end()) {
        return &it->second;
    }
    if (!is_lower(typed[0])) {
        return nullptr;
    }
    // Abbreviation: the first built-in (in name order) that `typed` is a long enough
    // prefix of.
    for (auto it = commands_.lower_bound(typed); it != commands_.end(); ++it) {
        const CommandInfo& c = it->second;
        if (!c.name.starts_with(typed)) {
            break;
        }
        if (c.min_abbrev > 0 && static_cast<int>(typed.size()) >= c.min_abbrev) {
            return &c;
        }
    }
    return nullptr;
}

CommandResult CommandRegistry::run(std::string_view line) const {
    std::string_view s = trim(line);
    while (!s.empty() && (s.front() == ':' || is_space(s.front()))) {
        s.remove_prefix(1);
    }
    if (s.empty()) {
        return {};
    }

    std::size_t n = 0;
    if (is_upper(s[0])) {
        while (n < s.size() && (is_upper(s[n]) || is_lower(s[n]) || is_digit(s[n]))) {
            ++n;
        }
    } else {
        while (n < s.size() && is_lower(s[n])) {
            ++n;
        }
    }
    const std::string_view name = s.substr(0, n);
    std::string_view rest = s.substr(n);
    CommandArgs args;
    if (!rest.empty() && rest.front() == '!') {
        args.bang = true;
        rest.remove_prefix(1);
    }
    // A name must end at a space, a bang or the end of the line ("vsplitx" is unknown).
    const CommandInfo* cmd = nullptr;
    if (rest.empty() || is_space(rest.front()) || args.bang) {
        cmd = find(name);
    }
    if (!cmd) {
        if (fallback_) {
            return fallback_(s);
        }
        return {false, "E492: Not an editor command: " + std::string(s)};
    }
    args.args = trim(rest);
    // A copy: the command may remove or replace itself while it runs.
    const CommandFn fn = cmd->fn;
    return fn(args);
}

std::vector<const CommandInfo*> CommandRegistry::list() const {
    std::vector<const CommandInfo*> out;
    out.reserve(commands_.size());
    for (const auto& [name, info] : commands_) {
        out.push_back(&info);
    }
    return out;
}

} // namespace kr::ui
