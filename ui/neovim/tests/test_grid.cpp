#include <doctest/doctest.h>

#include "grid.h"

using namespace kr::ui;
using namespace kr::ui::neovim;

namespace {
template <class T>
void event(Redraw& redraw, const char* name, const T& args) {
    msgpack::sbuffer bytes;
    msgpack::pack(bytes, args);
    auto object = msgpack::unpack(bytes.data(), bytes.size());
    redraw.apply(name, object.get());
}
} // namespace

TEST_CASE("grid: publish coherent frames with repeated cells and wide continuations") {
    Redraw redraw;
    event(redraw, "grid_resize", std::tuple{2, 4, 2});
    event(redraw, "win_external_pos", std::tuple{2, 1001});
    event(redraw,
          "grid_line",
          std::tuple{2, 0, 0, std::tuple{std::tuple{"界", 0}, std::tuple{""}, std::tuple{"x", 0, 2}}, false});
    CHECK(redraw.states.empty());
    event(redraw, "grid_cursor_goto", std::tuple{2, 0, 0});
    event(redraw, "flush", std::tuple{});
    const auto& state = redraw.states.at(2);
    CHECK(state.grid.cells[0].width == 2);
    CHECK(state.grid.cells[1].width == 0);
    CHECK(state.grid.cells[3].text == "x");
    CHECK(state.cursor.width == 2);
    CHECK(redraw.windows.at(1001) == 2);
}

TEST_CASE("grid: scrolling snapshots source before overlapping copies") {
    Redraw redraw;
    event(redraw, "grid_resize", std::tuple{2, 2, 3});
    for (int row = 0; row < 3; ++row) {
        event(redraw,
              "grid_line",
              std::tuple{2, row, 0, std::make_tuple(std::make_tuple(std::to_string(row), 0, 2)), false});
    }
    event(redraw, "grid_scroll", std::tuple{2, 0, 3, 0, 2, -1, 0});
    event(redraw, "flush", std::tuple{});
    CHECK(redraw.states.at(2).grid.cells[2].text == "0");
    CHECK(redraw.states.at(2).grid.cells[4].text == "1");
    event(redraw, "grid_scroll", std::tuple{2, 0, 3, 0, 2, 1, 0});
    event(redraw, "flush", std::tuple{});
    CHECK(redraw.states.at(2).grid.cells[2].text == "1");
    event(redraw, "grid_clear", std::tuple{2});
    event(redraw, "flush", std::tuple{});
    CHECK(redraw.states.at(2).grid.cells[0].text == " ");
    event(redraw, "grid_destroy", std::tuple{2});
    event(redraw, "flush", std::tuple{});
    CHECK(redraw.states.empty());
}

TEST_CASE("grid: resize keeps the overlapping cells, since Neovim resends only changes") {
    Redraw redraw;
    event(redraw, "grid_resize", std::tuple{2, 3, 2});
    event(redraw, "grid_line", std::tuple{2, 0, 0, std::make_tuple(std::make_tuple("a", 0, 3)), false});
    event(redraw, "grid_line", std::tuple{2, 1, 0, std::make_tuple(std::make_tuple("b", 0, 3)), false});
    event(redraw, "grid_resize", std::tuple{2, 4, 3}); // grow
    event(redraw, "flush", std::tuple{});
    const auto& g = redraw.states.at(2).grid;
    REQUIRE(g.cols == 4);
    CHECK(g.cells[0].text == "a");
    CHECK(g.cells[2].text == "a");
    CHECK(g.cells[3].text == " ");
    CHECK(g.cells[4].text == "b");
    CHECK(g.cells[8].text == " ");
    event(redraw, "grid_resize", std::tuple{2, 2, 1}); // shrink
    event(redraw, "flush", std::tuple{});
    const auto& s = redraw.states.at(2).grid;
    CHECK(s.cells.size() == 2);
    CHECK(s.cells[1].text == "a");
}
