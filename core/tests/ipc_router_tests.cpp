#include <catch2/catch_test_macros.hpp>

#include "ipc/ipc_router.hpp"
#include "ipc/system_handlers.hpp"

#include <nlohmann/json.hpp>
#include <sqlite3.h>

#include <stdexcept>
#include <string>

using silicon_mind::ipc::IpcRouter;
using silicon_mind::ipc::register_system_handlers;

TEST_CASE("system.ping returns ok status and engine metadata", "[ipc][system]") {
    IpcRouter router;
    register_system_handlers(router);

    REQUIRE(router.has_method("system.ping"));

    const std::string raw = router.dispatch(R"({
        "jsonrpc": "2.0",
        "id": 42,
        "method": "system.ping",
        "params": {}
    })");

    const auto response = nlohmann::json::parse(raw);
    REQUIRE(response.at("jsonrpc") == "2.0");
    REQUIRE(response.at("id") == 42);
    REQUIRE(response.contains("result"));
    REQUIRE_FALSE(response.contains("error"));

    const auto& result = response.at("result");
    REQUIRE(result.at("status") == "ok");
    REQUIRE(result.at("engine") == "silicon-mind-core");
    REQUIRE(result.at("version") == "0.1.0");
    REQUIRE(result.at("cpp_standard").get<long long>() >= 202002LL);
    REQUIRE(result.at("runtime") == "desktop");
    REQUIRE(result.at("capabilities").at("cpp_sandbox") == false);
}

TEST_CASE("IpcRouter returns standard JSON-RPC error codes", "[ipc][errors]") {
    IpcRouter router;
    register_system_handlers(router);

    SECTION("malformed JSON produces -32700 Parse Error") {
        const auto response = nlohmann::json::parse(router.dispatch("{not valid json"));
        REQUIRE(response.at("id").is_null());
        REQUIRE(response.at("error").at("code") == -32700);
    }

    SECTION("missing method produces -32600 Invalid Request") {
        const auto response = nlohmann::json::parse(router.dispatch(R"({"jsonrpc":"2.0","id":"req-1"})"));
        REQUIRE(response.at("id") == "req-1");
        REQUIRE(response.at("error").at("code") == -32600);
    }

    SECTION("unknown method produces -32601 Method Not Found") {
        const auto response = nlohmann::json::parse(
            router.dispatch(R"({"jsonrpc":"2.0","id":7,"method":"profile.nonexistent","params":{}})"));
        REQUIRE(response.at("id") == 7);
        REQUIRE(response.at("error").at("code") == -32601);
    }

    SECTION("handler exception produces -32603 Internal Error") {
        router.register_method("test.throw", [](const nlohmann::json&) -> nlohmann::json {
            throw std::runtime_error("simulated failure");
        });

        const auto response = nlohmann::json::parse(
            router.dispatch(R"({"jsonrpc":"2.0","id":9,"method":"test.throw","params":{}})"));
        REQUIRE(response.at("id") == 9);
        REQUIRE(response.at("error").at("code") == -32603);
        REQUIRE(response.at("error").at("message") == "simulated failure");
    }
}

TEST_CASE("SQLite3 amalgamation target links and reports 3.x version", "[sqlite][scaffold]") {
    const char* version = sqlite3_libversion();
    REQUIRE(version != nullptr);
    REQUIRE(std::string(version).rfind("3.", 0) == 0);
}
