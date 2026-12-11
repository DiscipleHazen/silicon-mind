#include "ipc/system_handlers.hpp"

namespace silicon_mind::ipc {

void register_system_handlers(IpcRouter& router) {
    router.register_method("system.ping", [](const nlohmann::json&) -> nlohmann::json {
#ifdef __EMSCRIPTEN__
        constexpr const char* kRuntime = "wasm";
#else
        constexpr const char* kRuntime = "desktop";
#endif
        return nlohmann::json{
            {"status", "ok"},
            {"engine", "silicon-mind-core"},
            {"version", "0.1.0"},
            {"cpp_standard", static_cast<long long>(__cplusplus)},
            {"runtime", kRuntime},
            {"capabilities",
             {
                 {"cpp_sandbox", false},
             }},
        };
    });
}

} // namespace silicon_mind::ipc
