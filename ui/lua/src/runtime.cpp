#include "korin/ui/lua/runtime.h"

#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#define SOL_ALL_SAFETIES_ON 1 // NOLINT(readability-identifier-naming): third-party switch
#define SOL_PRINT_ERRORS 0    // NOLINT(readability-identifier-naming): third-party switch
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

static int widthSetting(const sol::table& t, const char* key, int fallback) {
    const auto n = setting(t, key, static_cast<lua_Integer>(fallback));
    if (n < 1 || n > 65535) {
        throw sol::error("Workspace width must be between 1 and 65535");
    }
    return static_cast<int>(n);
}

static std::size_t sequenceSize(const sol::table& t) {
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

static void checkKeys(const sol::table& t, std::initializer_list<std::string_view> keys) {
    for (const auto& [key, value] : t) {
        if (!key.is<std::string>() ||
            std::find(keys.begin(), keys.end(), key.as<std::string>()) == keys.end()) {
            throw sol::error("Unknown workspace setting");
        }
    }
}

static WorkspaceLayout layoutSpec(const sol::table& t) {
    checkKeys(t, {"width", "initial", "open_sidebar", "tabs", "pages"});
    WorkspaceLayout spec;
    spec.width = widthSetting(t, "width", spec.width);
    spec.initial = setting(t, "initial", spec.initial);
    spec.openSidebar = setting(t, "open_sidebar", true);
    if (auto tabs = t.get<sol::object>("tabs"); tabs.valid()) {
        if (!tabs.is<sol::table>()) {
            throw sol::error("Expected tabs array");
        }
        auto a = tabs.as<sol::table>();
        spec.tabs.clear();
        const auto n = sequenceSize(a);
        for (std::size_t i = 1; i <= n; ++i) {
            spec.tabs.push_back(a.get<std::string>(i));
        }
    }
    if (auto pages = t.get<sol::object>("pages"); pages.valid()) {
        if (!pages.is<sol::table>()) {
            throw sol::error("Expected pages array");
        }
        auto a = pages.as<sol::table>();
        const auto n = sequenceSize(a);
        for (std::size_t i = 1; i <= n; ++i) {
            auto p = a.get<sol::table>(i);
            checkKeys(p, {"name", "center", "right", "right_width"});
            spec.pages.push_back({setting(p, "name", std::string{}),
                                  setting(p, "center", std::string{}),
                                  setting(p, "right", std::string{}),
                                  widthSetting(p, "right_width", 38)});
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

std::vector<std::string> splitWords(std::string_view s) {
    std::vector<std::string> out;
    std::istringstream in{std::string(s)};
    for (std::string w; in >> w;) {
        out.push_back(w);
    }
    return out;
}

Mode modeOf(const std::string& m) {
    if (m == "n") {
        return Mode::Normal;
    }
    if (m == "i") {
        return Mode::Insert;
    }
    if (m == "c") {
        return Mode::Command;
    }
    throw sol::error("unknown mode '" + m + "' (use \"n\", \"i\" or \"c\")");
}

std::vector<Mode> modesOf(const sol::object& o) {
    std::vector<Mode> out;
    if (o.is<std::string>()) {
        out.push_back(modeOf(o.as<std::string>()));
    } else if (o.is<sol::table>()) {
        for (const auto& [k, v] : o.as<sol::table>()) {
            out.push_back(modeOf(v.as<std::string>()));
        }
    } else {
        throw sol::error("mode must be a string or a list of strings");
    }
    return out;
}

bool nargsZero(const sol::object& o) {
    if (o.is<int>()) {
        return o.as<int>() == 0;
    }
    if (o.is<std::string>()) {
        return o.as<std::string>() == "0";
    }
    return false;
}

ActionSettings actionSettings(const sol::table& t) {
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

int hexDigit(char c) {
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

std::map<std::string, Rgb8> paletteSettings(const sol::table& t) {
    std::map<std::string, Rgb8> out;
    for (const auto& [key, value] : t) {
        if (!key.is<std::string>()) {
            throw sol::error("palette colors are named");
        }
        const auto name = key.as<std::string>();
        bool known = false;
        for (int i = 0; i < kTokenCount; ++i) {
            known |= tokenName(static_cast<Token>(i)) == name;
        }
        if (!known) {
            throw sol::error("unknown palette color '" + name + "'");
        }
        const auto hex = value.is<std::string>() ? value.as<std::string>() : std::string();
        int d[6];
        bool ok = hex.size() == 7 && hex[0] == '#';
        for (int i = 0; ok && i < 6; ++i) {
            ok = (d[i] = hexDigit(hex[static_cast<std::size_t>(i) + 1])) >= 0;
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
    sol::state l;

    explicit Impl(ModalInput& in, MenuBar* menu) : input(in), reg(in.registry()), bar(menu) {
        l.open_libraries(sol::lib::base,
                         sol::lib::package,
                         sol::lib::string,
                         sol::lib::table,
                         sol::lib::math,
                         sol::lib::utf8,
                         sol::lib::os,
                         sol::lib::io);
        setupApi();
        addCommands();
    }

    // Everything holding a Lua reference must go before `L` closes.
    ~Impl() {
        input.unmapOwnedBy(this);
        reg.removeOwnedBy(this);
        if (bar) {
            bar->removeOwnedBy(this);
        }
    }

    void applyLeader() {
        const sol::table g = l.get<sol::table>("vk").get<sol::table>("g");
        const sol::optional<std::string> leader = g.get<sol::optional<std::string>>("mapleader");
        if (leader && !leader->empty()) {
            const auto keys = parseKeys(*leader);
            if (!keys.empty()) {
                input.options().leader = keys.front().key;
            }
        }
    }

    void menuChecked(MenuEntry& e, const sol::object& value) {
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

    void menuAdd(const std::string& menuLabel, MenuEntry entry) {
        if (!bar) {
            throw sol::error("vk.menu needs a MenuBar");
        }
        if (entry.label.empty()) {
            throw sol::error("menu entry needs a label");
        }
        entry.owner = this;
        bar->add(menuLabel, std::move(entry));
    }

    void menuAddTable(const std::string& menuLabel, const sol::table& spec) {
        MenuEntry e;
        e.label = spec.get_or<std::string>("label", "");
        e.command = spec.get_or<std::string>("cmd", "");
        if (e.command.empty()) {
            e.command = spec.get_or<std::string>("command", "");
        }
        e.keys = spec.get_or<std::string>("keys", "");
        menuChecked(e, spec.get<sol::object>("checked"));
        menuAdd(menuLabel, std::move(e));
    }

    void menuAddPositional(const std::string& menuLabel,
                           const std::string& label,
                           const std::string& command,
                           sol::optional<sol::table> opts) {
        MenuEntry e;
        e.label = label;
        e.command = command;
        if (opts) {
            e.keys = opts->get_or<std::string>("keys", "");
            menuChecked(e, opts->get<sol::object>("checked"));
        }
        menuAdd(menuLabel, std::move(e));
    }

    const void* managed() const { return ws ? ws->actionOwner() : nullptr; }

    // Actions (Workspace::registerAction) own their shortcut, command and menu item.
    void guardKeys(Mode m, const std::string& lhs) {
        const Keymap* map = input.keymap(m);
        const KeyAction* a = map && managed() ? map->find(parseKeys(lhs, input.options().leader)) : nullptr;
        if (a && a->owner == managed()) {
            throw sol::error("'" + lhs + "' is the shortcut of action " + a->desc +
                             "; use vk.action.configure");
        }
    }

    void guardCommand(const std::string& name) {
        const CommandInfo* c = managed() ? reg.find(name) : nullptr;
        if (c && c->name == name && c->owner == managed()) {
            throw sol::error("command " + name + " belongs to an action; use vk.action.configure");
        }
    }

    void keymapSet(const sol::object& mode,
                   const std::string& lhs,
                   const sol::object& rhs,
                   sol::optional<sol::table> opts) {
        applyLeader();
        for (Mode m : modesOf(mode)) {
            guardKeys(m, lhs);
        }
        KeyAction a;
        a.owner = this;
        if (opts) {
            a.desc = opts->get_or<std::string>("desc", "");
        }
        if (rhs.is<std::string>()) {
            a.keys = parseKeys(rhs.as<std::string>(), input.options().leader);
        } else if (rhs.is<sol::protected_function>()) {
            sol::protected_function f = rhs.as<sol::protected_function>();
            a.fn = [f](int count) -> CommandResult {
                auto r = f(count);
                return r.valid() ? CommandResult{} : failed(r);
            };
        } else {
            throw sol::error("rhs must be a key string or a function");
        }
        for (Mode m : modesOf(mode)) {
            input.map(m, lhs, a);
        }
    }

    void keymapDel(const sol::object& mode, const std::string& lhs) {
        applyLeader();
        for (Mode m : modesOf(mode)) {
            guardKeys(m, lhs);
        }
        for (Mode m : modesOf(mode)) {
            input.unmap(m, lhs);
        }
    }

    void createUserCommand(const std::string& name, const sol::object& cmd, sol::optional<sol::table> opts) {
        const bool noArgs = opts && nargsZero(opts->get<sol::object>("nargs"));
        const std::string desc = opts ? opts->get_or<std::string>("desc", "") : "";
        CommandFn fn;
        if (cmd.is<std::string>()) {
            const std::string line = cmd.as<std::string>();
            fn = [this, line, noArgs](const CommandArgs& a) -> CommandResult {
                if (noArgs && !a.args.empty()) {
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
                }
                return reg.run(line);
            };
        } else if (cmd.is<sol::protected_function>()) {
            sol::protected_function f = cmd.as<sol::protected_function>();
            fn = [this, f, noArgs](const CommandArgs& a) -> CommandResult {
                if (noArgs && !a.args.empty()) {
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
                }
                sol::table t = l.create_table();
                t["args"] = std::string(a.args);
                t["fargs"] = sol::as_table(splitWords(a.args));
                t["bang"] = a.bang;
                auto r = f(t);
                return r.valid() ? CommandResult{} : failed(r);
            };
        } else {
            throw sol::error("command must be a string or a function");
        }
        guardCommand(name);
        const bool upper = !name.empty() && name[0] >= 'A' && name[0] <= 'Z';
        if (!upper || !reg.add(name, std::move(fn), {.help = desc, .owner = this})) {
            throw sol::error("invalid command name '" + name +
                             "': user commands start with an uppercase letter and use only "
                             "letters and digits");
        }
    }

    void setupApi() {
        sol::table vk = l.create_named_table("vk");
        vk["g"] = l.create_table();

        sol::table o = l.create_table();
        sol::table oMeta = l.create_table();
        oMeta["__index"] = [this](sol::table, const std::string& k) -> sol::object {
            if (k == "timeoutlen") {
                return sol::make_object(l, input.options().timeoutMs);
            }
            return sol::lua_nil;
        };
        oMeta["__newindex"] = [this](sol::table, const std::string& k, const sol::object& v) {
            if (k != "timeoutlen") {
                throw sol::error("unknown option '" + k + "'");
            }
            if (!v.is<int>() || v.as<int>() < 0) {
                throw sol::error("timeoutlen must be a number >= 0");
            }
            input.options().timeoutMs = v.as<int>();
        };
        o[sol::metatable_key] = oMeta;
        vk["o"] = o;

        sol::table keymap = l.create_table();
        keymap["set"] = [this](const sol::object& mode,
                               const std::string& lhs,
                               const sol::object& rhs,
                               sol::optional<sol::table> opts) { keymapSet(mode, lhs, rhs, opts); };
        keymap["del"] = [this](const sol::object& mode, const std::string& lhs) { keymapDel(mode, lhs); };
        vk["keymap"] = keymap;

        sol::table api = l.create_table();
        api["create_user_command"] =
            [this](const std::string& name, const sol::object& cmd, sol::optional<sol::table> opts) {
                createUserCommand(name, cmd, opts);
            };
        api["del_user_command"] = [this](const std::string& name) {
            guardCommand(name);
            reg.remove(name);
        };
        vk["api"] = api;

        sol::table menu = l.create_table();
        menu["add"] = sol::overload(
            [this](const std::string& menuLabel, const sol::table& spec) { menuAddTable(menuLabel, spec); },
            [this](const std::string& menuLabel, const std::string& label, const std::string& command) {
                menuAddPositional(menuLabel, label, command, std::nullopt);
            },
            [this](const std::string& menuLabel,
                   const std::string& label,
                   const std::string& command,
                   const sol::table& opts) { menuAddPositional(menuLabel, label, command, opts); });
        menu["rule"] = [this](const std::string& menuLabel) {
            if (!bar) {
                throw sol::error("vk.menu needs a MenuBar");
            }
            bar->addSeparator(menuLabel, this);
        };
        menu["remove"] = [this](const std::string& menuLabel, const std::string& label) {
            if (!bar) {
                return false;
            }
            for (const auto& m : bar->menus) {
                for (const auto& e : m.entries) {
                    if (m.label == menuLabel && e.label == label && managed() && e.owner == managed()) {
                        throw sol::error("menu item " + label + " belongs to action " + e.command +
                                         "; use vk.action.configure");
                    }
                }
            }
            return bar->remove(menuLabel, label);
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
        l["print"] = [this](sol::variadic_args va) {
            sol::protected_function tostring = l.get<sol::protected_function>("tostring");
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

    void addCommands();

    // Validated as a batch by the Workspace: a failure keeps the active settings.
    CommandResult applySettings() {
        applyLeader();
        if (auto r = ws->configureActions(actions); !r.ok) {
            return r;
        }
        return ws->configurePalette(colors);
    }

    void setupSettingsApi() {
        sol::table action = l.create_table();
        action["configure"] = [this](const std::string& name, const sol::table& t) {
            auto settings = actionSettings(t);
            if (collecting) {
                actions[name] = std::move(settings);
                return;
            }
            applyLeader();
            auto next = ws->actionSettings();
            next[name] = std::move(settings);
            if (auto r = ws->configureActions(std::move(next)); !r.ok) {
                throw sol::error(r.message);
            }
        };
        l["vk"]["action"] = action;
        sol::table theme = l.create_table();
        theme["configure"] = [this](const sol::table& t) {
            auto next = collecting ? colors : ws->paletteOverrides();
            for (auto& [k, v] : paletteSettings(t)) {
                next[k] = v;
            }
            if (collecting) {
                colors = std::move(next);
                return;
            }
            const auto r = ws->configurePalette(std::move(next));
            if (!r.ok) {
                throw sol::error(r.message);
            }
            if (!r.message.empty()) {
                input.echo(r.message);
            }
        };
        l["vk"]["theme"] = theme;
        sol::table settings = l.create_table();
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
            return std::visit([&](const auto& x) { return sol::make_object(l, x); }, *v);
        };
        l["vk"]["settings"] = settings;
    }
};

void Runtime::Impl::addCommands() {
    reg.add("lua",
            [this](const CommandArgs& a) -> CommandResult {
                std::string code(a.args);
                if (!code.empty() && code.front() == '=') {
                    code = "print(" + code.substr(1) + ")";
                }
                auto r = l.safe_script(code, sol::script_pass_on_error, "=(lua)");
                return r.valid() ? CommandResult{} : failed(r);
            },
            {.minAbbrev = 3, .help = "run Lua code; :lua =expr prints the value", .owner = this});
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
        auto r = l.safe_script_file(path, sol::script_pass_on_error);
        CommandResult result = r.valid() ? CommandResult{} : failed(r);
        if (ws && --collecting == 0 && result.ok) {
            result = applySettings();
        }
        return result;
    };
    reg.add("source", source, {.minAbbrev = 2, .help = "run a Lua file", .owner = this});
    reg.add("luafile", source, {.minAbbrev = 4, .help = "run a Lua file", .owner = this});
}

Runtime::Runtime(ModalInput& input, MenuBar* menu) : m_impl(std::make_unique<Impl>(input, menu)) {
}

Runtime::Runtime(Workspace& ws) : Runtime(ws.input(), &ws.menuBar()) {
    m_impl->ws = &ws;
    m_impl->setupSettingsApi();
    auto workspace = m_impl->l.create_table();
    workspace["configure"] = [&ws](const sol::table& t) {
        const auto spec = layoutSpec(t);
        if (auto r = ws.configureLayout(spec); !r.ok) {
            // A reload cannot rebuild live pages: the new layout waits for a restart.
            if (!r.message.starts_with("Layout already in use")) {
                throw sol::error(r.message);
            }
            ws.input().echo("note: workspace layout changes apply after a restart");
        }
    };
    m_impl->l["vk"]["workspace"] = workspace;
}

Runtime::~Runtime() = default;

CommandResult Runtime::run(std::string_view code, std::string_view chunkName) {
    auto r = m_impl->l.safe_script(code, sol::script_pass_on_error, std::string(chunkName));
    return r.valid() ? CommandResult{} : failed(r);
}

CommandResult Runtime::runFile(const std::string& path) {
    return m_impl->reg.run("source " + path);
}

CommandResult Runtime::loadConfig(const std::string& path) {
    if (!std::filesystem::exists(path)) {
        return {};
    }
    return runFile(path);
}

CommandResult Runtime::loadConfigs(const std::vector<std::string>& paths) {
    auto& impl = *m_impl;
    if (impl.ws && impl.collecting++ == 0) {
        impl.actions.clear();
        impl.colors.clear();
    }
    CommandResult result;
    for (const auto& path : paths) {
        if (path.empty() || !std::filesystem::exists(path)) {
            continue;
        }
        result = runFile(path);
        if (!result.ok) {
            break;
        }
    }
    if (impl.ws && --impl.collecting == 0 && result.ok) {
        result = impl.applySettings();
    }
    return result;
}

std::string defaultConfigPath(std::string_view appName) {
    const std::string app(appName);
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
