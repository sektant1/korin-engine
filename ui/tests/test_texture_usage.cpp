#include <doctest/doctest.h>

#include "../backends/vulkan/src/texture_usage.h"

using kr::ui::vulkan::TextureUsage;

TEST_CASE("texture usage: retain all targets until all referencing slots finish") {
    int releases = 0;
    TextureUsage usage(2);
    usage.track(1, [&] { ++releases; });
    usage.track(2, [&] { releases += 10; });
    usage.use(1, 0);
    usage.use(2, 0);
    usage.use(1, 0);
    usage.use(1, 1);
    usage.retire(1);
    usage.retire(2);
    CHECK(releases == 0);
    usage.complete(1);
    CHECK(releases == 0);
    usage.complete(0);
    CHECK(releases == 11);
    usage.complete(0);
    CHECK(releases == 11);
}

TEST_CASE("texture usage: immediate unused release and shutdown drain") {
    int releases = 0;
    TextureUsage usage(2);
    usage.track(1, [&] { ++releases; });
    usage.retire(1);
    CHECK(releases == 1);
    usage.track(2, [&] { ++releases; });
    usage.use(2, 1);
    usage.retire(2);
    CHECK(releases == 1);
    usage.drain();
    CHECK(releases == 2);
}
