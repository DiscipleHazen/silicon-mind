#include "app/local_asset_server.hpp"
#include "graph/complexity_graph.hpp"
#include "ipc/exercise_handlers.hpp"
#include "ipc/graph_handlers.hpp"
#include "ipc/ipc_router.hpp"
#include "ipc/profile_handlers.hpp"
#include "ipc/system_handlers.hpp"
#include "storage/profile_manager.hpp"
#include "templates/template_engine.hpp"

#include "webview/webview.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

std::optional<std::string> get_env_var(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&value, &len, name) != 0 || value == nullptr) {
        return std::nullopt;
    }
    std::unique_ptr<char, decltype(&std::free)> guard(value, &std::free);
    if (len == 0 || value[0] == '\0') {
        return std::nullopt;
    }
    return std::string(value);
#else
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return std::nullopt;
    }
    return std::string(value);
#endif
}

std::filesystem::path executable_directory() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD copied = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (copied == 0) {
            return std::filesystem::current_path();
        }
        if (copied < buffer.size()) {
            buffer.resize(copied);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        return exe.parent_path();
    }
    return std::filesystem::current_path();
#endif
}

std::optional<std::filesystem::path> find_ui_dist_dir() {
    std::error_code ec;
    std::vector<std::filesystem::path> candidates;

    if (auto env_dist = get_env_var("SILICON_MIND_UI_DIST")) {
        candidates.emplace_back(*env_dist);
    }

    const auto exe_dir = executable_directory();
    candidates.push_back(exe_dir / "ui" / "dist");
    candidates.push_back(exe_dir / "dist");

#ifdef SILICON_MIND_REPO_UI_DIST
    candidates.emplace_back(SILICON_MIND_REPO_UI_DIST);
#endif

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate / "index.html", ec)) {
            return std::filesystem::weakly_canonical(candidate, ec);
        }
    }
    return std::nullopt;
}

std::filesystem::path resolve_profiles_dir() {
    if (auto env_dir = get_env_var("SILICON_MIND_PROFILES_DIR")) {
        return std::filesystem::path(*env_dir);
    }

    std::error_code ec;
#if defined(SILICON_MIND_REPO_ROOT) && defined(SILICON_MIND_REPO_PROFILES_DIR)
    const std::filesystem::path repo_root(SILICON_MIND_REPO_ROOT);
    if (std::filesystem::exists(repo_root / "CMakeLists.txt", ec) &&
        std::filesystem::exists(repo_root / "content", ec)) {
        return std::filesystem::path(SILICON_MIND_REPO_PROFILES_DIR);
    }
#endif

    return executable_directory() / "data" / "profiles";
}

std::filesystem::path resolve_content_dir() {
    std::error_code ec;
    std::vector<std::filesystem::path> candidates;

    if (auto env_dir = get_env_var("SILICON_MIND_CONTENT_DIR")) {
        candidates.emplace_back(*env_dir);
    }

    const auto exe_dir = executable_directory();
    candidates.push_back(exe_dir / "content");

#ifdef SILICON_MIND_REPO_CONTENT_DIR
    candidates.emplace_back(SILICON_MIND_REPO_CONTENT_DIR);
#endif

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate / "graph_edges.json", ec)) {
            return std::filesystem::weakly_canonical(candidate, ec);
        }
    }

    return exe_dir / "content";
}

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

int run_ping_self_check() {
    try {
        // Side-effect-free on disk: ProfileManager does not create directories on construction,
        // and system.ping, graph.get_map_state, and exercise.instantiate are strictly read-only.
        const auto content_dir = resolve_content_dir();
        silicon_mind::storage::ProfileManager profile_manager(resolve_profiles_dir());
        const auto graph = silicon_mind::graph::ComplexityGraph::load_from_directory(content_dir);
        const auto template_engine = load_templates_for_graph(content_dir, graph);

        silicon_mind::ipc::IpcRouter router;
        silicon_mind::ipc::register_system_handlers(router);
        silicon_mind::ipc::register_profile_handlers(router, profile_manager);
        silicon_mind::ipc::register_graph_handlers(router, graph, profile_manager);
        silicon_mind::ipc::register_exercise_handlers(router, template_engine, graph, profile_manager);

        const std::string raw = router.dispatch(R"({"jsonrpc":"2.0","id":1,"method":"system.ping","params":{}})");
        const auto response = nlohmann::json::parse(raw, nullptr, false);
        if (response.is_discarded() || !response.contains("result")) {
            return 1;
        }

        const auto& result = response.at("result");
        const bool ping_ok =
            result.contains("status") && result.at("status") == "ok" &&
            result.contains("engine") && result.at("engine") == "silicon-mind-core";
        if (!ping_ok) {
            return 1;
        }

        const std::string map_raw =
            router.dispatch(R"({"jsonrpc":"2.0","id":2,"method":"graph.get_map_state","params":{}})");
        const auto map_response = nlohmann::json::parse(map_raw, nullptr, false);
        if (map_response.is_discarded() || !map_response.contains("result")) {
            return 1;
        }

        const auto& map_result = map_response.at("result");
        const bool map_ok =
            map_result.contains("access_mode") && map_result.at("access_mode") == "open_nonlinear" &&
            map_result.contains("nodes") && map_result.at("nodes").is_array() &&
            !map_result.at("nodes").empty();
        if (!map_ok) {
            return 1;
        }

        const std::string inst_raw = router.dispatch(
            R"({"jsonrpc":"2.0","id":3,"method":"exercise.instantiate","params":{"template_id":"tpl_perm_overflow_hunt_02","seed":42}})");
        const auto inst_response = nlohmann::json::parse(inst_raw, nullptr, false);
        if (inst_response.is_discarded() || !inst_response.contains("result")) {
            return 1;
        }

        const auto& inst = inst_response.at("result");
        const bool inst_ok =
            inst.contains("template_id") && inst.at("template_id") == "tpl_perm_overflow_hunt_02" &&
            inst.contains("seed") && inst.at("seed") == 42 &&
            inst.contains("prompt_markdown") && inst.at("prompt_markdown").is_string() &&
            !inst.at("prompt_markdown").get<std::string>().empty() &&
            inst.contains("initial_snapshot") && inst.at("initial_snapshot").is_object() &&
            inst.contains("payload") && inst.at("payload").is_object() &&
            !inst.at("payload").contains("correct_line_index") &&
            !inst.contains("solution_explanation_md") &&
            !inst.contains("reveal_steps");
        return inst_ok ? 0 : 1;
    } catch (...) {
        return 1;
    }
}

std::string make_missing_ui_html() {
    return R"(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<title>Silicon Mind — UI Bundle Missing</title>
<style>
  body { margin: 0; min-height: 100vh; display: grid; place-items: center; background: #0B0F17; color: #E6EDF3; font-family: system-ui, sans-serif; }
  .card { max-width: 560px; padding: 28px 32px; background: #131A26; border: 1px solid #263248; border-radius: 12px; }
  h1 { margin: 0 0 12px; font-size: 20px; color: #38BDF8; }
  code { background: #0B0F17; padding: 2px 6px; border-radius: 4px; font-family: ui-monospace, Consolas, monospace; color: #34D399; }
</style>
</head>
<body>
  <div class="card">
    <h1>Silicon Mind — Bundled UI Not Found</h1>
    <p>Build the frontend assets first with <code>npm --prefix ui run build</code>, or launch in Debug mode with Vite running at <code>http://localhost:5173</code>.</p>
  </div>
</body>
</html>)";
}

int run_app(const std::vector<std::string>& args) {
    bool force_dist = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--check-ping") {
            return run_ping_self_check();
        }
        if (args[i] == "--dist") {
            force_dist = true;
        }
    }

    const auto content_dir = resolve_content_dir();
    silicon_mind::storage::ProfileManager profile_manager(resolve_profiles_dir());
    const auto graph = silicon_mind::graph::ComplexityGraph::load_from_directory(content_dir);
    const auto template_engine = load_templates_for_graph(content_dir, graph);

    silicon_mind::ipc::IpcRouter router;
    silicon_mind::ipc::register_system_handlers(router);
    silicon_mind::ipc::register_profile_handlers(router, profile_manager);
    silicon_mind::ipc::register_graph_handlers(router, graph, profile_manager);
    silicon_mind::ipc::register_exercise_handlers(router, template_engine, graph, profile_manager);

#ifdef NDEBUG
    constexpr bool kEnableDevTools = false;
    const bool use_bundled_dist = true;
#else
    constexpr bool kEnableDevTools = true;
    const bool use_bundled_dist = force_dist;
#endif

    webview::webview w(kEnableDevTools, nullptr);
    w.set_title("Silicon Mind");
    w.set_size(1440, 900, WEBVIEW_HINT_NONE);
    w.set_size(1024, 680, WEBVIEW_HINT_MIN);

    w.bind("silicon_mind_rpc", [&router](const std::string& raw_args) -> std::string {
        const auto args_json = nlohmann::json::parse(raw_args, nullptr, false);
        if (args_json.is_discarded() || !args_json.is_array() || args_json.empty()) {
            return router.dispatch("");
        }

        const auto& first = args_json.at(0);
        if (first.is_string()) {
            return router.dispatch(first.get<std::string>());
        }
        return router.dispatch_json(first).dump();
    });

    std::unique_ptr<silicon_mind::app::LocalAssetServer> asset_server;

    if (auto explicit_url = get_env_var("SILICON_MIND_UI_URL")) {
        w.navigate(*explicit_url);
    } else if (use_bundled_dist) {
        if (auto dist_dir = find_ui_dist_dir()) {
            asset_server = std::make_unique<silicon_mind::app::LocalAssetServer>(*dist_dir);
            if (asset_server->start()) {
                w.navigate(asset_server->url());
            } else {
                w.set_html(make_missing_ui_html());
            }
        } else {
            w.set_html(make_missing_ui_html());
        }
    } else {
        w.navigate("http://localhost:5173");
    }

    w.run();
    return 0;
}

} // namespace

#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* raw_argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    std::vector<std::string> args;

    if (raw_argv != nullptr) {
        std::unique_ptr<LPWSTR, decltype(&::LocalFree)> guard(raw_argv, &::LocalFree);
        args.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            const int needed = ::WideCharToMultiByte(CP_UTF8, 0, raw_argv[i], -1, nullptr, 0, nullptr, nullptr);
            if (needed > 1) {
                std::string utf8(static_cast<std::size_t>(needed - 1), '\0');
                ::WideCharToMultiByte(CP_UTF8, 0, raw_argv[i], -1, utf8.data(), needed, nullptr, nullptr);
                args.push_back(std::move(utf8));
            } else {
                args.emplace_back();
            }
        }
    }

    return run_app(args);
}
#else
int main(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        args.emplace_back(argv[i] ? argv[i] : "");
    }
    return run_app(args);
}
#endif
