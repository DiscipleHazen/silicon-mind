#include "graph/complexity_graph.hpp"
#include "ipc/exercise_handlers.hpp"
#include "ipc/graph_handlers.hpp"
#include "ipc/ipc_router.hpp"
#include "ipc/profile_handlers.hpp"
#include "ipc/system_handlers.hpp"
#include "storage/profile_manager.hpp"
#include "templates/template_engine.hpp"

#include <emscripten/bind.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>

namespace {

silicon_mind::templates::TemplateEngine load_templates_for_graph(
    const std::filesystem::path& content_dir,
    const silicon_mind::graph::ComplexityGraph& graph) {
    std::unordered_set<std::string> valid_node_ids;
    valid_node_ids.reserve(graph.catalog().nodes.size());
    for (const auto& node : graph.catalog().nodes) {
        valid_node_ids.insert(node.id);
    }
    return silicon_mind::templates::TemplateEngine::load_from_directory(content_dir, &valid_node_ids);
}

// Persistent engine context kept alive across Embind RPC calls.
// Member declaration order guarantees router is destroyed before the
// engines whose references its registered handlers capture.
struct WasmEngineContext {
    silicon_mind::storage::ProfileManager profile_manager;
    silicon_mind::graph::ComplexityGraph graph;
    silicon_mind::templates::TemplateEngine template_engine;
    silicon_mind::ipc::IpcRouter router;

    WasmEngineContext(const std::filesystem::path& profiles_dir,
                      const std::filesystem::path& content_dir)
        : profile_manager(profiles_dir),
          graph(silicon_mind::graph::ComplexityGraph::load_from_directory(content_dir)),
          template_engine(load_templates_for_graph(content_dir, graph)) {
        silicon_mind::ipc::register_system_handlers(router);
        silicon_mind::ipc::register_profile_handlers(router, profile_manager);
        silicon_mind::ipc::register_graph_handlers(router, graph, profile_manager);
        silicon_mind::ipc::register_exercise_handlers(router, template_engine, graph, profile_manager);

        router.register_method("sandbox.compile_and_run", [](const nlohmann::json&) -> nlohmann::json {
            throw silicon_mind::ipc::IpcError(
                silicon_mind::ipc::kSandboxNotAvailable,
                "Native desktop build required for live C++20 sandbox execution.");
        });
    }
};

std::unique_ptr<WasmEngineContext> g_engine_context;

void init_engine(const std::string& profiles_dir, const std::string& content_dir) {
    // Destroy any prior context before constructing a fresh one.
    g_engine_context.reset();
    g_engine_context = std::make_unique<WasmEngineContext>(
        std::filesystem::path(profiles_dir),
        std::filesystem::path(content_dir));
}

std::string dispatch_rpc(const std::string& raw_request) {
    if (!g_engine_context) {
        const nlohmann::json error_response{
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error",
             {
                 {"code", silicon_mind::ipc::kInternalError},
                 {"message", "Silicon Mind Wasm engine is not initialized. Call init_engine() first."},
             }},
        };
        return error_response.dump();
    }
    return g_engine_context->router.dispatch(raw_request);
}

} // namespace

EMSCRIPTEN_BINDINGS(silicon_mind_wasm_module) {
    emscripten::function("init_engine", &init_engine);
    emscripten::function("dispatch_rpc", &dispatch_rpc);
}
