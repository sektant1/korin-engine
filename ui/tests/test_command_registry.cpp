#include <doctest/doctest.h>

#include "vimkorin/command_registry.hpp"

TEST_CASE("unknown commands delegate without hiding registered command errors") {
    vimkorin::CommandRegistry registry;
    std::string delegated;
    registry.set_fallback([&](std::string_view line) {
        delegated = line;
        return vimkorin::CommandResult{true, "backend"};
    });
    registry.add("write", [](const vimkorin::CommandArgs&) {
        return vimkorin::CommandResult{false, "disk full"};
    }, {.min_abbrev = 1});
    CHECK(registry.run(":w").message == "disk full");
    CHECK(delegated.empty());
    CHECK(registry.run(" %s/old/new/g").ok);
    CHECK(delegated == "%s/old/new/g");
}

using namespace vimkorin;

namespace {
struct Calls {
    std::string last;
    std::string args;
    bool bang = false;
};

CommandFn record(Calls& c, std::string name) {
    return [&c, name](const CommandArgs& a) {
        c.last = name;
        c.args = std::string(a.args);
        c.bang = a.bang;
        return CommandResult{};
    };
}
}  // namespace

TEST_CASE("built-in commands accept vim abbreviations down to min_abbrev") {
    CommandRegistry r;
    Calls c;
    REQUIRE(r.add("vsplit", record(c, "vsplit"), {.min_abbrev = 2}));
    REQUIRE(r.add("split", record(c, "split"), {.min_abbrev = 2}));
    for (const char* line : {"vs", "vsp", "vspl", "vsplit"}) {
        CAPTURE(line);
        c.last.clear();
        CHECK(r.run(line).ok);
        CHECK(c.last == "vsplit");
    }
    CHECK_FALSE(r.run("v").ok);
    CHECK_FALSE(r.run("vsplitx").ok);
    CHECK(r.run("sp").ok);
    CHECK(c.last == "split");
}

TEST_CASE("exact name wins over a prefix of a longer command") {
    CommandRegistry r;
    Calls c;
    r.add("only", record(c, "only"), {.min_abbrev = 2});
    r.add("on", record(c, "on"), {.min_abbrev = 2});
    CHECK(r.run("on").ok);
    CHECK(c.last == "on");
    CHECK(r.run("onl").ok);
    CHECK(c.last == "only");
}

TEST_CASE("user commands start uppercase and are never abbreviated") {
    CommandRegistry r;
    Calls c;
    CHECK(r.add("BuildGame", record(c, "BuildGame")));
    CHECK(r.add("Build2", record(c, "Build2")));
    CHECK(r.run("BuildGame").ok);
    CHECK(r.run("Build2").ok);
    CHECK(c.last == "Build2");
    const auto res = r.run("Build");
    CHECK_FALSE(res.ok);
    CHECK(res.message == "E492: Not an editor command: Build");
}

TEST_CASE("invalid names are rejected") {
    CommandRegistry r;
    auto fn = [](const CommandArgs&) { return CommandResult{}; };
    CHECK_FALSE(r.add("", fn));
    CHECK_FALSE(r.add("1abc", fn));
    CHECK_FALSE(r.add("build-game", fn));
    CHECK_FALSE(r.add("echo2", fn));  // built-ins are letters only, as in vim
    CHECK_FALSE(r.add("split", fn, {.min_abbrev = 9}));
    CHECK(r.add("echo", fn));          // min_abbrev 0: full name only
    CHECK_FALSE(r.run("ech").ok);
}

TEST_CASE("run parses ':', spaces, bang and arguments") {
    CommandRegistry r;
    Calls c;
    r.add("echo", record(c, "echo"), {.min_abbrev = 2});
    r.add("BuildGame", record(c, "BuildGame"));
    CHECK(r.run("  :echo   hello  world ").ok);
    CHECK(c.args == "hello  world");
    CHECK_FALSE(c.bang);
    CHECK(r.run("BuildGame! release").ok);
    CHECK(c.bang);
    CHECK(c.args == "release");
    CHECK(r.run("ec").ok);
    CHECK(c.args.empty());
}

TEST_CASE("empty line is a no-op, unknown command is E492") {
    CommandRegistry r;
    CHECK(r.run("").ok);
    CHECK(r.run("   ").ok);
    CHECK(r.run(":").ok);
    const auto res = r.run("foo bar");
    CHECK_FALSE(res.ok);
    CHECK(res.message == "E492: Not an editor command: foo bar");
}

TEST_CASE("add replaces, remove deletes, list is sorted") {
    CommandRegistry r;
    Calls c;
    r.add("BuildGame", record(c, "first"), {.help = "build"});
    r.add("BuildGame", record(c, "second"));
    r.run("BuildGame");
    CHECK(c.last == "second");
    r.add("echo", record(c, "echo"), {.min_abbrev = 2, .help = "print"});
    const auto l = r.list();
    REQUIRE(l.size() == 2);
    CHECK(l[0]->name == "BuildGame");
    CHECK(l[1]->name == "echo");
    CHECK(l[1]->help == "print");
    CHECK(r.remove("BuildGame"));
    CHECK_FALSE(r.remove("BuildGame"));
    CHECK_FALSE(r.run("BuildGame").ok);
}

TEST_CASE("a command may run other commands, and failures carry their message") {
    CommandRegistry r;
    r.add("Fail", [](const CommandArgs&) { return CommandResult{false, "nope"}; });
    r.add("Chain", [&r](const CommandArgs&) { return r.run("Fail"); });
    const auto res = r.run("Chain");
    CHECK_FALSE(res.ok);
    CHECK(res.message == "nope");
}

TEST_CASE("a command may remove itself while it runs") {
    CommandRegistry r;
    std::string big(1000, 'x');  // captured state that would dangle without a copy
    r.add("Once", [&r, big](const CommandArgs&) {
        r.remove("Once");
        return CommandResult{true, big.substr(0, 3)};
    });
    const auto res = r.run("Once");
    CHECK(res.message == "xxx");
    CHECK_FALSE(r.run("Once").ok);
}
