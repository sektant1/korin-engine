#include "korin/ui/error.h"
#include "korin/ui/font_atlas.h"

#include <csignal>
#include <cstring>
#include <doctest/doctest.h>
#include <stdexcept>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

using namespace kr::ui;

namespace {
bool contains(Rect outer, Rect inner) {
    return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() &&
           inner.bottom() <= outer.bottom();
}
} // namespace

TEST_CASE("font atlas: the dirty rect covers only the glyphs added since the last upload") {
    FontAtlas atlas;
    CHECK(atlas.dirty_rect() == Rect{0, 0, FontAtlas::kSize, FontAtlas::kSize}); // never uploaded
    atlas.clear_dirty();
    CHECK_FALSE(atlas.dirty());

    const AtlasGlyph* a = atlas.glyph(16, false, U'A');
    REQUIRE(a);
    const AtlasGlyph* b = atlas.glyph(16, true, U'B');
    REQUIRE(b);
    REQUIRE(atlas.dirty());
    const Rect d = atlas.dirty_rect();
    CHECK(contains(d, {a->u, a->v, a->w, a->h}));
    CHECK(contains(d, {b->u, b->v, b->w, b->h}));
    CHECK(d.w * d.h < 64 * 64); // a corner, not the 2048x2048 atlas

    atlas.clear_dirty();
    atlas.glyph(16, false, U'A'); // already there: nothing to upload
    CHECK_FALSE(atlas.dirty());
    CHECK_FALSE(atlas.glyph(16, false, U' ')); // blank glyphs take no texels
    CHECK_FALSE(atlas.dirty());

    atlas.reset();
    CHECK(atlas.dirty_rect() == Rect{0, 0, FontAtlas::kSize, FontAtlas::kSize});
}

TEST_CASE("font atlas: a full atlas draws new glyphs blank instead of failing") {
    FontAtlas atlas;
    CHECK_FALSE(atlas.full());
    char32_t cp = 0x21;
    for (; cp < 0x2000 && !atlas.full(); ++cp) {
        atlas.glyph(400, cp % 2 == 0, cp);
    }
    REQUIRE(atlas.full());
    CHECK(atlas.glyph(400, false, U'\u00C6') == nullptr); // new, and no room
    CHECK(atlas.glyph(400, false, U'\u00C6') == nullptr); // cached blank
    atlas.reset();
    CHECK_FALSE(atlas.full());
    CHECK(atlas.glyph(400, false, U'\u00C6') != nullptr);
}

namespace {
// The core builds without exceptions (Korin rule), so a fatal error cannot unwind back
// into the test. Each case runs in a child process: the handler reports the message
// through a pipe and exits with kHandlerExit.
constexpr int kHandlerExit = 42;
int g_report_fd = -1;

[[noreturn]] void report_and_exit(const char* message) {
    const auto len = std::strlen(message);
    (void)!::write(g_report_fd, message, len);
    ::_exit(kHandlerExit);
}

struct ChildResult {
    int status = 0;
    std::string message;
};

// Runs `body` in a child process and returns its wait status and what it wrote to the pipe.
template <class Fn>
ChildResult run_in_child(Fn body) {
    int fds[2];
    REQUIRE(::pipe(fds) == 0);
    const pid_t pid = ::fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        ::close(fds[0]);
        g_report_fd = fds[1];
        body();
        ::_exit(0);
    }
    ::close(fds[1]);
    ChildResult result;
    char buf[256];
    for (ssize_t n; (n = ::read(fds[0], buf, sizeof buf)) > 0;) {
        result.message.append(buf, std::size_t(n));
    }
    ::close(fds[0]);
    ::waitpid(pid, &result.status, 0);
    return result;
}
} // namespace

TEST_CASE("font atlas: font errors go through the fatal handler") {
    // Default handler: message to stderr, then abort.
    const auto by_default = run_in_child([] {
        ::close(STDERR_FILENO); // keep the expected message out of the test log
        FontAtlas atlas("/nonexistent/regular.ttf", "/nonexistent/bold.ttf");
    });
    CHECK(WIFSIGNALED(by_default.status));
    CHECK(WTERMSIG(by_default.status) == SIGABRT);

    // Installed handler: gets the message and does not return.
    const auto handled = run_in_child([] {
        set_fatal_handler(report_and_exit);
        FontAtlas atlas("/nonexistent/regular.ttf", "/nonexistent/bold.ttf");
    });
    REQUIRE(WIFEXITED(handled.status));
    CHECK(WEXITSTATUS(handled.status) == kHandlerExit);
    CHECK(handled.message == "cannot load font: /nonexistent/regular.ttf");

    // set_fatal_handler returns the previous handler (null = default).
    CHECK(set_fatal_handler(report_and_exit) == nullptr);
    CHECK(set_fatal_handler(nullptr) == report_and_exit);
}
