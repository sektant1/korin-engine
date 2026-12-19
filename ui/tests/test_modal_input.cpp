#include "korin/ui/key_notation.h"
#include "korin/ui/modal_input.h"
#include "korin/ui/text_buffer.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
struct Fixture {
    CommandRegistry reg;
    ModalInput in{reg};
    std::vector<std::string> ran;

    Fixture() {
        reg.add("echo",
                [](const CommandArgs& a) { return CommandResult{true, std::string(a.args)}; },
                {.minAbbrev = 2});
        reg.add("BuildGame", [this](const CommandArgs& a) {
            ran.push_back("BuildGame" + std::string(a.bang ? "!" : ""));
            return CommandResult{true, "ok build started"};
        });
        reg.add("Fail", [](const CommandArgs&) { return CommandResult{false, "E1: broken"}; });
    }

    void type(std::string_view keys, std::int64_t now = 0) {
        for (const auto& k : parseKeys(keys)) {
            in.handle(k, now);
        }
    }
};
} // namespace

namespace {
struct RecordingText : TextBuffer {
    TextState value;
    std::vector<KeyEvent> received;

    const TextState& state() const override { return value; }

    CommandResult key(const KeyEvent& ev) override {
        received.push_back(ev);
        if (ev.key == U'i') {
            value.mode = Mode::Insert;
        }
        if (ev.key == U'v') {
            value.mode = Mode::Visual;
        }
        if (ev.key == U'd') {
            value.pending = true;
        }
        if (ev.key == U'w') {
            value.pending = false;
        }
        if (ev.key == key::kEscape) {
            value.mode = Mode::Normal;
            value.pending = false;
        }
        return {};
    }

    CommandResult resize(int, int) override { return {}; }

    CommandResult edit(std::string_view, bool) override { return {}; }

    CommandResult write(std::string_view, bool) override { return {}; }

    CommandResult command(std::string_view) override { return {}; }
};
} // namespace

TEST_CASE("text routing: counts operators and literal insert console keys survive") {
    Fixture f;
    RecordingText text;
    f.in.setTextBuffer(&text);
    f.type("3jd2w0i~`<Esc>vll<Esc>");
    CHECK(keysNotation(text.received) == "3jd2w0i~`<Esc>vll<Esc>");
    CHECK_FALSE(f.in.consoleOpen());
    CHECK(f.in.mode() == Mode::Normal);
    text.received.clear();
    f.type("~echo hi<CR><Esc>");
    CHECK(text.received.empty());
}

TEST_CASE("text routing: host mapping counts and insert escape mapping stay local") {
    Fixture f;
    RecordingText text;
    f.in.setTextBuffer(&text);
    int count = 0;
    f.in.map(Mode::Normal, "<C-w>l", [&](int n) {
        count = n;
        return CommandResult{};
    });
    f.in.map(Mode::Insert, "jk", "<Esc>");
    f.type("3<C-w>lijk");
    CHECK(count == 3);
    CHECK(keysNotation(text.received) == "i<Esc>");
    CHECK(f.in.mode() == Mode::Normal);
}

TEST_CASE("text routing: pending operator owns console characters and Escape cancels") {
    Fixture f;
    RecordingText text;
    f.in.setTextBuffer(&text);
    f.type("d~<Esc>3<Esc>");
    CHECK(keysNotation(text.received) == "d~<Esc><Esc>");
    CHECK_FALSE(f.in.consoleOpen());
}

TEST_CASE("text routing: host commands and backend command mode are distinct") {
    Fixture f;
    RecordingText text;
    f.in.setTextBuffer(&text);
    f.type(":echo local<CR>");
    CHECK(f.in.message().message == "local");
    CHECK(text.received.empty());
    text.value.mode = Mode::Command;
    f.in.syncTextMode(Mode::Command);
    f.type("search<CR>");
    CHECK(keysNotation(text.received) == "search<CR>");
}

TEST_CASE("':' enters Command mode; <CR> runs the line and shows the result") {
    Fixture f;
    CHECK(f.in.mode() == Mode::Normal);
    f.type(":");
    CHECK(f.in.mode() == Mode::Command);
    f.type("BuildGame");
    CHECK(f.in.commandLine().text() == "BuildGame");
    f.type("<CR>");
    CHECK(f.in.mode() == Mode::Normal);
    CHECK(f.ran == std::vector<std::string>{"BuildGame"});
    CHECK(f.in.message().ok);
    CHECK(f.in.message().message == "ok build started");
    CHECK(f.in.commandLine().empty());
}

TEST_CASE("errors stay on the command line; <Esc> cancels without running") {
    Fixture f;
    f.type(":nope<CR>");
    CHECK_FALSE(f.in.message().ok);
    CHECK(f.in.message().message == "E492: Not an editor command: nope");
    f.type(":BuildGame<Esc>");
    CHECK(f.in.mode() == Mode::Normal);
    CHECK(f.ran.empty());
    f.type(":<BS>"); // backspace on an empty line leaves Command mode, like vim
    CHECK(f.in.mode() == Mode::Normal);
}

TEST_CASE("command line history is kept between commands") {
    Fixture f;
    f.type(":echo one<CR>:<Up><CR>");
    CHECK(f.in.message().message == "one");
}

TEST_CASE("'i' enters Insert, <Esc> leaves; Insert ignores other keys") {
    Fixture f;
    f.type(":echo hi<CR>i");
    CHECK(f.in.mode() == Mode::Insert);
    CHECK(f.in.message().message.empty()); // the command line shows -- INSERT --
    f.type(":x");
    CHECK(f.in.mode() == Mode::Insert);
    f.type("<Esc>");
    CHECK(f.in.mode() == Mode::Normal);
}

TEST_CASE("console: ` and ~ toggle it, <CR> runs through the same registry") {
    Fixture f;
    f.type("~");
    REQUIRE(f.in.consoleOpen());
    f.type("BuildGame!<CR>");
    CHECK(f.ran == std::vector<std::string>{"BuildGame!"});
    f.type("Fail<CR>nope<CR>");
    const auto& log = f.in.consoleLog();
    REQUIRE(log.size() == 6);
    CHECK(log[0].kind == ConsoleLine::Kind::Input);
    CHECK(log[0].text == "BuildGame!");
    CHECK(log[1].kind == ConsoleLine::Kind::Output);
    CHECK(log[1].text == "ok build started");
    CHECK(log[3].kind == ConsoleLine::Kind::Error);
    CHECK(log[3].text == "E1: broken");
    CHECK(log[5].text == "E492: Not an editor command: nope");
    CHECK(f.in.mode() == Mode::Normal);
    CHECK(f.in.message().message.empty()); // console results stay in the console
    f.type("`");
    CHECK_FALSE(f.in.consoleOpen());
    f.type("`");
    CHECK(f.in.consoleOpen());
    f.type("<Esc>");
    CHECK_FALSE(f.in.consoleOpen());
}

TEST_CASE("console: empty lines run nothing and log nothing") {
    Fixture f;
    f.type("~<CR>");
    CHECK(f.in.consoleLog().empty());
}

TEST_CASE("console log is capped") {
    CommandRegistry reg;
    ModalInput in(reg, {.consoleMaxLines = 3});
    for (int i = 0; i < 5; ++i) {
        in.print("line " + std::to_string(i));
    }
    REQUIRE(in.consoleLog().size() == 3);
    CHECK(in.consoleLog().front().text == "line 2");
    in.clearConsole();
    CHECK(in.consoleLog().empty());
}

TEST_CASE("key-string mappings replay keys without remapping") {
    Fixture f;
    f.in.map(Mode::Normal, "<leader>b", ":BuildGame<CR>");
    f.in.map(Mode::Normal, ":", "i"); // must not affect the replay above
    f.type("<Space>b");               // Space is the default leader
    CHECK(f.ran == std::vector<std::string>{"BuildGame"});
    CHECK(f.in.mode() == Mode::Normal);
    f.type(":");
    CHECK(f.in.mode() == Mode::Insert);
}

TEST_CASE("callback mappings get the count; their result goes to the command line") {
    Fixture f;
    int got = -1;
    f.in.map(Mode::Normal, "<C-w>l", [&](int count) {
        got = count;
        return CommandResult{false, "E2: no window"};
    });
    f.type("3<C-w>");
    CHECK(f.in.pendingKeys() == "3<C-w>");
    f.type("l");
    CHECK(got == 3);
    CHECK(f.in.pendingKeys().empty());
    CHECK(f.in.message().message == "E2: no window");
}

TEST_CASE("leader is read when the mapping is set") {
    CommandRegistry reg;
    ModalInput in(reg);
    in.options().leader = U' ';
    int hits = 0;
    in.map(Mode::Normal, "<leader>x", [&](int) {
        ++hits;
        return CommandResult{};
    });
    in.options().leader = U',';
    for (const auto& k : parseKeys(" x")) {
        in.handle(k, 0);
    }
    CHECK(hits == 1);
}

TEST_CASE("timeout runs an ambiguous mapping; next_deadline says when") {
    Fixture f;
    f.in.options().timeoutMs = 500;
    int shortHits = 0, longHits = 0;
    f.in.map(Mode::Normal, "<C-w>", [&](int) {
        ++shortHits;
        return CommandResult{};
    });
    f.in.map(Mode::Normal, "<C-w>h", [&](int) {
        ++longHits;
        return CommandResult{};
    });
    f.type("<C-w>", 1000);
    CHECK(f.in.nextDeadline() == 1500);
    f.in.tick(1499);
    CHECK(shortHits == 0);
    f.in.tick(1500);
    CHECK(shortHits == 1);
    CHECK(f.in.nextDeadline() == -1);
    f.type("<C-w>h", 2000);
    CHECK(longHits == 1);
}

TEST_CASE("unmap removes a mapping; unknown modes are ignored") {
    Fixture f;
    f.in.map(Mode::Normal, "x", ":BuildGame<CR>");
    CHECK(f.in.unmap(Mode::Normal, "x"));
    CHECK_FALSE(f.in.unmap(Mode::Normal, "x"));
    f.type("x");
    CHECK(f.ran.empty());
}

TEST_CASE("execute and echo set the command line message") {
    Fixture f;
    f.in.execute("echo direct");
    CHECK(f.in.message().message == "direct");
    f.in.echo("E3: custom", false);
    CHECK_FALSE(f.in.message().ok);
    CHECK(f.in.message().message == "E3: custom");
}

TEST_CASE("owned mappings and commands can be removed together") {
    CommandRegistry reg;
    ModalInput in(reg);
    int tag = 0;
    KeyAction a;
    a.fn = [](int) { return CommandResult{}; };
    a.owner = &tag;
    in.map(Mode::Normal, "x", a);
    in.map(Mode::Insert, "<C-x>", a);
    in.map(Mode::Normal, "y", ":echo<CR>");
    reg.add("Mine", [](const CommandArgs&) { return CommandResult{}; }, {.owner = &tag});
    reg.add("Theirs", [](const CommandArgs&) { return CommandResult{}; });
    in.unmapOwnedBy(&tag);
    CHECK(reg.removeOwnedBy(&tag) == 1);
    CHECK(in.keymap(Mode::Normal)->find(parseKeys("x")) == nullptr);
    CHECK(in.keymap(Mode::Insert)->empty());
    CHECK(in.keymap(Mode::Normal)->find(parseKeys("y")) != nullptr);
    CHECK(reg.find("Theirs") != nullptr);
    CHECK(reg.find("Mine") == nullptr);
}
