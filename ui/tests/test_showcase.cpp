#include "korin/ui/showcase.h"

#include <doctest/doctest.h>
#include <string>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return makeCellMetrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

std::string rowText(const ShowcaseRow& r) {
    std::string s;
    for (const auto& run : r.runs) {
        s += run.text + "|";
    }
    return s;
}

bool hasRow(const ShowcaseLayout& l, const std::string& needle) {
    for (const auto& r : l.rows) {
        if (rowText(r).find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Tall enough to show the whole page at once.
Rect tall(const CellMetrics& m) {
    return {0, 0, 1440 * m.scale, 400 * m.cellH()};
}
} // namespace

TEST_CASE("catalog: the board's components in group order") {
    const auto cat = showcaseCatalog();
    REQUIRE(cat.size() == 19);
    const char* names[] = {"MenuBar",
                           "TabStrip",
                           "Panel",
                           "ContextPanel",
                           "StatusLine",
                           "CommandLine",
                           "TreeView",
                           "PopupMenu",
                           "Finder",
                           "WhichKey",
                           "Button",
                           "TextInput",
                           "Toggle",
                           "Slider",
                           "Settings",
                           "Progress",
                           "Diagnostic",
                           "CodeBlock",
                           "Table"};
    for (std::size_t i = 0; i < cat.size(); ++i) {
        CAPTURE(i);
        CHECK(cat[i].name == names[i]);
        CHECK(!cat[i].summary.empty());
        CHECK((cat[i].sampleRows == nullptr) == (cat[i].drawSample == nullptr));
        if (i > 0) {
            CHECK(cat[i - 1].group <= cat[i].group);
        }
    }
    CHECK(showcaseGroupName(ShowcaseGroup::Feedback) == "Feedback");
}

TEST_CASE("header counts implemented components from the catalog") {
    int n = 0;
    for (const auto& e : showcaseCatalog()) {
        n += e.implemented() ? 1 : 0;
    }
    CHECK(showcaseImplementedCount() == n);
    CHECK(n == 7);
    const auto m = metrics(1);
    const auto l = layoutShowcase({}, tall(m), Theme{}, m);
    CHECK(hasRow(l, "frame_time UI · 7 of 19 implemented"));
    REQUIRE(!l.rows.empty());
    CHECK(l.rows[0].runs.at(0).text == "#");
    CHECK(l.rows[0].runs.at(0).color == Token::Accent);
}

TEST_CASE("placeholders say not implemented, implemented components get a sample") {
    const auto m = metrics(1);
    const auto l = layoutShowcase({}, tall(m), Theme{}, m);
    CHECK(l.samples.size() == 8);
    int placeholders = 0;
    for (const auto& r : l.rows) {
        for (const auto& run : r.runs) {
            if (run.text == "not implemented") {
                ++placeholders;
                CHECK(run.color == Token::Muted);
            }
        }
    }
    CHECK(placeholders == 12);
    CHECK(hasRow(l, "## Layout") == false); // marker and name are separate runs
    CHECK(hasRow(l, "##|Layout"));
    CHECK(hasRow(l, "##|Text"));
    CHECK(l.separators.size() == 4); // between the 5 groups
}

TEST_CASE("everything stays inside the area, at every scale and scroll") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{10 * s, 20 * s, 900 * s, 30 * m.cellH() + 5};
        for (int scroll : {0, 7, 40, 1000}) {
            CAPTURE(scroll);
            const auto l = layoutShowcase({scroll, false}, area, th, m);
            CHECK(l.pageRows == 30);
            for (const auto& r : l.rows) {
                CHECK(r.y >= area.y);
                CHECK(r.y + l.textH <= area.bottom());
                for (const auto& run : r.runs) {
                    CHECK(run.x >= area.x);
                    CHECK(run.x + codepointCount(run.text) * m.cellW() <= area.right());
                }
            }
            for (const auto& smp : l.samples) {
                CHECK(smp.rect.y >= area.y);
                CHECK(smp.rect.bottom() <= area.bottom());
                CHECK(smp.rect.right() <= area.right());
            }
            for (const auto& sep : l.separators) {
                CHECK(sep.bottom() <= area.bottom());
            }
        }
    }
}

TEST_CASE("a narrow area drops the header count instead of overlapping the title") {
    const auto m = metrics(1);
    const auto l = layoutShowcase({}, {0, 0, 30 * m.cellW(), 40 * m.cellH()}, Theme{}, m);
    CHECK_FALSE(hasRow(l, "implemented"));
    CHECK(hasRow(l, "#|components"));
}

TEST_CASE("scroll is clamped at both ends, keys move by rows and half pages") {
    const auto m = metrics(1);
    const Rect area{0, 0, 1440, 20 * m.cellH()};
    const Theme th;
    ShowcaseState st;
    auto l = layoutShowcase(st, area, th, m);
    REQUIRE(l.contentRows > l.pageRows);
    const int maxScroll = l.contentRows - l.pageRows;

    CHECK(showcaseKey(st, {U'k'}, l));
    CHECK(st.scrollRows == 0);
    CHECK(showcaseKey(st, {U'j'}, l));
    CHECK(st.scrollRows == 1);
    CHECK(showcaseKey(st, {U'd', ModCtrl}, l));
    CHECK(st.scrollRows == 11);
    CHECK(showcaseKey(st, {U'u', ModCtrl}, l));
    CHECK(st.scrollRows == 1);
    CHECK(showcaseKey(st, {U'G'}, l));
    CHECK(st.scrollRows == maxScroll);
    CHECK(showcaseKey(st, {U'j'}, l));
    CHECK(st.scrollRows == maxScroll);
    CHECK(showcaseKey(st, {U'g'}, l));
    CHECK(st.scrollRows == maxScroll); // first g waits
    CHECK(showcaseKey(st, {U'g'}, l));
    CHECK(st.scrollRows == 0);
    CHECK_FALSE(showcaseKey(st, {U'x'}, l));

    // A layout clamps a stale scroll (window grew, say).
    l = layoutShowcase({100000, false}, area, th, m);
    CHECK(l.scrollRows == maxScroll);
    l = layoutShowcase({-5, false}, area, th, m);
    CHECK(l.scrollRows == 0);
}

TEST_CASE("a sample is drawn only while all its rows are visible") {
    const auto m = metrics(1);
    const Theme th;
    const Rect area{0, 0, 1440, 12 * m.cellH()};
    const auto full = layoutShowcase({}, tall(m), th, m);
    REQUIRE(full.samples.size() == 8);
    const int firstRow = (full.samples[0].rect.y - 0) / m.cellH();
    // Scroll so the first sample starts one row above the top: cut off, so not drawn.
    const auto l = layoutShowcase({firstRow + 1, false}, area, th, m);
    for (const auto& s : l.samples) {
        CHECK(s.entry != full.samples[0].entry);
    }
}

TEST_CASE("draw: editor background, then the real widgets") {
    const auto m = metrics(1);
    const Theme th;
    const auto l = layoutShowcase({}, tall(m), th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    drawShowcase(c, l);
    REQUIRE(!dl.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&dl.cmds.front());
    REQUIRE(bg);
    CHECK(bg->rect == l.area);
    CHECK(bg->color == Token::Editor);
    bool status = false, prompt = false;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            status = status || t->utf8 == "NORMAL";
            prompt = prompt || t->utf8 == kPromptGlyph;
        }
    }
    CHECK(status);
    CHECK(prompt);
}
