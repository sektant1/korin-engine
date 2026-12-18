#include "korin/ui/key_notation.h"
#include "korin/ui/neovim/session.h"

#include <chrono>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unistd.h>

using namespace kr::ui;

namespace {
template <class F>
bool until(neovim::Session& session, F condition) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < end) {
        session.poll();
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

void keys(TextBuffer& view, std::string_view text) {
    for (auto key : parse_keys(text)) {
        REQUIRE(view.key(key).ok);
    }
}

// The bundled config shows a 4-cell number gutter (guide 6.11); text starts after it.
constexpr int kGutter = 4;

std::string first_line(const TextBuffer& view) {
    std::string text;
    const auto& grid = view.state().grid;
    for (int i = kGutter; i < grid.cols && i < static_cast<int>(grid.cells.size()); ++i) {
        text += grid.cells[static_cast<std::size_t>(i)].text;
    }
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    return text;
}
} // namespace

TEST_CASE("session: edit undo redo visual search and shared independent views") {
    neovim::Session session;
    auto view = session.create_view();
    REQUIRE(view->resize(30, 8).ok);
    keys(*view, "ihello world<Esc>");
    REQUIRE(until(session, [&] { return first_line(*view) == "hello world"; }));
    CHECK(view->state().modified);
    keys(*view, "u");
    REQUIRE(until(session, [&] { return first_line(*view).empty(); }));
    keys(*view, "<C-r>");
    REQUIRE(until(session, [&] { return first_line(*view) == "hello world"; }));
    keys(*view, "0vll");
    REQUIRE(until(session, [&] { return view->state().mode == Mode::visual; }));
    keys(*view, "<Esc>/world<CR>");
    REQUIRE(until(session, [&] { return view->state().cursor.col == kGutter + 6; }));
    auto other = session.split_view(*view);
    REQUIRE(other->resize(15, 4).ok);
    REQUIRE(session.focus(*other).ok);
    keys(*other, "0");
    REQUIRE(until(session, [&] { return other->state().cursor.col == kGutter; }));
    CHECK(view->state().cursor.col == kGutter + 6);
    keys(*other, "iX<Esc>");
    REQUIRE(until(session, [&] { return first_line(*view) == "Xhello world"; }));
    CHECK(view->state().document == other->state().document);
    REQUIRE(session.close(*other).ok);
    CHECK_FALSE(session.close(*view).ok);
    CHECK(session.close(*view, true).ok);
    CHECK_FALSE(view->key({U'i'}).ok);
}

TEST_CASE("session: file roundtrip treats special paths as data and protects dirty content") {
    const auto root = std::filesystem::temp_directory_path() / ("korin-ui-text-" + std::to_string(getpid()));
    std::filesystem::create_directories(root);

    struct Cleanup {
        std::filesystem::path path;

        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{root};

    neovim::Session session;
    auto view = session.create_view();
    const auto path = (root / "hé ' | file.txt").string();
    REQUIRE(view->edit(path).ok);
    keys(*view, "ihello é<CR>second<Esc>");
    REQUIRE(until(session, [&] { return view->state().modified; }));
    CHECK_FALSE(view->edit((root / "other").string()).ok);
    REQUIRE(view->write().ok);
    std::ifstream file(path);
    std::string contents{std::istreambuf_iterator<char>(file), {}};
    CHECK(contents == "hello é\nsecond\n");
    REQUIRE(view->edit((root / "other").string()).ok);
    REQUIRE(view->edit(path).ok);
    REQUIRE(until(session, [&] { return first_line(*view) == "hello é"; }));
    keys(*view, "iX<Esc>");
    REQUIRE(until(session, [&] { return view->state().modified; }));
    CHECK_FALSE(view->write((root / "missing" / "file").string()).ok);
    CHECK(view->state().modified);
}
