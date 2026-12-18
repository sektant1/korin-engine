#include "korin/ui/lua/runtime.h"

#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#define SOL_ALL_SAFETIES_ON 1
#define SOL_PRINT_ERRORS 0
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <sol/sol.hpp>
#include <sstream>
#include <vector>

namespace kr::ui::lua {

namespace {

template <class T>
T setting(const sol::table& t, const char* key, T fallback) {
    auto value = t.get<sol::object>(key);
    if (!value.valid()) {
        return fallback;
    }
    if (!value.is<T>()) {
        throw sol::error(std::string("Invalid workspace setting: ") + key);
    }
    return value.as<T>();
}

static int width_setting(const sol::table& t, const char* key, int fallback) {
    const auto n = setting(t, key, static_cast<lua_Integer>(fallback));
    if (n < 1 || n > 65535) {
        throw sol::error("Workspace width must be between 1 and 65535");
    }
    return static_cast<int>(n);
}

static std::size_t sequence_size(const sol::table& t) {
    std::size_t n = 0;
    for (const auto& [key, value] : t) {
        if (!key.is<int>() || key.as<int>() <= 0) {
            throw sol::error("Expected workspace array");
        }
        ++n;
    }
    for (std::size_t i = 1; i <= n; ++i) {
        if (!t.get<sol::object>(i).valid()) {
            throw sol::error("Sparse workspace array");
        }
    }
    return n;
}

static void check_keys(const sol::table& t, std::initializer_list<std::string_view> keys) {
    for (const auto& [key, value] : t) {
        if (!key.is<std::string>() ||
            std::find(keys.begin(), keys.end(), key.as<std::string>()) == keys.end()) {
            throw sol::error("Unknown workspace setting");
        }
    }
}

static WorkspaceLayout layout_spec(const sol::table& t) {
    check_keys(t, {"width", "initial", "open_sidebar", "tabs", "pages"});
    WorkspaceLayout spec;
    spec.width = width_setting(t, "width", spec.width);
    spec.initial = setting(t, "initial", spec.initial);
    spec.open_sidebar = setting(t, "open_sidebar", true);
    if (auto tabs = t.get<sol::object>("tabs"); tabs.valid()) {
        if (!tabs.is<sol::table>()) {
            throw sol::error("Expected tabs array");
        }
        auto a = tabs.as<sol::table>();
        spec.tabs.clear();
        const auto n = sequence_size(a);
        for (std::size_t i = 1; i <= n; ++i) {
            spec.tabs.push_back(a.get<std::string>(i));
        }
    }
    if (auto pages = t.get<sol::object>("pages"); pages.valid()) {
        if (!pages.is<sol::table>()) {
            throw sol::error("Expected pages array");
        }
        auto a = pages.as<sol::table>();
        const auto n = sequence_size(a);
        for (std::size_t i = 1; i <= n; ++i) {
            auto p = a.get<sol::table>(i);
            check_keys(p, {"name", "center", "right", "right_width"});
            spec.pages.push_back({setting(p, "name", std::string{}),
                                  setting(p, "center", std::string{}),
                                  setting(p, "right", std::string{}),
                                  width_setting(p, "right_width", 38)});
        }
    }
    return spec;
}

CommandResult failed(const sol::protected_function_result& r) {
    const sol::error e = r;
    std::string msg = e.what();
    // sol2 wraps errors raised from C++ as "lua: error: <message>".
    for (const std::string_view prefix : {"lua: error: "}) {
        if (msg.starts_with(prefix)) {
            msg.erase(0, prefix.size());
        }
    }
    // The command line holds one line: keep the message, drop the stack traceback.
    if (const auto nl = msg.find('\n'); nl != std::string::npos) {
        msg.resize(nl);
    }
    return {false, msg};
}

std::vector<std::string> split_words(std::string_view s) {
    std::vector<std::string> out;
    std::istringstream in{std::string(s)};
    for (std::string w; in >> w;) {
        out.push_back(w);
    }
    return out;
}

Mode mode_of(const std::string& m) {
    if (m == "n") {
        return Mode::normal;
    }
    if (m == "i") {
        return Mode::insert;
    }
    if (m == "c") {
        return Mode::command;
    }
    throw sol::error("unknown mode '" + m + "' (use \"n\", \"i\" or \"c\")");
}

std::vector<Mode> modes_of(const sol::object& o) {
    std::vector<Mode> out;
    if (o.is<std::string>()) {
        out.push_back(mode_of(o.as<std::string>()));
    } else if (o.is<sol::table>()) {
        for (const auto& [k, v] : o.as<sol::table>()) {
            out.push_back(mode_of(v.as<std::string>()));
        }
    } else {
        throw sol::error("mode must be a string or a list of strings");
    }
    return out;
}

bool nargs_zero(const sol::object& o) {
    if (o.is<int>()) {
        return o.as<int>() == 0;
    }
    if (o.is<std::string>()) {
        return o.as<std::string>() == "0";
    }
    return false;
}

ActionSettings action_settings(const sol::table& t) {
    ActionSettings s;
    for (const auto& [key, value] : t) {
        const auto name = key.is<std::string>() ? key.as<std::string>() : std::string();
        std::optional<std::string>* field = name == "keys"    ? &s.keys
                                            : name == "menu"  ? &s.menu
                                            : name == "label" ? &s.label
                                                              : nullptr;
        if (!field) {
            throw sol::error("unknown action setting '" + name + "' (use keys, menu or label)");
        }
        if (value.is<bool>() && !value.as<bool>()) {
            *field = std::string();
        } else if (value.is<std::string>()) {
            *field = value.as<std::string>();
        } else {
            throw sol::error("action setting '" + name + "' must be a string or false");
        }
    }
    return s;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::map<std::string, Rgb8> palette_settings(const sol::table& t) {
    std::map<std::string, Rgb8> out;
    for (const auto& [key, value] : t) {
        if (!key.is<std::string>()) {
            throw sol::error("palette colors are named");
        }
        const auto name = key.as<std::string>();
        bool known = false;
        for (int i = 0; i < kTokenCount; ++i) {
            known |= token_name(static_cast<Token>(i)) == name;
        }
        if (!known) {
            throw sol::error("unknown palette color '" + name + "'");
        }
        const auto hex = value.is<std::string>() ? value.as<std::string>() : std::string();
        int d[6];
        bool ok = hex.size() == 7 && hex[0] == '#';
        for (int i = 0; ok && i < 6; ++i) {
            ok = (d[i] = hex_digit(hex[static_cast<std::size_t>(i) + 1])) >= 0;
        }
        if (!ok) {
            throw sol::error("palette color '" + name + "' must be \"#RRGGBB\"");
        }
        out[name] = {static_cast<std::uint8_t>(d[0] * 16 + d[1]),
                     static_cast<std::uint8_t>(d[2] * 16 + d[3]),
                     static_cast<std::uint8_t>(d[4] * 16 + d[5])};
    }
    return out;
}

} // namespace

struct Runtime::Impl {
    ModalInput& input;
    CommandRegistry& reg;
    MenuBar* bar = nullptr;
    Workspace* ws = nullptr;
    // While a config file runs, vk.action / vk.theme settings collect here and apply as
    // one batch when it finishes (and only if it succeeds).
    int collecting = 0;
    std::map<std::string, ActionSettings> actions;
    std::map<std::string, Rgb8> colors;
    sol::state L;

    explicit Impl(ModalInput& in, MenuBar* menu) : input(in), reg(in.registry()), bar(menu) {
        L.open_libraries(sol::lib::base,
                         sol::lib::package,
                         sol::lib::string,
                         sol::lib::table,
                         sol::lib::math,
                         sol::lib::utf8,
                         sol::lib::os,
                         sol::lib::io);
        setup_api();
        add_commands();
    }

    // Everything holding a Lua reference must go before `L` closes.
    ~Impl() {
        input.unmap_owned_by(this);
        reg.remove_owned_by(this);
        if (bar) {
            bar->remove_owned_by(this);
        }
    }

    void apply_leader() {
        const sol::table g = L.get<sol::table>("vk").get<sol::table>("g");
        const sol::optional<std::string> leader = g.get<sol::optional<std::string>>("mapleader");
        if (leader && !leader->empty()) {
            const auto keys = parse_keys(*leader);
            if (!keys.empty()) {
                input.options().leader = keys.front().key;
            }
        }
    }

    void menu_checked(MenuEntry& e, const sol::object& value) {
        if (value.get_type() == sol::type::none || value.get_type() == sol::type::nil) {
            return;
        }
        if (value.is<bool>()) {
            const bool on = value.as<bool>();
            e.checked = [on] { return on; };
            return;
        }
        if (value.is<sol::protected_function>()) {
            sol::protected_function f = value.as<sol::protected_function>();
            e.checked = [f] {
                auto r = f();
                if (!r.valid()) {
                    return false;
                }
                try {
                    return r.get<bool>();
                } catch (...) {
                    return false;
                }
            };
            return;
        }
        throw sol::error("menu checked must be a function or a boolean");
    }

    void menu_add(const std::string& menu_label, MenuEntry entry) {
        if (!bar) {
            throw sol::error("vk.menu needs a MenuBar");
        }
        if (entry.label.empty()) {
            throw sol::error("menu entry needs a label");
        }
        entry.owner = this;
        bar->add(menu_label, std::move(entry));
    }

    void menu_add_table(const std::string& menu_label, const sol::table& spec) {
        MenuEntry e;
        e.label = spec.get_or<std::string>("label", "");
        e.command = spec.get_or<std::string>("cmd", "");
        if (e.command.empty()) {
            e.command = spec.get_or<std::string>("command", "");
        }
        e.keys = spec.get_or<std::string>("keys", "");
        menu_checked(e, spec.get<sol::object>("checked"));
        menu_add(menu_label, std::move(e));
    }

    void menu_add_positional(const std::string& menu_label,
                             const std::string& label,
                             const std::string& command,
                             sol::optional<sol::table> opts) {
        MenuEntry e;
        e.label = label;
        e.command = command;
        if (opts) {
            e.keys = opts->get_or<std::string>("keys", "");
            menu_checked(e, opts->get<sol::object>("checked"));
        }
        menu_add(menu_label, std::move(e));
    }

    const void* managed() const { return ws ? ws->action_owner() : nullptr; }

    // Actions (Workspace::register_action) own their shortcut, command and menu item.
    void guard_keys(Mode m, const std::string& lhs) {
        const Keymap* map = input.keymap(m);
        const KeyAction* a = map && managed() ? map->find(parse_keys(lhs, input.options().leader)) : nullptr;
        if (a && a->owner == managed()) {
            throw sol::error("'" + lhs + "' is the shortcut of action " + a->desc +
                             "; use vk.action.configure");
        }
    }

    void guard_command(const std::string& name) {
        const CommandInfo* c = managed() ? reg.find(name) : nullptr;
        if (c && c->name == name && c->owner == managed()) {
            throw sol::error("command " + name + " belongs to an action; use vk.action.configure");
        }
    }

    void keymap_set(const sol::object& mode,
                    const std::string& lhs,
                    const sol::object& rhs,
                    sol::optional<sol::table> opts) {
        apply_leader();
        for (Mode m : modes_of(mode)) {
            guard_keys(m, lhs);
        }
        KeyAction a;
        a.owner = this;
        if (opts) {
            a.desc = opts->get_or<std::string>("desc", "");
        }
        if (rhs.is<std::string>()) {
            a.keys = parse_keys(rhs.as<std::string>(), input.options().leader);
        } else if (rhs.is<sol::protected_function>()) {
            sol::protected_function f = rhs.as<sol::protected_function>();
            a.fn = [f](int count) -> CommandResult {
                auto r = f(count);
                return r.valid() ? CommandResult{} : failed(r);
            };
        } else {
            throw sol::error("rhs must be a key string or a function");
        }
        for (Mode m : modes_of(mode)) {
            input.map(m, lhs, a);
        }
    }

    void keymap_del(const sol::object& mode, const std::string& lhs) {
        apply_leader();
        for (Mode m : modes_of(mode)) {
            guard_keys(m, lhs);
        }
        for (Mode m : modes_of(mode)) {
            input.unmap(m, lhs);
        }
    }

    void
    create_user_command(const std::string& name, const sol::object& cmd, sol::optional<sol::table> opts) {
        const bool no_args = opts && nargs_zero(opts->get<sol::object>("nargs"));
        const std::string desc = opts ? opts->get_or<std::string>("desc", "") : "";
        CommandFn fn;
        if (cmd.is<std::string>()) {
            const std::string line = cmd.as<std::string>();
            fn = [this, line, no_args](const CommandArgs& a) -> CommandResult {
                if (no_args && !a.args.empty()) {
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
                }
                return reg.run(line);
            };
        } else if (cmd.is<sol::protected_function>()) {
            sol::protected_function f = cmd.as<sol::protected_function>();
            fn = [this, f, no_args](const CommandArgs& a) -> CommandResult {
                if (no_args && !a.args.empty()) {
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
                }
                sol::table t = L.create_table();
                t["args"] = std::string(a.args);
                t["fargs"] = sol::as_table(split_words(a.args));
                t["bang"] = a.bang;
                auto r = f(t);
                return r.valid() ? CommandResult{} : failed(r);
            };
        } else {
            throw sol::error("command must be a string or a function");
        }
        guard_command(name);
        const bool upper = !name.empty() && name[0] >= 'A' && name[0] <= 'Z';
        if (!upper || !reg.add(name, std::move(fn), {.help = desc, .owner = this})) {
            throw sol::error("invalid command name '" + name +
                             "': user commands start with an uppercase letter and use only "
                             "letters and digits");
        }
    }

    void setup_api() {
        sol::table vk = L.create_named_table("vk");
        vk["g"] = L.create_table();

        sol::table o = L.create_table();
        sol::table o_meta = L.create_table();
        o_meta["__index"] = [this](sol::table, const std::string& k) -> sol::object {
            if (k == "timeoutlen") {
                return sol::make_object(L, input.options().timeout_ms);
            }
            return sol::lua_nil;
        };
        o_meta["__newindex"] = [this](sol::table, const std::string& k, const sol::object& v) {
            if (k != "timeoutlen") {
                throw sol::error("unknown option '" + k + "'");
            }
            if (!v.is<int>() || v.as<int>() < 0) {
                throw sol::error("timeoutlen must be a number >= 0");
            }
            input.options().timeout_ms = v.as<int>();
        };
        o[sol::metatable_key] = o_meta;
        vk["o"] = o;

        sol::table keymap = L.create_table();
        keymap["set"] = [this](const sol::object& mode,
                               const std::string& lhs,
                               const sol::object& rhs,
                               sol::optional<sol::table> opts) { keymap_set(mode, lhs, rhs, opts); };
        keymap["del"] = [this](const sol::object& mode, const std::string& lhs) { keymap_del(mode, lhs); };
        vk["keymap"] = keymap;

        sol::table api = L.create_table();
        api["create_user_command"] =
            [this](const std::string& name, const sol::object& cmd, sol::optional<sol::table> opts) {
                create_user_command(name, cmd, opts);
            };
        api["del_user_command"] = [this](const std::string& name) {
            guard_command(name);
            reg.remove(name);
        };
        vk["api"] = api;

        sol::table menu = L.create_table();
        menu["add"] = sol::overload(
            [this](const std::string& menu_label, const sol::table& spec) {
                menu_add_table(menu_label, spec);
            },
            [this](const std::string& menu_label, const std::string& label, const std::string& command) {
                menu_add_positional(menu_label, label, command, std::nullopt);
            },
            [this](const std::string& menu_label,
                   const std::string& label,
                   const std::string& command,
                   const sol::table& opts) { menu_add_positional(menu_label, label, command, opts); });
        menu["rule"] = [this](const std::string& menu_label) {
            if (!bar) {
                throw sol::error("vk.menu needs a MenuBar");
            }
            bar->add_separator(menu_label, this);
        };
        menu["remove"] = [this](const std::string& menu_label, const std::string& label) {
            if (!bar) {
                return false;
            }
            for (const auto& m : bar->menus) {
                for (const auto& e : m.entries) {
                    if (m.label == menu_label && e.label == label && managed() && e.owner == managed()) {
                        throw sol::error("menu item " + label + " belongs to action " + e.command +
                                         "; use vk.action.configure");
                    }
                }
            }
            return bar->remove(menu_label, label);
        };
        vk["menu"] = menu;

        vk["cmd"] = [this](const std::string& line) {
            const CommandResult r = reg.run(line);
            if (!r.ok) {
                throw sol::error(r.message);
            }
            if (!r.message.empty()) {
                input.echo(r.message);
            }
        };
        vk["notify"] = [this](const std::string& msg, sol::optional<std::string> level) {
            if (level == "error") {
                input.echo(msg, false);
            } else if (level == "warn") {
                input.echo("warning: " + msg);
            } else {
                input.echo(msg);
            }
        };
        L["print"] = [this](sol::variadic_args va) {
            sol::protected_function tostring = L.get<sol::protected_function>("tostring");
            std::string line;
            bool first = true;
            for (auto v : va) {
                if (!first) {
                    line += '\t';
                }
                first = false;
                sol::protected_function_result r = tostring(v);
                line += r.valid() ? r.get<std::string>() : std::string("?");
            }
            input.print(std::move(line));
        };
    }

    void add_commands();

    // Validated as a batch by the Workspace: a failure keeps the active settings.
    CommandResult apply_settings() {
        apply_leader();
        if (auto r = ws->configure_actions(actions); !r.ok) {
            return r;
        }
        return ws->configure_palette(colors);
    }

    void setup_settings_api() {
        sol::table action = L.create_table();
        action["configure"] = [this](const std::string& name, const sol::table& t) {
            auto settings = action_settings(t);
            if (collecting) {
                actions[name] = std::move(settings);
                return;
            }
            apply_leader();
            auto next = ws->action_settings();
            next[name] = std::move(settings);
            if (auto r = ws->configure_actions(std::move(next)); !r.ok) {
                throw sol::error(r.message);
            }
        };
        L["vk"]["action"] = action;
        sol::table theme = L.create_table();
        theme["configure"] = [this](const sol::table& t) {
            auto next = collecting ? colors : ws->palette_overrides();
            for (auto& [k, v] : palette_settings(t)) {
                next[k] = v;
            }
            if (collecting) {
                colors = std::move(next);
                return;
            }
            const auto r = ws->configure_palette(std::move(next));
            if (!r.ok) {
                throw sol::error(r.message);
            }
            if (!r.message.empty()) {
                input.echo(r.message);
            }
        };
        L["vk"]["theme"] = theme;
        sol::table settings = L.create_table();
        settings["set"] = [this](const std::string& path, const sol::object& value) {
            SettingValue v;
            if (value.is<bool>()) {
                v = value.as<bool>();
            } else if (value.get_type() == sol::type::number) {
                const double d = value.as<double>();
                if (d != static_cast<double>(static_cast<int>(d))) {
                    throw sol::error(path + ": not a whole number");
                }
                v = static_cast<int>(d);
            } else if (value.is<std::string>()) {
                v = value.as<std::string>();
            } else {
                throw sol::error(path + ": a boolean, number or string");
            }
            const auto r = ws->settings().set(path, std::move(v));
            if (!r.ok) {
                throw sol::error(r.message);
            }
        };
        settings["get"] = [this](const std::string& path) -> sol::object {
            const auto v = ws->settings().value(path);
            if (!v) {
                return sol::lua_nil;
            }
            return std::visit([&](const auto& x) { return sol::make_object(L, x); }, *v);
        };
        L["vk"]["settings"] = settings;
    }
};

void Runtime::Impl::add_commands() {
    reg.add("lua",
            [this](const CommandArgs& a) -> CommandResult {
                std::string code(a.args);
                if (!code.empty() && code.front() == '=') {
                    code = "print(" + code.substr(1) + ")";
                }
                auto r = L.safe_script(code, sol::script_pass_on_error, "=(lua)");
                return r.valid() ? CommandResult{} : failed(r);
            },
            {.min_abbrev = 3, .help = "run Lua code; :lua =expr prints the value", .owner = this});
    auto source = [this](const CommandArgs& a) -> CommandResult {
        const std::string path(a.args);
        if (path.empty()) {
            return {false, "E471: Argument required"};
        }
        if (!std::filesystem::exists(path)) {
            return {false, "E484: Can't open file " + path};
        }
        if (ws && collecting++ == 0) {
            actions.clear();
            colors.clear();
        }
        auto r = L.safe_script_file(path, sol::script_pass_on_error);
        CommandResult result = r.valid() ? CommandResult{} : failed(r);
        if (ws && --collecting == 0 && result.ok) {
            result = apply_settings();
        }
        return result;
    };
    reg.add("source", source, {.min_abbrev = 2, .help = "run a Lua file", .owner = this});
    reg.add("luafile", source, {.min_abbrev = 4, .help = "run a Lua file", .owner = this});
}

Runtime::Runtime(ModalInput& input, MenuBar* menu) : impl_(std::make_unique<Impl>(input, menu)) {
}

Runtime::Runtime(Workspace& ws) : Runtime(ws.input(), &ws.menu_bar()) {
    impl_->ws = &ws;
    impl_->setup_settings_api();
    auto workspace = impl_->L.create_table();
    workspace["configure"] = [&ws](const sol::table& t) {
        const auto spec = layout_spec(t);
        if (auto r = ws.configure_layout(spec); !r.ok) {
            // A reload cannot rebuild live pages: the new layout waits for a restart.
            if (!r.message.starts_with("Layout already in use")) {
                throw sol::error(r.message);
            }
            ws.input().echo("note: workspace layout changes apply after a restart");
        }
    };
    impl_->L["vk"]["workspace"] = workspace;
}

Runtime::~Runtime() = default;

CommandResult Runtime::run(std::string_view code, std::string_view chunk_name) {
    auto r = impl_->L.safe_script(code, sol::script_pass_on_error, std::string(chunk_name));
    return r.valid() ? CommandResult{} : failed(r);
}

CommandResult Runtime::run_file(const std::string& path) {
    return impl_->reg.run("source " + path);
}

CommandResult Runtime::load_config(const std::string& path) {
    if (!std::filesystem::exists(path)) {
        return {};
    }
    return run_file(path);
}

CommandResult Runtime::load_configs(const std::vector<std::string>& paths) {
    auto& impl = *impl_;
    if (impl.ws && impl.collecting++ == 0) {
        impl.actions.clear();
        impl.colors.clear();
    }
    CommandResult result;
    for (const auto& path : paths) {
        if (path.empty() || !std::filesystem::exists(path)) {
            continue;
        }
        result = run_file(path);
        if (!result.ok) {
            break;
        }
    }
    if (impl.ws && --impl.collecting == 0 && result.ok) {
        result = impl.apply_settings();
    }
    return result;
}

std::string default_config_path(std::string_view app_name) {
    const std::string app(app_name);
#ifdef _WIN32
    // %LOCALAPPDATA%\<app>\init.lua, where Neovim keeps its config on Windows.
    if (const char* local = std::getenv("LOCALAPPDATA"); local && *local) {
        return std::string(local) + "\\" + app + "\\init.lua";
    }
#endif
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return std::string(xdg) + "/" + app + "/init.lua";
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::string(home) + "/.config/" + app + "/init.lua";
    }
    return app + "/init.lua";
}

} // namespace kr::ui::lua
