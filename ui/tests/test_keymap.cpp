#include <doctest/doctest.h>

#include "vimkorin/key_notation.hpp"
#include "vimkorin/keymap.hpp"

using namespace vimkorin;

namespace {
KeyAction named(std::string desc) {
    KeyAction a;
    a.desc = std::move(desc);
    return a;
}

// Feeds a key string; returns every result, flattened.
std::vector<KeyFeed> feed(KeySequencer& s, const Keymap& m, std::string_view keys,
                          std::int64_t now = 0, bool counts = true) {
    std::vector<KeyFeed> out;
    for (const auto& k : parse_keys(keys)) {
        auto r = s.feed(m, k, now, counts);
        out.insert(out.end(), r.begin(), r.end());
    }
    return out;
}
}  // namespace

TEST_CASE("keymap set / find / del") {
    Keymap m;
    m.set(parse_keys("<C-w>h"), named("left"));
    REQUIRE(m.find(parse_keys("<C-w>h")));
    CHECK(m.find(parse_keys("<C-w>h"))->desc == "left");
    CHECK_FALSE(m.find(parse_keys("<C-w>")));
    m.set(parse_keys("<C-w>h"), named("left2"));  // replaces
    CHECK(m.find(parse_keys("<C-w>h"))->desc == "left2");
    CHECK(m.del(parse_keys("<C-w>h")));
    CHECK_FALSE(m.del(parse_keys("<C-w>h")));
    CHECK(m.empty());
}

TEST_CASE("a single-key mapping matches at once") {
    Keymap m;
    m.set(parse_keys("x"), named("x"));
    KeySequencer s;
    const auto r = feed(s, m, "x");
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == KeyFeed::Kind::matched);
    CHECK(r[0].action.desc == "x");
    CHECK(r[0].count == 0);
    CHECK(s.pending().empty());
}

TEST_CASE("a prefix waits; the full sequence matches") {
    Keymap m;
    m.set(parse_keys("<C-w>h"), named("left"));
    KeySequencer s;
    CHECK(feed(s, m, "<C-w>").empty());
    CHECK(s.pending() == "<C-w>");
    const auto r = feed(s, m, "h");
    REQUIRE(r.size() == 1);
    CHECK(r[0].action.desc == "left");
    CHECK(s.pending().empty());
}

TEST_CASE("unmapped keys come back to be handled without mapping") {
    Keymap m;
    m.set(parse_keys("<C-w>h"), named("left"));
    KeySequencer s;
    auto r = feed(s, m, ":");
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == KeyFeed::Kind::unmapped);
    CHECK(r[0].keys == parse_keys(":"));

    // A broken prefix: <C-w> is replayed unmapped, then x on its own.
    r = feed(s, m, "<C-w>x");
    REQUIRE(r.size() == 2);
    CHECK(r[0].kind == KeyFeed::Kind::unmapped);
    CHECK(r[0].keys == parse_keys("<C-w>"));
    CHECK(r[1].kind == KeyFeed::Kind::unmapped);
    CHECK(r[1].keys == parse_keys("x"));
}

TEST_CASE("a broken sequence runs the longest mapped prefix, then the rest") {
    Keymap m;
    m.set(parse_keys("g"), named("g"));
    m.set(parse_keys("gg"), named("gg"));
    m.set(parse_keys("x"), named("x"));
    KeySequencer s;
    CHECK(feed(s, m, "g").empty());  // ambiguous: waits
    const auto r = feed(s, m, "x");
    REQUIRE(r.size() == 2);
    CHECK(r[0].action.desc == "g");
    CHECK(r[1].action.desc == "x");
}

TEST_CASE("timeout resolves an ambiguous prefix to its own mapping") {
    Keymap m;
    m.set(parse_keys("<C-w>"), named("wait"));
    m.set(parse_keys("<C-w>h"), named("left"));
    KeySequencer s;
    CHECK(feed(s, m, "<C-w>", 100).empty());
    CHECK(s.deadline(1000) == 1100);
    CHECK(s.timeout(m, 1099, 1000).empty());
    const auto r = s.timeout(m, 1100, 1000);
    REQUIRE(r.size() == 1);
    CHECK(r[0].action.desc == "wait");
    CHECK(s.deadline(1000) == -1);
}

TEST_CASE("timeout of an unmapped prefix gives the keys back") {
    Keymap m;
    m.set(parse_keys("<leader>bg"), named("build"));
    KeySequencer s;
    feed(s, m, "\\b", 0);
    const auto r = s.timeout(m, 5000, 1000);
    REQUIRE(r.size() == 2);
    CHECK(r[0].keys == parse_keys("\\"));
    CHECK(r[1].keys == parse_keys("b"));
}

TEST_CASE("counts: leading digits, 0 only after another digit") {
    Keymap m;
    m.set(parse_keys("<C-w>l"), named("right"));
    m.set(parse_keys("0"), named("zero"));
    KeySequencer s;
    CHECK(feed(s, m, "12").empty());
    CHECK(s.pending() == "12");
    CHECK(feed(s, m, "0").empty());  // part of the count
    CHECK(feed(s, m, "<C-w>").empty());
    CHECK(s.pending() == "120<C-w>");
    auto r = feed(s, m, "l");
    REQUIRE(r.size() == 1);
    CHECK(r[0].count == 120);
    r = feed(s, m, "0");  // no count typed: 0 is a key
    REQUIRE(r.size() == 1);
    CHECK(r[0].action.desc == "zero");
    CHECK(r[0].count == 0);
}

TEST_CASE("counts off: digits are plain keys") {
    Keymap m;
    KeySequencer s;
    const auto r = feed(s, m, "3", 0, false);
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == KeyFeed::Kind::unmapped);
}

TEST_CASE("Esc while a sequence is pending cancels it") {
    Keymap m;
    m.set(parse_keys("<C-w>h"), named("left"));
    KeySequencer s;
    feed(s, m, "3<C-w>");
    const auto r = feed(s, m, "<Esc>");
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == KeyFeed::Kind::cancelled);
    CHECK(s.pending().empty());
}
