#include "korin/ui/showcase.h"

#include <doctest/doctest.h>
#include <string>

using namespace kr::ui;

namespace {
CellMetrics metrics(int scale) {
    return make_cell_metrics(Theme{}, scale, 0.6f, 1.02f, 0.3f);
}

std::string row_text(const ShowcaseRow& r) {
    std::string s;
    for (const auto& run : r.runs) {
        s += run.text + "|";
    }
    return s;
}

bool has_row(const ShowcaseLayout& L, const std::string& needle) {
    for (const auto& r : L.rows) {
        if (row_text(r).find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Tall enough to show the whole page at once.
Rect tall(const CellMetrics& m) {
    return {0, 0, 1440 * m.scale, 400 * m.cell_h()};
}
} // namespace

TEST_CASE("catalog: the board's components in group order") {
    const auto cat = showcase_catalog();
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
        CHECK((cat[i].sample_rows == nullptr) == (cat[i].draw_sample == nullptr));
        if (i > 0) {
            CHECK(cat[i - 1].group <= cat[i].group);
        }
    }
    CHECK(showcase_group_name(ShowcaseGroup::feedback) == "Feedback");
}

TEST_CASE("header counts implemented components from the catalog") {
    int n = 0;
    for (const auto& e : showcase_catalog()) {
        n += e.implemented() ? 1 : 0;
    }
    CHECK(showcase_implemented_count() == n);
    CHECK(n == 7);
    const auto m = metrics(1);
    const auto L = layout_showcase({}, tall(m), Theme{}, m);
    CHECK(has_row(L, "frame_time UI · 7 of 19 implemented"));
    REQUIRE(!L.rows.empty());
    CHECK(L.rows[0].runs.at(0).text == "#");
    CHECK(L.rows[0].runs.at(0).color == Token::accent);
}

TEST_CASE("placeholders say not implemented, implemented components get a sample") {
    const auto m = metrics(1);
    const auto L = layout_showcase({}, tall(m), Theme{}, m);
    CHECK(L.samples.size() == 8);
    int placeholders = 0;
    for (const auto& r : L.rows) {
        for (const auto& run : r.runs) {
            if (run.text == "not implemented") {
                ++placeholders;
                CHECK(run.color == Token::muted);
            }
        }
    }
    CHECK(placeholders == 12);
    CHECK(has_row(L, "## Layout") == false); // marker and name are separate runs
    CHECK(has_row(L, "##|Layout"));
    CHECK(has_row(L, "##|Text"));
    CHECK(L.separators.size() == 4); // between the 5 groups
}

TEST_CASE("everything stays inside the area, at every scale and scroll") {
    const Theme th;
    for (int s : {1, 2, 3}) {
        CAPTURE(s);
        const auto m = metrics(s);
        const Rect area{10 * s, 20 * s, 900 * s, 30 * m.cell_h() + 5};
        for (int scroll : {0, 7, 40, 1000}) {
            CAPTURE(scroll);
            const auto L = layout_showcase({scroll, false}, area, th, m);
            CHECK(L.page_rows == 30);
            for (const auto& r : L.rows) {
                CHECK(r.y >= area.y);
                CHECK(r.y + L.text_h <= area.bottom());
                for (const auto& run : r.runs) {
                    CHECK(run.x >= area.x);
                    CHECK(run.x + codepoint_count(run.text) * m.cell_w() <= area.right());
                }
            }
            for (const auto& smp : L.samples) {
                CHECK(smp.rect.y >= area.y);
                CHECK(smp.rect.bottom() <= area.bottom());
                CHECK(smp.rect.right() <= area.right());
            }
            for (const auto& sep : L.separators) {
                CHECK(sep.bottom() <= area.bottom());
            }
        }
    }
}

TEST_CASE("a narrow area drops the header count instead of overlapping the title") {
    const auto m = metrics(1);
    const auto L = layout_showcase({}, {0, 0, 30 * m.cell_w(), 40 * m.cell_h()}, Theme{}, m);
    CHECK_FALSE(has_row(L, "implemented"));
    CHECK(has_row(L, "#|components"));
}

TEST_CASE("scroll is clamped at both ends, keys move by rows and half pages") {
    const auto m = metrics(1);
    const Rect area{0, 0, 1440, 20 * m.cell_h()};
    const Theme th;
    ShowcaseState st;
    auto L = layout_showcase(st, area, th, m);
    REQUIRE(L.content_rows > L.page_rows);
    const int max_scroll = L.content_rows - L.page_rows;

    CHECK(showcase_key(st, {U'k'}, L));
    CHECK(st.scroll_rows == 0);
    CHECK(showcase_key(st, {U'j'}, L));
    CHECK(st.scroll_rows == 1);
    CHECK(showcase_key(st, {U'd', mod_ctrl}, L));
    CHECK(st.scroll_rows == 11);
    CHECK(showcase_key(st, {U'u', mod_ctrl}, L));
    CHECK(st.scroll_rows == 1);
    CHECK(showcase_key(st, {U'G'}, L));
    CHECK(st.scroll_rows == max_scroll);
    CHECK(showcase_key(st, {U'j'}, L));
    CHECK(st.scroll_rows == max_scroll);
    CHECK(showcase_key(st, {U'g'}, L));
    CHECK(st.scroll_rows == max_scroll); // first g waits
    CHECK(showcase_key(st, {U'g'}, L));
    CHECK(st.scroll_rows == 0);
    CHECK_FALSE(showcase_key(st, {U'x'}, L));

    // A layout clamps a stale scroll (window grew, say).
    L = layout_showcase({100000, false}, area, th, m);
    CHECK(L.scroll_rows == max_scroll);
    L = layout_showcase({-5, false}, area, th, m);
    CHECK(L.scroll_rows == 0);
}

TEST_CASE("a sample is drawn only while all its rows are visible") {
    const auto m = metrics(1);
    const Theme th;
    const Rect area{0, 0, 1440, 12 * m.cell_h()};
    const auto full = layout_showcase({}, tall(m), th, m);
    REQUIRE(full.samples.size() == 8);
    const int first_row = (full.samples[0].rect.y - 0) / m.cell_h();
    // Scroll so the first sample starts one row above the top: cut off, so not drawn.
    const auto L = layout_showcase({first_row + 1, false}, area, th, m);
    for (const auto& s : L.samples) {
        CHECK(s.entry != full.samples[0].entry);
    }
}

TEST_CASE("draw: editor background, then the real widgets") {
    const auto m = metrics(1);
    const Theme th;
    const auto L = layout_showcase({}, tall(m), th, m);
    DrawList dl;
    Canvas c(th, m, dl);
    draw_showcase(c, L);
    REQUIRE(!dl.cmds.empty());
    const auto* bg = std::get_if<FillCmd>(&dl.cmds.front());
    REQUIRE(bg);
    CHECK(bg->rect == L.area);
    CHECK(bg->color == Token::editor);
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
