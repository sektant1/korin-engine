#include "korin/ui/command_line.h"
#include "korin/ui/console.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

const TextRun* runWith(const std::vector<TextRun>& runs, std::string_view text) {
    for (const auto& r : runs) {
        if (r.text == text) {
            return &r;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE("command line: one grid cell tall, s5 padding, prompt in accent") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        CHECK(commandLineHeight(m) == m.cellH());
        CommandLineView v;
        v.mode = Mode::Command;
        v.text = "vsp";
        v.cursor = 3;
        const Rect area{0, 700, 1440 * s, commandLineHeight(m)};
        const auto l = layoutCommandLine(v, area, th, m);
        const int x0 = 14 * s;
        const auto* prompt = runWith(l.runs, "λ");
        REQUIRE(prompt);
        CHECK(prompt->x == x0);
        CHECK(prompt->color == Token::Accent);
        const auto* text = runWith(l.runs, "vsp");
        REQUIRE(text);
        CHECK(text->x == x0 + 2 * m.cellW());
        CHECK(text->color == Token::CodeText);
        const auto* cur = runWith(l.runs, "_");
        REQUIRE(cur);
        CHECK(cur->x == x0 + 5 * m.cellW());
        CHECK(cur->color == Token::Accent);
    }
}

TEST_CASE("command line: cursor inside the text sits on its cell") {
    const auto m = metrics(1);
    CommandLineView v;
    v.mode = Mode::Command;
    v.text = "echo";
    v.cursor = 1;
    const auto l = layoutCommandLine(v, {0, 0, 800, m.cellH()}, Theme{}, m);
    CHECK(runWith(l.runs, "_")->x == 14 + 3 * m.cellW());
}

TEST_CASE("command line: long input scrolls to keep the cursor visible") {
    const auto m = metrics(1);
    CommandLineView v;
    v.mode = Mode::Command;
    v.text = std::string(200, 'a') + "END";
    v.cursor = 203;
    const Rect area{0, 0, 28 + 40 * m.cellW(), m.cellH()};
    const auto l = layoutCommandLine(v, area, Theme{}, m);
    const auto* cur = runWith(l.runs, "_");
    REQUIRE(cur);
    CHECK(cur->x + m.cellW() <= area.right() - 14);
    bool showsEnd = false;
    for (const auto& r : l.runs) {
        showsEnd |= r.text.ends_with("END");
    }
    CHECK(showsEnd);
}

TEST_CASE("command line: messages, errors and INSERT") {
    const auto m = metrics(1);
    const Rect area{0, 0, 1000, m.cellH()};
    CommandLineView v;
    v.message = {true, "ok build started"};
    auto l = layoutCommandLine(v, area, Theme{}, m);
    REQUIRE(runWith(l.runs, "ok build started"));
    CHECK(runWith(l.runs, "ok build started")->color == Token::CodeText);

    v.message = {false, "E492: Not an editor command: foo"};
    l = layoutCommandLine(v, area, Theme{}, m);
    REQUIRE(runWith(l.runs, "error:"));
    CHECK(runWith(l.runs, "error:")->color == Token::Accent);
    CHECK(runWith(l.runs, "E492: Not an editor command: foo")->color == Token::CodeText);

    v.mode = Mode::Insert;
    l = layoutCommandLine(v, area, Theme{}, m);
    REQUIRE(runWith(l.runs, "-- INSERT --"));
    CHECK(runWith(l.runs, "-- INSERT --")->bold);
    CHECK(runWith(l.runs, "-- INSERT --")->color == Token::Text);
    CHECK(runWith(l.runs, "-- INSERT --")->x == 14); // no prompt before a mode message
    CHECK(runWith(l.runs, "λ") == nullptr);

    v = {}; // Normal, nothing to say: empty line
    l = layoutCommandLine(v, area, Theme{}, m);
    CHECK(l.runs.empty());
}

TEST_CASE("command line: pending keys right-aligned in muted") {
    const auto m = metrics(2);
    CommandLineView v;
    v.pending = "3<C-w>";
    const Rect area{0, 0, 1000, m.cellH()};
    const auto l = layoutCommandLine(v, area, Theme{}, m);
    const auto* p = runWith(l.runs, "3<C-w>");
    REQUIRE(p);
    CHECK(p->color == Token::Muted);
    CHECK(p->x == area.right() - 28 - 6 * m.cellW());
}

TEST_CASE("console: whole rows, s3/s5 padding, bottom border, prompt last") {
    const Theme th;
    const auto m = metrics(1);
    std::deque<ConsoleLine> log{{ConsoleLine::Kind::Input, "map level_01"},
                                {ConsoleLine::Kind::Output, "loaded 31 entities"},
                                {ConsoleLine::Kind::Output, "ok player.lua reloaded"},
                                {ConsoleLine::Kind::Output, "warning: no mipmaps"},
                                {ConsoleLine::Kind::Error, "E492: Not an editor command: x"}};
    LineEditor in;
    in.set("echo");
    const Rect window{0, 0, 1440, 820};
    const auto l = layoutConsole(log, in, window, th, m);
    const int rows = static_cast<int>(820 * 0.4f) / m.cellH();
    CHECK(l.area == Rect{0, 0, 1440, rows * m.cellH() + 2 * 6 + 1});
    CHECK(l.border == Rect{0, l.area.bottom() - 1, 1440, 1});
    REQUIRE(l.rows.size() == 6);
    CHECK(l.rows.back().y == 6 + (rows - 1) * m.cellH());

    const auto& prompt = l.rows.back().runs;
    CHECK(prompt[0].text == "λ");
    CHECK(prompt[0].color == Token::Accent);
    CHECK(prompt[0].x == 14);
    REQUIRE(runWith(prompt, "echo"));
    REQUIRE(runWith(prompt, "_"));
    CHECK(runWith(prompt, "_")->x == 14 + 6 * m.cellW());

    CHECK(runWith(l.rows[0].runs, "λ")->color == Token::Accent);
    CHECK(runWith(l.rows[0].runs, "map level_01")->color == Token::CodeText);
    CHECK(runWith(l.rows[1].runs, "loaded 31 entities")->color == Token::Muted);
    CHECK(runWith(l.rows[2].runs, "ok")->color == Token::CodeStr);
    CHECK(runWith(l.rows[2].runs, "player.lua reloaded")->color == Token::Muted);
    CHECK(runWith(l.rows[3].runs, "warning:")->color == Token::Accent);
    CHECK(runWith(l.rows[4].runs, "error:")->color == Token::Accent);
}

TEST_CASE("console: only the newest lines that fit are shown") {
    const auto m = metrics(1);
    std::deque<ConsoleLine> log;
    for (int i = 0; i < 100; ++i) {
        log.push_back({ConsoleLine::Kind::Output, std::to_string(i)});
    }
    const Rect window{0, 0, 800, 300};
    const auto l = layoutConsole(log, LineEditor{}, window, Theme{}, m);
    const int rows = static_cast<int>(300 * 0.4f) / m.cellH();
    REQUIRE(static_cast<int>(l.rows.size()) == rows);
    CHECK(l.rows[rows - 2].runs[0].text == "99");
    CHECK(l.rows[0].runs[0].text == std::to_string(100 - (rows - 1)));
}

TEST_CASE("console: never fewer than min_rows, never taller than the window") {
    const auto m = metrics(1);
    Theme th;
    auto l = layoutConsole({}, LineEditor{}, {0, 0, 800, 60}, th, m);
    CHECK(l.area.h <= 60);
    l = layoutConsole({}, LineEditor{}, {0, 0, 800, 2000}, th, m);
    CHECK(l.area.h >= th.console.minRows * m.cellH());
}
