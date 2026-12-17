#include "vimkorin/lua/runtime.hpp"

#include "vimkorin/key_notation.hpp"

#define SOL_ALL_SAFETIES_ON 1
#define SOL_PRINT_ERRORS 0
#include <sol/sol.hpp>

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <vector>

namespace vimkorin::lua {

namespace {

CommandResult failed(const sol::protected_function_result& r) {
    const sol::error e = r;
    std::string msg = e.what();
    // sol2 wraps errors raised from C++ as "lua: error: <message>".
    for (const std::string_view prefix : {"lua: error: "})
        if (msg.starts_with(prefix)) msg.erase(0, prefix.size());
    // The command line holds one line: keep the message, drop the stack traceback.
    if (const auto nl = msg.find('\n'); nl != std::string::npos) msg.resize(nl);
    return {false, msg};
}

std::vector<std::string> split_words(std::string_view s) {
    std::vector<std::string> out;
    std::istringstream in{std::string(s)};
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

Mode mode_of(const std::string& m) {
    if (m == "n") return Mode::normal;
    if (m == "i") return Mode::insert;
    if (m == "c") return Mode::command;
    throw sol::error("unknown mode '" + m + "' (use \"n\", \"i\" or \"c\")");
}

std::vector<Mode> modes_of(const sol::object& o) {
    std::vector<Mode> out;
    if (o.is<std::string>()) {
        out.push_back(mode_of(o.as<std::string>()));
    } else if (o.is<sol::table>()) {
        for (const auto& [k, v] : o.as<sol::table>()) out.push_back(mode_of(v.as<std::string>()));
    } else {
        throw sol::error("mode must be a string or a list of strings");
    }
    return out;
}

bool nargs_zero(const sol::object& o) {
    if (o.is<int>()) return o.as<int>() == 0;
    if (o.is<std::string>()) return o.as<std::string>() == "0";
    return false;
}

}  // namespace

struct Runtime::Impl {
    ModalInput& input;
    CommandRegistry& reg;
    MenuBar* bar = nullptr;
    sol::state L;

    explicit Impl(ModalInput& in, MenuBar* menu) : input(in), reg(in.registry()), bar(menu) {
        L.open_libraries(sol::lib::base, sol::lib::package, sol::lib::string, sol::lib::table,
                         sol::lib::math, sol::lib::utf8, sol::lib::os, sol::lib::io);
        setup_api();
        add_commands();
    }

    // Everything holding a Lua reference must go before `L` closes.
    ~Impl() {
        input.unmap_owned_by(this);
        reg.remove_owned_by(this);
        if (bar) bar->remove_owned_by(this);
    }

    void apply_leader() {
        const sol::table g = L.get<sol::table>("vk").get<sol::table>("g");
        const sol::optional<std::string> leader = g.get<sol::optional<std::string>>("mapleader");
        if (leader && !leader->empty()) {
            const auto keys = parse_keys(*leader);
            if (!keys.empty()) input.options().leader = keys.front().key;
        }
    }

    void menu_checked(MenuEntry& e, const sol::object& value) {
        if (value.get_type() == sol::type::none || value.get_type() == sol::type::nil) return;
        if (value.is<bool>()) {
            const bool on = value.as<bool>();
            e.checked = [on] { return on; };
            return;
        }
        if (value.is<sol::protected_function>()) {
            sol::protected_function f = value.as<sol::protected_function>();
            e.checked = [f] {
                auto r = f();
                if (!r.valid()) return false;
                try { return r.get<bool>(); }
                catch (...) { return false; }
            };
            return;
        }
        throw sol::error("menu checked must be a function or a boolean");
    }

    void menu_add(const std::string& menu_label, MenuEntry entry) {
        if (!bar) throw sol::error("vk.menu needs a MenuBar");
        if (entry.label.empty()) throw sol::error("menu entry needs a label");
        entry.owner = this;
        bar->add(menu_label, std::move(entry));
    }

    void menu_add_table(const std::string& menu_label, const sol::table& spec) {
        MenuEntry e;
        e.label = spec.get_or<std::string>("label", "");
        e.command = spec.get_or<std::string>("cmd", "");
        if (e.command.empty()) e.command = spec.get_or<std::string>("command", "");
        e.keys = spec.get_or<std::string>("keys", "");
        menu_checked(e, spec.get<sol::object>("checked"));
        menu_add(menu_label, std::move(e));
    }

    void menu_add_positional(const std::string& menu_label, const std::string& label,
                             const std::string& command, sol::optional<sol::table> opts) {
        MenuEntry e;
        e.label = label;
        e.command = command;
        if (opts) {
            e.keys = opts->get_or<std::string>("keys", "");
            menu_checked(e, opts->get<sol::object>("checked"));
        }
        menu_add(menu_label, std::move(e));
    }

    void keymap_set(const sol::object& mode, const std::string& lhs, const sol::object& rhs,
                    sol::optional<sol::table> opts) {
        apply_leader();
        KeyAction a;
        a.owner = this;
        if (opts) a.desc = opts->get_or<std::string>("desc", "");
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
        for (Mode m : modes_of(mode)) input.map(m, lhs, a);
    }

    void keymap_del(const sol::object& mode, const std::string& lhs) {
        apply_leader();
        for (Mode m : modes_of(mode)) input.unmap(m, lhs);
    }

    void create_user_command(const std::string& name, const sol::object& cmd,
                             sol::optional<sol::table> opts) {
        const bool no_args = opts && nargs_zero(opts->get<sol::object>("nargs"));
        const std::string desc = opts ? opts->get_or<std::string>("desc", "") : "";
        CommandFn fn;
        if (cmd.is<std::string>()) {
            const std::string line = cmd.as<std::string>();
            fn = [this, line, no_args](const CommandArgs& a) -> CommandResult {
                if (no_args && !a.args.empty())
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
                return reg.run(line);
            };
        } else if (cmd.is<sol::protected_function>()) {
            sol::protected_function f = cmd.as<sol::protected_function>();
            fn = [this, f, no_args](const CommandArgs& a) -> CommandResult {
                if (no_args && !a.args.empty())
                    return {false, "E488: Trailing characters: " + std::string(a.args)};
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
        const bool upper = !name.empty() && name[0] >= 'A' && name[0] <= 'Z';
        if (!upper || !reg.add(name, std::move(fn), {.help = desc, .owner = this}))
            throw sol::error("invalid command name '" + name +
                             "': user commands start with an uppercase letter and use only "
                             "letters and digits");
    }

    void setup_api() {
        sol::table vk = L.create_named_table("vk");
        vk["g"] = L.create_table();

        sol::table o = L.create_table();
        sol::table o_meta = L.create_table();
        o_meta["__index"] = [this](sol::table, const std::string& k) -> sol::object {
            if (k == "timeoutlen") return sol::make_object(L, input.options().timeout_ms);
            return sol::lua_nil;
        };
        o_meta["__newindex"] = [this](sol::table, const std::string& k, const sol::object& v) {
            if (k != "timeoutlen") throw sol::error("unknown option '" + k + "'");
            if (!v.is<int>() || v.as<int>() < 0) throw sol::error("timeoutlen must be a number >= 0");
            input.options().timeout_ms = v.as<int>();
        };
        o[sol::metatable_key] = o_meta;
        vk["o"] = o;

        sol::table keymap = L.create_table();
        keymap["set"] = [this](const sol::object& mode, const std::string& lhs,
                               const sol::object& rhs, sol::optional<sol::table> opts) {
            keymap_set(mode, lhs, rhs, opts);
        };
        keymap["del"] = [this](const sol::object& mode, const std::string& lhs) {
            keymap_del(mode, lhs);
        };
        vk["keymap"] = keymap;

        sol::table api = L.create_table();
        api["create_user_command"] = [this](const std::string& name, const sol::object& cmd,
                                            sol::optional<sol::table> opts) {
            create_user_command(name, cmd, opts);
        };
        api["del_user_command"] = [this](const std::string& name) { reg.remove(name); };
        vk["api"] = api;

        sol::table menu = L.create_table();
        menu["add"] = sol::overload(
            [this](const std::string& menu_label, const sol::table& spec) {
                menu_add_table(menu_label, spec);
            },
            [this](const std::string& menu_label, const std::string& label,
                   const std::string& command) {
                menu_add_positional(menu_label, label, command, std::nullopt);
            },
            [this](const std::string& menu_label, const std::string& label,
                   const std::string& command, const sol::table& opts) {
                menu_add_positional(menu_label, label, command, opts);
            });
        menu["rule"] = [this](const std::string& menu_label) {
            if (!bar) throw sol::error("vk.menu needs a MenuBar");
            bar->add_separator(menu_label, this);
        };
        menu["remove"] = [this](const std::string& menu_label, const std::string& label) {
            return bar ? bar->remove(menu_label, label) : false;
        };
        vk["menu"] = menu;

        vk["cmd"] = [this](const std::string& line) {
            const CommandResult r = reg.run(line);
            if (!r.ok) throw sol::error(r.message);
            if (!r.message.empty()) input.echo(r.message);
        };
        vk["notify"] = [this](const std::string& msg, sol::optional<std::string> level) {
            if (level == "error") input.echo(msg, false);
            else if (level == "warn") input.echo("warning: " + msg);
            else input.echo(msg);
        };
        L["print"] = [this](sol::variadic_args va) {
            sol::protected_function tostring = L.get<sol::protected_function>("tostring");
            std::string line;
            bool first = true;
            for (auto v : va) {
                if (!first) line += '\t';
                first = false;
                sol::protected_function_result r = tostring(v);
                line += r.valid() ? r.get<std::string>() : std::string("?");
            }
            input.print(std::move(line));
        };
    }

    void add_commands();
};

void Runtime::Impl::add_commands() {
    reg.add("lua", [this](const CommandArgs& a) -> CommandResult {
                std::string code(a.args);
                if (!code.empty() && code.front() == '=') code = "print(" + code.substr(1) + ")";
                auto r = L.safe_script(code, sol::script_pass_on_error, "=(lua)");
                return r.valid() ? CommandResult{} : failed(r);
            },
            {.min_abbrev = 3, .help = "run Lua code; :lua =expr prints the value", .owner = this});
    auto source = [this](const CommandArgs& a) -> CommandResult {
        const std::string path(a.args);
        if (path.empty()) return {false, "E471: Argument required"};
        if (!std::filesystem::exists(path)) return {false, "E484: Can't open file " + path};
        auto r = L.safe_script_file(path, sol::script_pass_on_error);
        return r.valid() ? CommandResult{} : failed(r);
    };
    reg.add("source", source, {.min_abbrev = 2, .help = "run a Lua file", .owner = this});
    reg.add("luafile", source, {.min_abbrev = 4, .help = "run a Lua file", .owner = this});
}

Runtime::Runtime(ModalInput& input, MenuBar* menu) : impl_(std::make_unique<Impl>(input, menu)) {}
Runtime::~Runtime() = default;

CommandResult Runtime::run(std::string_view code, std::string_view chunk_name) {
    auto r = impl_->L.safe_script(code, sol::script_pass_on_error, std::string(chunk_name));
    return r.valid() ? CommandResult{} : failed(r);
}

CommandResult Runtime::run_file(const std::string& path) {
    return impl_->reg.run("source " + path);
}

CommandResult Runtime::load_config(const std::string& path) {
    if (!std::filesystem::exists(path)) return {};
    return run_file(path);
}

std::string default_config_path(std::string_view app_name) {
    const std::string app(app_name);
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::string(xdg) + "/" + app + "/init.lua";
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.config/" + app + "/init.lua";
    return app + "/init.lua";
}

}  // namespace vimkorin::lua
