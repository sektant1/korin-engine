#include <doctest/doctest.h>
#include "rpc.hpp"

using namespace vimkorin::neovim;

TEST_CASE("rpc: fragmented notifications and responses retain ownership") {
    Rpc rpc({"python3", VIMKORIN_RPC_PEER, "fragment"}, 1000);
    int notifications = 0;
    rpc.notification = [&](std::string_view method, const msgpack::object&) {
        CHECK(method == "ping");
        ++notifications;
    };
    auto response = rpc.call("test", std::tuple{});
    CHECK(response.get().as<std::string>() == "ok");
    CHECK(notifications == 1);
}

TEST_CASE("rpc: errors timeout malformed data and missing executables fail boundedly") {
    CHECK_THROWS(Rpc({"/no/such/neovim"}, 100));
    for (const char* scenario : {"error", "exit", "hang", "malformed", "stderr"}) {
        CAPTURE(scenario);
        Rpc rpc({"python3", VIMKORIN_RPC_PEER, scenario}, 100);
        CHECK_THROWS(rpc.call("test", std::tuple{}));
    }
}
