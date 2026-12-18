#include "korin/ui/hierarchy.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <algorithm>
#include <doctest/doctest.h>

using namespace kr::ui;

namespace {
std::vector<SceneNode> scene() {
    return {{1, "World", "", {{2, "Player", "3", {{3, "Camera", "", {}}}}, {4, "Sun", "light", {}}}},
            {5, "UI", "", {}}};
}

void type(Hierarchy& h, std::string_view keys) {
    for (const auto& k : parse_keys(keys)) {
        h.key(k);
    }
}

std::vector<std::string> drawn_names(Hierarchy& h, bool focused = true) {
    const Theme th;
    const auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(th, m, dl);
    h.draw(c, {0, 0, 400, 300}, focused);
    std::vector<std::string> out;
    for (const auto& cmd : dl.cmds) {
        if (const auto* t = std::get_if<TextCmd>(&cmd)) {
            out.push_back(t->utf8);
        }
    }
    return out;
}

bool has(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}
} // namespace

TEST_CASE("hierarchy: nodes flatten in pre-order, parents open, <CR> selects by id") {
    Hierarchy h;
    h.set_scene(scene());
    CHECK(h.node_count() == 5);
    CHECK(h.view().items[0].folder);
    CHECK(h.view().items[0].open);
    CHECK(h.view().items[2].name == "Camera");
    CHECK(h.view().items[2].depth == 2);

    std::uint64_t selected = 0;
    h.on_select = [&](std::uint64_t id) { selected = id; };
    type(h, "jj<CR>"); // Camera
    CHECK(selected == 3);
    CHECK(h.active() == 3);
    type(h, "gg<CR>"); // a parent is selectable too
    CHECK(selected == 1);
    CHECK(has(drawn_names(h), ">"));
    CHECK(has(drawn_names(h), "World"));
    CHECK_FALSE(has(drawn_names(h), "?"));
}

TEST_CASE("hierarchy: every scene icon draws inside its cell allocation without font glyphs") {
    const Theme th;
    for (int scale : {1, 2, 3}) {
        auto m = make_cell_metrics(th, scale, 0.6f, 1.02f, 0.3f);
        Hierarchy h;
        for (auto icon : {TreeIcon::world,
                          TreeIcon::entity,
                          TreeIcon::camera,
                          TreeIcon::weapon,
                          TreeIcon::light,
                          TreeIcon::mesh,
                          TreeIcon::ui}) {
            h.set_scene({{1, "Node", "", {}, icon}});
            DrawList dl;
            Canvas c(th, m, dl);
            const Rect area{0, 0, 20 * m.cell_w(), m.cell_h()};
            h.draw(c, area, false);
            int strokes = 0;
            for (const auto& cmd : dl.cmds) {
                if (auto* text = std::get_if<TextCmd>(&cmd)) {
                    CHECK(text->utf8 == "Node");
                }
                if (auto* fill = std::get_if<FillCmd>(&cmd); fill && fill->color == Token::muted) {
                    CHECK(fill->rect.x >= 0);
                    CHECK(fill->rect.right() <= area.right());
                    CHECK(fill->rect.y >= 0);
                    CHECK(fill->rect.bottom() <= area.bottom());
                    ++strokes;
                }
            }
            CHECK(strokes > 0);
        }
    }
}

TEST_CASE("hierarchy: search is visible and a scene refresh cannot leave a hidden cursor") {
    Hierarchy h;
    h.set_scene(scene());
    type(h, "jh/Sun");
    CHECK(h.status().name.find("/Sun") != std::string::npos);
    type(h, "<CR>");
    auto changed = scene();
    changed[0].children[0].children.push_back(changed[0].children.back());
    changed[0].children.pop_back();
    h.set_scene(changed);
    type(h, "<CR>");
    CHECK(h.active() == 2);
}

TEST_CASE("hierarchy: click selects a row and disclosure folds without selecting") {
    Workspace ws;
    auto h = std::make_shared<Hierarchy>();
    h->set_scene(scene());
    REQUIRE(ws.open(h).ok);
    Theme th;
    auto m = make_cell_metrics(th, 1, 0.6f, 1.02f, 0.3f);
    DrawList dl;
    Canvas c(th, m, dl);
    ws.frame(c, 1280, 600);
    for (const auto& v : ws.views()) {
        if (v.id != ws.focused_window()) {
            continue;
        }
        ws.mouse({MouseEvent::Kind::down, v.px.x + 12 * m.cell_w(), v.px.y + m.cell_h(), MouseButton::left},
                 0);
        CHECK(h->active() == 2);
        ws.mouse({MouseEvent::Kind::down, v.px.x + m.cell_w(), v.px.y, MouseButton::left}, 0);
        CHECK_FALSE(h->view().items.front().open);
        CHECK(h->active() == 2);
    }
    CHECK(h->active() == 2);
}

TEST_CASE("hierarchy: a new scene keeps open nodes, cursor and selection by id") {
    Hierarchy h;
    h.set_scene(scene());
    type(h, "jh"); // close Player
    CHECK_FALSE(h.view().items[1].open);
    type(h, "j<CR>"); // Sun (Camera is hidden)
    REQUIRE(h.active() == 4);

    auto changed = scene();
    changed.insert(changed.begin(), SceneNode{9, "Sky", "", {}}); // everything moves down
    h.set_scene(changed);
    CHECK(h.node_count() == 6);
    CHECK(h.active() == 4);
    CHECK(h.cursor() == 4);
    CHECK_FALSE(h.view().items[2].open); // Player stays closed
    CHECK(h.status().fields == std::vector<std::string>{"6 nodes"});

    auto removed = changed;
    removed[1].children.erase(removed[1].children.begin() + 1); // Sun is gone
    h.set_scene(removed);
    CHECK(h.active() == 0);
}
