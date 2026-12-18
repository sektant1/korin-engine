#include "korin/ui/command_line.h"
#include "korin/ui/console.h"

#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

const TextRun* run_with(const std::vector<TextRun>& runs, std::string_view text) {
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
        CHECK(command_line_height(m) == m.cell_h());
        CommandLineView v;
        v.mode = Mode::command;
        v.text = "vsp";
        v.cursor = 3;
        const Rect area{0, 700, 1440 * s, command_line_height(m)};
        const auto L = layout_command_line(v, area, th, m);
        const int x0 = 14 * s;
        const auto* prompt = run_with(L.runs, "λ");
        REQUIRE(prompt);
        CHECK(prompt->x == x0);
        CHECK(prompt->color == Token::accent);
        const auto* text = run_with(L.runs, "vsp");
        REQUIRE(text);
        CHECK(text->x == x0 + 2 * m.cell_w());
        CHECK(text->color == Token::code_text);
        const auto* cur = run_with(L.runs, "_");
        REQUIRE(cur);
        CHECK(cur->x == x0 + 5 * m.cell_w());
        CHECK(cur->color == Token::accent);
    }
}

TEST_CASE("command line: cursor inside the text sits on its cell") {
    const auto m = metrics(1);
    CommandLineView v;
    v.mode = Mode::command;
    v.text = "echo";
    v.cursor = 1;
    const auto L = layout_command_line(v, {0, 0, 800, m.cell_h()}, Theme{}, m);
    CHECK(run_with(L.runs, "_")->x == 14 + 3 * m.cell_w());
}

TEST_CASE("command line: long input scrolls to keep the cursor visible") {
    const auto m = metrics(1);
    CommandLineView v;
    v.mode = Mode::command;
    v.text = std::string(200, 'a') + "END";
    v.cursor = 203;
    const Rect area{0, 0, 28 + 40 * m.cell_w(), m.cell_h()};
    const auto L = layout_command_line(v, area, Theme{}, m);
    const auto* cur = run_with(L.runs, "_");
    REQUIRE(cur);
    CHECK(cur->x + m.cell_w() <= area.right() - 14);
    bool shows_end = false;
    for (const auto& r : L.runs) {
        shows_end |= r.text.ends_with("END");
    }
    CHECK(shows_end);
}

TEST_CASE("command line: messages, errors and INSERT") {
    const auto m = metrics(1);
    const Rect area{0, 0, 1000, m.cell_h()};
    CommandLineView v;
    v.message = {true, "ok build started"};
    auto L = layout_command_line(v, area, Theme{}, m);
    REQUIRE(run_with(L.runs, "ok build started"));
    CHECK(run_with(L.runs, "ok build started")->color == Token::code_text);

    v.message = {false, "E492: Not an editor command: foo"};
    L = layout_command_line(v, area, Theme{}, m);
    REQUIRE(run_with(L.runs, "error:"));
    CHECK(run_with(L.runs, "error:")->color == Token::accent);
    CHECK(run_with(L.runs, "E492: Not an editor command: foo")->color == Token::code_text);

    v.mode = Mode::insert;
    L = layout_command_line(v, area, Theme{}, m);
    REQUIRE(run_with(L.runs, "-- INSERT --"));
    CHECK(run_with(L.runs, "-- INSERT --")->bold);
    CHECK(run_with(L.runs, "-- INSERT --")->color == Token::text);
    CHECK(run_with(L.runs, "-- INSERT --")->x == 14); // no prompt before a mode message
    CHECK(run_with(L.runs, "λ") == nullptr);

    v = {}; // Normal, nothing to say: empty line
    L = layout_command_line(v, area, Theme{}, m);
    CHECK(L.runs.empty());
}

TEST_CASE("command line: pending keys right-aligned in muted") {
    const auto m = metrics(2);
    CommandLineView v;
    v.pending = "3<C-w>";
    const Rect area{0, 0, 1000, m.cell_h()};
    const auto L = layout_command_line(v, area, Theme{}, m);
    const auto* p = run_with(L.runs, "3<C-w>");
    REQUIRE(p);
    CHECK(p->color == Token::muted);
    CHECK(p->x == area.right() - 28 - 6 * m.cell_w());
}

TEST_CASE("console: whole rows, s3/s5 padding, bottom border, prompt last") {
    const Theme th;
    const auto m = metrics(1);
    std::deque<ConsoleLine> log{{ConsoleLine::Kind::input, "map level_01"},
                                {ConsoleLine::Kind::output, "loaded 31 entities"},
                                {ConsoleLine::Kind::output, "ok player.lua reloaded"},
                                {ConsoleLine::Kind::output, "warning: no mipmaps"},
                                {ConsoleLine::Kind::error, "E492: Not an editor command: x"}};
    LineEditor in;
    in.set("echo");
    const Rect window{0, 0, 1440, 820};
    const auto L = layout_console(log, in, window, th, m);
    const int rows = static_cast<int>(820 * 0.4f) / m.cell_h();
    CHECK(L.area == Rect{0, 0, 1440, rows * m.cell_h() + 2 * 6 + 1});
    CHECK(L.border == Rect{0, L.area.bottom() - 1, 1440, 1});
    REQUIRE(L.rows.size() == 6);
    CHECK(L.rows.back().y == 6 + (rows - 1) * m.cell_h());

    const auto& prompt = L.rows.back().runs;
    CHECK(prompt[0].text == "λ");
    CHECK(prompt[0].color == Token::accent);
    CHECK(prompt[0].x == 14);
    REQUIRE(run_with(prompt, "echo"));
    REQUIRE(run_with(prompt, "_"));
    CHECK(run_with(prompt, "_")->x == 14 + 6 * m.cell_w());

    CHECK(run_with(L.rows[0].runs, "λ")->color == Token::accent);
    CHECK(run_with(L.rows[0].runs, "map level_01")->color == Token::code_text);
    CHECK(run_with(L.rows[1].runs, "loaded 31 entities")->color == Token::muted);
    CHECK(run_with(L.rows[2].runs, "ok")->color == Token::code_str);
    CHECK(run_with(L.rows[2].runs, "player.lua reloaded")->color == Token::muted);
    CHECK(run_with(L.rows[3].runs, "warning:")->color == Token::accent);
    CHECK(run_with(L.rows[4].runs, "error:")->color == Token::accent);
}

TEST_CASE("console: only the newest lines that fit are shown") {
    const auto m = metrics(1);
    std::deque<ConsoleLine> log;
    for (int i = 0; i < 100; ++i) {
        log.push_back({ConsoleLine::Kind::output, std::to_string(i)});
    }
    const Rect window{0, 0, 800, 300};
    const auto L = layout_console(log, LineEditor{}, window, Theme{}, m);
    const int rows = static_cast<int>(300 * 0.4f) / m.cell_h();
    REQUIRE(static_cast<int>(L.rows.size()) == rows);
    CHECK(L.rows[rows - 2].runs[0].text == "99");
    CHECK(L.rows[0].runs[0].text == std::to_string(100 - (rows - 1)));
}

TEST_CASE("console: never fewer than min_rows, never taller than the window") {
    const auto m = metrics(1);
    Theme th;
    auto L = layout_console({}, LineEditor{}, {0, 0, 800, 60}, th, m);
    CHECK(L.area.h <= 60);
    L = layout_console({}, LineEditor{}, {0, 0, 800, 2000}, th, m);
    CHECK(L.area.h >= th.console.min_rows * m.cell_h());
}
