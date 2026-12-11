#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "fsrs/fsrs6_scheduler.hpp"
#include "graph/complexity_graph.hpp"
#include "graph/content_loader.hpp"
#include "graph/graph_types.hpp"
#include "ipc/graph_handlers.hpp"
#include "ipc/ipc_router.hpp"
#include "ipc/profile_handlers.hpp"
#include "storage/profile_manager.hpp"
#include "storage/profile_store.hpp"
#include "storage/profile_types.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

using silicon_mind::fsrs::Fsrs6Scheduler;
using silicon_mind::graph::CardScheduleInput;
using silicon_mind::graph::ComplexityGraph;
using silicon_mind::graph::ContentLoader;
using silicon_mind::graph::EdgeDef;
using silicon_mind::graph::EdgeKind;
using silicon_mind::graph::EdgeStatus;
using silicon_mind::graph::GraphCatalog;
using silicon_mind::graph::GraphError;
using silicon_mind::graph::GraphErrorCode;
using silicon_mind::graph::NodeDef;
using silicon_mind::graph::NodeProgressInput;
using silicon_mind::graph::ProgressSnapshot;
using silicon_mind::graph::RecommendationReason;
using silicon_mind::graph::SubjectDef;
using silicon_mind::graph::TierDef;
using silicon_mind::ipc::IpcRouter;
using silicon_mind::ipc::register_graph_handlers;
using silicon_mind::ipc::register_profile_handlers;
using silicon_mind::storage::FsrsCardRecord;
using silicon_mind::storage::NodeProgress;
using silicon_mind::storage::ProfileManager;
using silicon_mind::storage::ProfileStore;

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& prefix = "sm_graph_test_") {
        static std::atomic<std::uint64_t> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto id = counter.fetch_add(1, std::memory_order_relaxed);
        path_ = std::filesystem::temp_directory_path() /
                (prefix + std::to_string(stamp) + "_" + std::to_string(id));
        std::filesystem::create_directories(path_);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

void write_text_file(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out << content;
    out.flush();
    REQUIRE(out.good());
}

void write_json_file(const std::filesystem::path& path, const nlohmann::json& doc) {
    write_text_file(path, doc.dump(2));
}

nlohmann::json make_base_manifest() {
    return nlohmann::json{
        {"version", "1.0.0"},
        {"access_mode", "open_nonlinear"},
        {"tiers", nlohmann::json::array({
            {{"tier", 1}, {"name", "Mathematical Bedrock"}, {"color", "#38BDF8"}},
            {{"tier", 2}, {"name", "Silicon & Hardware"}, {"color", "#34D399"}},
            {{"tier", 4}, {"name", "Theory & Information"}, {"color", "#F472B6"}},
        })},
        {"subjects", nlohmann::json::array({
            {{"id", "discrete_math"}, {"name", "Discrete Mathematics"}, {"tier", 1}},
            {{"id", "digital_logic"}, {"name", "Digital Logic & Boolean Algebra"}, {"tier", 2}},
            {{"id", "computer_systems"}, {"name", "Computer Systems"}, {"tier", 2}},
            {{"id", "cs_theory_algorithms"}, {"name", "CS Theory & Algorithms"}, {"tier", 4}},
        })},
        {"nodes", nlohmann::json::array({
            {{"id", "discrete_math.multiplication_rule"}, {"subject", "discrete_math"}, {"tier", 1}, {"status", "planned_phase_1"}},
            {{"id", "discrete_math.permutations_intro"}, {"subject", "discrete_math"}, {"tier", 1}, {"status", "planned_phase_1"}},
            {{"id", "digital_logic.bitwise_basics"}, {"subject", "digital_logic"}, {"tier", 2}, {"status", "planned_phase_1"}},
            {{"id", "computer_systems.stack_frames"}, {"subject", "computer_systems"}, {"tier", 2}, {"status", "planned_phase_1"}},
            {{"id", "cs_theory_algorithms.backtracking_complexity"}, {"subject", "cs_theory_algorithms"}, {"tier", 4}, {"status", "planned_phase_1"}},
        })},
        {"edges", nlohmann::json::array({
            {{"from", "discrete_math.multiplication_rule"}, {"to", "discrete_math.permutations_intro"}, {"kind", "prerequisite"}, {"relation", "ordered selection without replacement"}},
            {{"from", "digital_logic.bitwise_basics"}, {"to", "computer_systems.stack_frames"}, {"kind", "prerequisite"}, {"relation", "word width & memory addressing"}},
            {{"from", "discrete_math.permutations_intro"}, {"to", "computer_systems.stack_frames"}, {"kind", "bridge"}, {"relation", "iterative vs recursive stack frames"}},
            {{"from", "discrete_math.permutations_intro"}, {"to", "cs_theory_algorithms.backtracking_complexity"}, {"kind", "bridge"}, {"relation", "O(n!) permutation search tree explosion"}},
        })},
    };
}

nlohmann::json make_valid_node_json(
    const std::string& id,
    const std::string& title,
    const std::string& subject,
    int tier,
    const std::vector<std::string>& prerequisites = {},
    const nlohmann::json& bridge_edges = nlohmann::json::array(),
    const nlohmann::json& linked_review_nodes = nlohmann::json::array()) {
    return nlohmann::json{
        {"id", id},
        {"title", title},
        {"subject", subject},
        {"tier", tier},
        {"granularity", "atomic"},
        {"estimated_study_minutes", 10},
        {"is_fundamental_theorem", false},
        {"summary", "Atomic curriculum concept summary for " + title + " mapped to C++20 hardware."},
        {"prerequisites", prerequisites},
        {"review_primer", {
            {"recap_bullets", nlohmann::json::array({
                "Concise recap bullet refreshing the prerequisite mental model."
            })},
            {"linked_review_nodes", linked_review_nodes},
            {"warmup_template_ids", nlohmann::json::array()},
        }},
        {"bridge_edges", bridge_edges},
        {"cpp_reference", {
            {"code", "int sample(int x) { return x + 1; }"},
            {"big_o_time", "O(1)"},
            {"big_o_space", "O(1)"},
            {"explanation", "Constant-time register operation."},
        }},
        {"systems_mapping", {
            {"primary_lens", "bit_register_viewer"},
            {"secondary_lenses", nlohmann::json::array({"memory_stack_grid"})},
            {"hardware_concept", "Direct 64-bit general-purpose register arithmetic."},
            {"memory_or_cpu_layer", "registers"},
        }},
        {"template_ids", nlohmann::json::array({"tpl_sample_01"})},
    };
}

nlohmann::json call_rpc(const IpcRouter& router, const std::string& method, const nlohmann::json& params) {
    const nlohmann::json req{
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", method},
        {"params", params},
    };
    return router.dispatch_json(req);
}

const silicon_mind::graph::EvaluatedNode& find_node(
    const silicon_mind::graph::MapState& state,
    const std::string& node_id) {
    for (const auto& n : state.nodes) {
        if (n.id == node_id) {
            return n;
        }
    }
    throw std::runtime_error("Expected node not found in MapState: " + node_id);
}

const silicon_mind::graph::EvaluatedTier& find_tier(
    const silicon_mind::graph::MapState& state,
    int tier) {
    for (const auto& t : state.tiers) {
        if (t.tier == tier) {
            return t;
        }
    }
    throw std::runtime_error("Expected tier not found in MapState: " + std::to_string(tier));
}

} // namespace

TEST_CASE("ComplexityGraph loads real repository content/ cleanly without duplicating edges", "[graph][content]") {
    const std::filesystem::path content_dir(SILICON_MIND_REPO_CONTENT_DIR);
    const ComplexityGraph graph = ComplexityGraph::load_from_directory(content_dir);

    REQUIRE(graph.catalog().access_mode == "open_nonlinear");
    REQUIRE(graph.catalog().tiers.size() == 6);
    REQUIRE(graph.catalog().subjects.size() == 22);
    REQUIRE(graph.node_count() == 5);
    REQUIRE(graph.edge_count() == 4);

    // Full content node loaded from content/subjects/discrete_math/nodes/permutations_intro.json
    const auto& perm = graph.get_node("discrete_math.permutations_intro");
    REQUIRE(perm.has_full_content);
    REQUIRE(perm.status == "ready");
    REQUIRE(perm.title == "Permutations & 64-Bit Integer Ceilings");
    REQUIRE(perm.review_primer.has_value());
    REQUIRE(perm.review_primer->recap_bullets.size() == 3);
    REQUIRE(perm.review_primer->linked_review_nodes.size() == 2);
    REQUIRE(perm.cpp_reference.has_value());
    REQUIRE(perm.systems_mapping.has_value());
    REQUIRE(perm.systems_mapping->primary_lens == "bit_register_viewer");
    REQUIRE(perm.template_ids == std::vector<std::string>{"tpl_perm_overflow_hunt_02"});

    // All 5 Phase 1 vertical-slice nodes now have full schema-validated content files
    for (const auto& n : graph.catalog().nodes) {
        REQUIRE(n.has_full_content);
        REQUIRE(n.status == "ready");
        REQUIRE(n.review_primer.has_value());
        REQUIRE(n.cpp_reference.has_value());
        REQUIRE(n.systems_mapping.has_value());
        REQUIRE_FALSE(n.template_ids.empty());
    }

    const auto& mult = graph.get_node("discrete_math.multiplication_rule");
    REQUIRE(mult.title == "Multiplication Rule & Bit-Width State Spaces");
    REQUIRE(mult.systems_mapping->primary_lens == "bit_register_viewer");

    const auto& bits = graph.get_node("digital_logic.bitwise_basics");
    REQUIRE(bits.systems_mapping->primary_lens == "bit_register_viewer");

    const auto& frames = graph.get_node("computer_systems.stack_frames");
    REQUIRE(frames.title == "64-Bit Call Stack Frames & Virtual Memory Layout");
    REQUIRE(frames.systems_mapping->primary_lens == "memory_stack_grid");
    REQUIRE(frames.template_ids.size() == 2);

    const auto& bt = graph.get_node("cs_theory_algorithms.backtracking_complexity");
    REQUIRE(bt.systems_mapping->primary_lens == "memory_stack_grid");

    // Non-empty relations from graph_edges.json are preserved after node-file reconciliation
    const auto bridges = graph.outgoing_bridges("discrete_math.permutations_intro");
    REQUIRE(bridges.size() == 2);
    for (const auto& b : bridges) {
        REQUIRE_FALSE(b.relation.empty());
    }
    const auto prereqs = graph.prerequisites_of("discrete_math.permutations_intro");
    REQUIRE(prereqs == std::vector<std::string>{"discrete_math.multiplication_rule"});

    // Verify deterministic topological order respects prerequisite edges
    const auto& topo = graph.topological_order();
    REQUIRE(topo.size() == 5);
    auto pos = [&](const std::string& id) {
        const auto it = std::find(topo.begin(), topo.end(), id);
        REQUIRE(it != topo.end());
        return std::distance(topo.begin(), it);
    };
    REQUIRE(pos("discrete_math.multiplication_rule") < pos("discrete_math.permutations_intro"));
    REQUIRE(pos("digital_logic.bitwise_basics") < pos("computer_systems.stack_frames"));
}

TEST_CASE("Open-access invariant: all 5 nodes are always enterable and 0.70 threshold drives review_primer", "[graph][open_access]") {
    const ComplexityGraph graph =
        ComplexityGraph::load_from_directory(std::filesystem::path(SILICON_MIND_REPO_CONTENT_DIR));

    SECTION("At 0% mastery, every node across Tiers 1, 2, 4 is enterable and prereq nodes surface review_primer") {
        ProgressSnapshot empty;
        empty.now_ms = 1'765'500'000'000LL;
        const auto state = graph.evaluate_map_state(empty);

        REQUIRE(state.nodes.size() == 5);
        for (const auto& n : state.nodes) {
            REQUIRE(n.enterable);
            REQUIRE_FALSE(n.locked);
            REQUIRE(n.mastery == Catch::Approx(0.0));
            REQUIRE(n.glow == Catch::Approx(0.0));
        }

        const auto& perm = find_node(state, "discrete_math.permutations_intro");
        REQUIRE(perm.review_primer_recommended);
        REQUIRE(perm.missing_prereq_count == 1);
        REQUIRE(perm.missing_prerequisites == std::vector<std::string>{"discrete_math.multiplication_rule"});
        REQUIRE_FALSE(perm.prereqs_satisfied);

        const auto& frames = find_node(state, "computer_systems.stack_frames");
        REQUIRE(frames.review_primer_recommended);
        REQUIRE(frames.missing_prerequisites == std::vector<std::string>{"digital_logic.bitwise_basics"});

        const auto& mult = find_node(state, "discrete_math.multiplication_rule");
        REQUIRE_FALSE(mult.review_primer_recommended);
        REQUIRE(mult.prereqs_satisfied);

        const auto& bt = find_node(state, "cs_theory_algorithms.backtracking_complexity");
        REQUIRE(bt.enterable);
        REQUIRE_FALSE(bt.locked);
        REQUIRE_FALSE(bt.review_primer_recommended);
    }

    SECTION("Boundary check around 0.70 prerequisite mastery threshold") {
        ProgressSnapshot snap;
        snap.now_ms = 1'765'500'000'000LL;
        snap.node_progress["discrete_math.multiplication_rule"] =
            NodeProgressInput{"discrete_math.multiplication_rule", 0.699, 3, 2, false, 1'765'490'000'000LL};
        snap.node_progress["digital_logic.bitwise_basics"] =
            NodeProgressInput{"digital_logic.bitwise_basics", 0.70, 5, 4, false, 1'765'490'000'000LL};

        const auto state = graph.evaluate_map_state(snap);

        const auto& perm = find_node(state, "discrete_math.permutations_intro");
        REQUIRE(perm.enterable);
        REQUIRE(perm.review_primer_recommended);
        REQUIRE(perm.missing_prereq_count == 1);

        const auto& frames = find_node(state, "computer_systems.stack_frames");
        REQUIRE(frames.enterable);
        REQUIRE_FALSE(frames.review_primer_recommended);
        REQUIRE(frames.missing_prereq_count == 0);
        REQUIRE(frames.prereqs_satisfied);

        // NodeDetail reflects identical threshold behavior
        const auto perm_detail = graph.evaluate_node_detail("discrete_math.permutations_intro", snap);
        REQUIRE(perm_detail.enterable);
        REQUIRE_FALSE(perm_detail.locked);
        REQUIRE(perm_detail.review_primer_recommended);
        REQUIRE(perm_detail.prerequisites.size() == 1);
        REQUIRE(perm_detail.prerequisites[0].below_threshold);
        REQUIRE(perm_detail.prerequisites[0].mastery == Catch::Approx(0.699));
        REQUIRE(perm_detail.review_primer.linked_review_nodes.size() == 2);
        REQUIRE(perm_detail.review_primer.linked_review_nodes[0].below_threshold);
        REQUIRE_FALSE(perm_detail.review_primer.linked_review_nodes[1].below_threshold);

        const auto frames_detail = graph.evaluate_node_detail("computer_systems.stack_frames", snap);
        REQUIRE_FALSE(frames_detail.review_primer_recommended);
        REQUIRE(frames_detail.prerequisites.size() == 1);
        REQUIRE_FALSE(frames_detail.prerequisites[0].below_threshold);
        REQUIRE(frames_detail.bridge_edges.size() == 1);
        REQUIRE(frames_detail.bridge_edges[0].direction == "incoming");
        REQUIRE(frames_detail.bridge_edges[0].peer_node_id == "discrete_math.permutations_intro");
    }

    SECTION("Multi-prerequisite node recommends primer until ALL prerequisites reach 0.70") {
        GraphCatalog catalog;
        catalog.version = "1.0.0";
        catalog.access_mode = "open_nonlinear";
        catalog.tiers = {{1, "Math", "#38BDF8"}, {2, "Hardware", "#34D399"}};
        catalog.subjects = {{"math", "Math", 1}, {"hw", "Hardware", 2}};
        catalog.nodes = {
            NodeDef{"math.a", "A", "math", 1, "ready", false},
            NodeDef{"math.b", "B", "math", 1, "ready", false},
            NodeDef{"hw.c", "C", "hw", 2, "ready", false},
        };
        catalog.edges = {
            EdgeDef{"math.a", "hw.c", EdgeKind::Prerequisite, "foundation a"},
            EdgeDef{"math.b", "hw.c", EdgeKind::Prerequisite, "foundation b"},
        };

        const ComplexityGraph multi = ComplexityGraph::from_catalog(std::move(catalog));
        ProgressSnapshot snap;
        snap.node_progress["math.a"] = NodeProgressInput{"math.a", 0.85, 4, 4, false, std::nullopt};
        snap.node_progress["math.b"] = NodeProgressInput{"math.b", 0.50, 2, 1, false, std::nullopt};

        const auto state = multi.evaluate_map_state(snap);
        const auto& c = find_node(state, "hw.c");
        REQUIRE(c.enterable);
        REQUIRE_FALSE(c.locked);
        REQUIRE(c.review_primer_recommended);
        REQUIRE(c.missing_prerequisites == std::vector<std::string>{"math.b"});
    }
}

TEST_CASE("Full multi-node fixture loading and non-empty relation preservation during deduplication", "[graph][content][fixtures]") {
    ScopedTempDir tmp;
    const auto content_dir = tmp.path() / "content";

    nlohmann::json manifest = make_base_manifest();
    manifest["nodes"][0]["status"] = "ready";
    manifest["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
    manifest["nodes"][1]["status"] = "ready";
    manifest["nodes"][1]["file"] = "content/subjects/discrete_math/nodes/permutations_intro.json";
    manifest["nodes"][2]["status"] = "ready";
    manifest["nodes"][2]["file"] = "content/subjects/digital_logic/nodes/bitwise_basics.json";
    manifest["nodes"][3]["status"] = "ready";
    manifest["nodes"][3]["file"] = "content/subjects/computer_systems/nodes/stack_frames.json";
    manifest["nodes"][4]["status"] = "ready";
    manifest["nodes"][4]["file"] = "content/subjects/cs_theory_algorithms/nodes/backtracking_complexity.json";

    // Make one manifest bridge have an empty relation so the node file's relation fills it,
    // while keeping the other bridge's non-empty manifest relation intact (Safeguard #2).
    manifest["edges"][2]["relation"] = "";

    // Also add a reciprocal bridge edge (backtracking -> permutations) to verify mutual bridges are allowed.
    manifest["edges"].push_back({
        {"from", "cs_theory_algorithms.backtracking_complexity"},
        {"to", "discrete_math.permutations_intro"},
        {"kind", "bridge"},
        {"relation", "combinatorial lower bound for recursive search"},
    });

    write_json_file(content_dir / "graph_edges.json", manifest);

    write_json_file(
        content_dir / "subjects/discrete_math/nodes/multiplication_rule.json",
        make_valid_node_json("discrete_math.multiplication_rule", "Multiplication Rule", "discrete_math", 1));

    write_json_file(
        content_dir / "subjects/discrete_math/nodes/permutations_intro.json",
        make_valid_node_json(
            "discrete_math.permutations_intro",
            "Permutations Intro",
            "discrete_math",
            1,
            {"discrete_math.multiplication_rule"},
            nlohmann::json::array({
                {{"target", "computer_systems.stack_frames"}, {"relation", "node-file stack relation filled in"}},
                {{"target", "cs_theory_algorithms.backtracking_complexity"}, {"relation", "alternate node-file text"}},
            }),
            nlohmann::json::array({
                {{"node_id", "discrete_math.multiplication_rule"}, {"why_it_matters", "Core counting foundation."}},
            })));

    write_json_file(
        content_dir / "subjects/digital_logic/nodes/bitwise_basics.json",
        make_valid_node_json("digital_logic.bitwise_basics", "Bitwise Basics", "digital_logic", 2));

    write_json_file(
        content_dir / "subjects/computer_systems/nodes/stack_frames.json",
        make_valid_node_json(
            "computer_systems.stack_frames",
            "Stack Frames",
            "computer_systems",
            2,
            {"digital_logic.bitwise_basics"}));

    write_json_file(
        content_dir / "subjects/cs_theory_algorithms/nodes/backtracking_complexity.json",
        make_valid_node_json(
            "cs_theory_algorithms.backtracking_complexity",
            "Backtracking Complexity",
            "cs_theory_algorithms",
            4));

    const ComplexityGraph graph = ComplexityGraph::load_from_directory(content_dir);
    REQUIRE(graph.node_count() == 5);
    REQUIRE(graph.edge_count() == 5); // 2 prereqs + 3 bridges (no duplicates)

    for (const auto& node : graph.catalog().nodes) {
        REQUIRE(node.has_full_content);
        REQUIRE(node.status == "ready");
    }

    // Verify Safeguard #2:
    // 1. Prerequisite edge kept its non-empty manifest relation (not overwritten by empty node.prerequisites)
    // 2. Bridge edge with empty manifest relation got filled by the node file's non-empty relation
    // 3. Bridge edge with non-empty manifest relation stayed non-empty
    const auto map = graph.evaluate_map_state(ProgressSnapshot{});
    bool checked_prereq = false;
    bool checked_filled_bridge = false;
    bool checked_preserved_bridge = false;
    for (const auto& e : map.edges) {
        if (e.from == "discrete_math.multiplication_rule" && e.to == "discrete_math.permutations_intro") {
            REQUIRE(e.relation == "ordered selection without replacement");
            checked_prereq = true;
        }
        if (e.from == "discrete_math.permutations_intro" && e.to == "computer_systems.stack_frames") {
            REQUIRE(e.relation == "node-file stack relation filled in");
            checked_filled_bridge = true;
        }
        if (e.from == "discrete_math.permutations_intro" && e.to == "cs_theory_algorithms.backtracking_complexity") {
            REQUIRE(e.relation == "O(n!) permutation search tree explosion");
            checked_preserved_bridge = true;
        }
    }
    REQUIRE(checked_prereq);
    REQUIRE(checked_filled_bridge);
    REQUIRE(checked_preserved_bridge);
}

TEST_CASE("Graph validation catches cycles, self-loops, dangling refs, path traversal, and mismatches", "[graph][validation]") {
    auto expect_error = [](const std::filesystem::path& content_dir, GraphErrorCode expected_code) -> std::string {
        bool threw = false;
        std::string message;
        try {
            [[maybe_unused]] const auto g = ComplexityGraph::load_from_directory(content_dir);
        } catch (const GraphError& ex) {
            threw = true;
            REQUIRE(ex.code() == expected_code);
            message = ex.what();
        }
        REQUIRE(threw);
        return message;
    };

    SECTION("Prerequisite self-loop is rejected as CycleDetected") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["edges"].push_back({
            {"from", "discrete_math.multiplication_rule"},
            {"to", "discrete_math.multiplication_rule"},
            {"kind", "prerequisite"},
            {"relation", "self"},
        });
        write_json_file(tmp.path() / "graph_edges.json", m);
        expect_error(tmp.path(), GraphErrorCode::CycleDetected);
    }

    SECTION("3-node prerequisite cycle is rejected as CycleDetected with cycle path") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["edges"].push_back({
            {"from", "discrete_math.permutations_intro"},
            {"to", "digital_logic.bitwise_basics"},
            {"kind", "prerequisite"},
            {"relation", "step 2"},
        });
        m["edges"].push_back({
            {"from", "digital_logic.bitwise_basics"},
            {"to", "discrete_math.multiplication_rule"},
            {"kind", "prerequisite"},
            {"relation", "closes cycle"},
        });
        write_json_file(tmp.path() / "graph_edges.json", m);
        const std::string msg = expect_error(tmp.path(), GraphErrorCode::CycleDetected);
        REQUIRE(msg.find("cycle") != std::string::npos);
        REQUIRE(msg.find("discrete_math.multiplication_rule") != std::string::npos);
    }

    SECTION("Cycle introduced through a node JSON file's prerequisites is caught") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["nodes"][0]["status"] = "ready";
        m["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
        write_json_file(tmp.path() / "graph_edges.json", m);
        write_json_file(
            tmp.path() / "subjects/discrete_math/nodes/multiplication_rule.json",
            make_valid_node_json(
                "discrete_math.multiplication_rule",
                "Multiplication Rule",
                "discrete_math",
                1,
                {"discrete_math.permutations_intro"}));
        expect_error(tmp.path(), GraphErrorCode::CycleDetected);
    }

    SECTION("Bridge self-loop is rejected as SchemaError") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["edges"].push_back({
            {"from", "discrete_math.permutations_intro"},
            {"to", "discrete_math.permutations_intro"},
            {"kind", "bridge"},
            {"relation", "invalid self bridge"},
        });
        write_json_file(tmp.path() / "graph_edges.json", m);
        expect_error(tmp.path(), GraphErrorCode::SchemaError);
    }

    SECTION("Dangling edge endpoint is rejected") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["edges"].push_back({
            {"from", "discrete_math.permutations_intro"},
            {"to", "discrete_math.nonexistent_node"},
            {"kind", "bridge"},
            {"relation", "broken"},
        });
        write_json_file(tmp.path() / "graph_edges.json", m);
        expect_error(tmp.path(), GraphErrorCode::DanglingReference);
    }

    SECTION("Dangling prerequisite, bridge target, and review_primer linked node inside node JSON are rejected") {
        {
            ScopedTempDir tmp;
            auto m = make_base_manifest();
            m["nodes"][0]["status"] = "ready";
            m["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
            write_json_file(tmp.path() / "graph_edges.json", m);
            write_json_file(
                tmp.path() / "subjects/discrete_math/nodes/multiplication_rule.json",
                make_valid_node_json(
                    "discrete_math.multiplication_rule",
                    "Multiplication Rule",
                    "discrete_math",
                    1,
                    {"discrete_math.missing_prereq"}));
            expect_error(tmp.path(), GraphErrorCode::DanglingReference);
        }
        {
            ScopedTempDir tmp;
            auto m = make_base_manifest();
            m["nodes"][0]["status"] = "ready";
            m["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
            write_json_file(tmp.path() / "graph_edges.json", m);
            write_json_file(
                tmp.path() / "subjects/discrete_math/nodes/multiplication_rule.json",
                make_valid_node_json(
                    "discrete_math.multiplication_rule",
                    "Multiplication Rule",
                    "discrete_math",
                    1,
                    {},
                    nlohmann::json::array({
                        {{"target", "computer_systems.ghost_node"}, {"relation", "broken bridge"}},
                    })));
            expect_error(tmp.path(), GraphErrorCode::DanglingReference);
        }
        {
            ScopedTempDir tmp;
            auto m = make_base_manifest();
            m["nodes"][0]["status"] = "ready";
            m["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
            write_json_file(tmp.path() / "graph_edges.json", m);
            write_json_file(
                tmp.path() / "subjects/discrete_math/nodes/multiplication_rule.json",
                make_valid_node_json(
                    "discrete_math.multiplication_rule",
                    "Multiplication Rule",
                    "discrete_math",
                    1,
                    {},
                    nlohmann::json::array(),
                    nlohmann::json::array({
                        {{"node_id", "digital_logic.ghost_primer"}, {"why_it_matters", "Missing link target."}},
                    })));
            expect_error(tmp.path(), GraphErrorCode::DanglingReference);
        }
    }

    SECTION("Path traversal in manifest file path is rejected") {
        ScopedTempDir tmp;
        auto m = make_base_manifest();
        m["nodes"][0]["status"] = "ready";
        m["nodes"][0]["file"] = "content/../../outside.json";
        write_json_file(tmp.path() / "graph_edges.json", m);
        expect_error(tmp.path(), GraphErrorCode::SchemaError);
    }

    SECTION("Node file tier/subject mismatch and unregistered orphan node file are rejected") {
        {
            ScopedTempDir tmp;
            auto m = make_base_manifest();
            m["nodes"][0]["status"] = "ready";
            m["nodes"][0]["file"] = "content/subjects/discrete_math/nodes/multiplication_rule.json";
            write_json_file(tmp.path() / "graph_edges.json", m);
            write_json_file(
                tmp.path() / "subjects/discrete_math/nodes/multiplication_rule.json",
                make_valid_node_json(
                    "discrete_math.multiplication_rule",
                    "Multiplication Rule",
                    "discrete_math",
                    2)); // mismatches tier 1
            expect_error(tmp.path(), GraphErrorCode::ContentMismatch);
        }
        {
            ScopedTempDir tmp;
            auto m = make_base_manifest();
            write_json_file(tmp.path() / "graph_edges.json", m);
            write_json_file(
                tmp.path() / "subjects/discrete_math/nodes/unregistered.json",
                make_valid_node_json(
                    "discrete_math.unregistered_orphan",
                    "Unregistered Orphan",
                    "discrete_math",
                    1));
            expect_error(tmp.path(), GraphErrorCode::DanglingReference);
        }
    }

    SECTION("Malformed JSON is rejected cleanly as ParseError") {
        ScopedTempDir tmp;
        write_text_file(tmp.path() / "graph_edges.json", "{ malformed json");
        expect_error(tmp.path(), GraphErrorCode::ParseError);
    }
}

TEST_CASE("Tier illumination, bridge-edge status, and due/recommended selection (including nullopt retrievability)", "[graph][metrics]") {
    const ComplexityGraph graph =
        ComplexityGraph::load_from_directory(std::filesystem::path(SILICON_MIND_REPO_CONTENT_DIR));

    SECTION("Tier illumination and bridge status transition cleanly from dim -> partial -> illuminated") {
        ProgressSnapshot dim_snap;
        const auto dim_state = graph.evaluate_map_state(dim_snap);
        REQUIRE(find_tier(dim_state, 1).illumination == Catch::Approx(0.0));
        REQUIRE(find_tier(dim_state, 2).illumination == Catch::Approx(0.0));
        REQUIRE(dim_state.bridge_edges.size() == 2);
        for (const auto& b : dim_state.bridge_edges) {
            REQUIRE(b.status == EdgeStatus::Dim);
            REQUIRE(b.illumination == Catch::Approx(0.0));
            REQUIRE_FALSE(b.both_endpoints_mastered);
        }

        // Master one side of a bridge (permutations_intro = 0.80), leave stack_frames at 0.30 -> partial
        ProgressSnapshot partial_snap;
        partial_snap.node_progress["discrete_math.permutations_intro"] =
            NodeProgressInput{"discrete_math.permutations_intro", 0.80, 4, 4, false, std::nullopt};
        partial_snap.node_progress["computer_systems.stack_frames"] =
            NodeProgressInput{"computer_systems.stack_frames", 0.30, 2, 1, false, std::nullopt};

        const auto partial_state = graph.evaluate_map_state(partial_snap);
        const auto& tier1_partial = find_tier(partial_state, 1);
        REQUIRE(tier1_partial.node_count == 2);
        REQUIRE(tier1_partial.mastered_node_count == 1);
        REQUIRE(tier1_partial.average_mastery == Catch::Approx(0.40));
        REQUIRE(tier1_partial.illumination == Catch::Approx(0.75 * 0.40 + 0.25 * 0.50));

        bool found_partial_bridge = false;
        for (const auto& b : partial_state.bridge_edges) {
            if (b.from == "discrete_math.permutations_intro" && b.to == "computer_systems.stack_frames") {
                REQUIRE(b.status == EdgeStatus::Partial);
                REQUIRE(b.illumination == Catch::Approx(0.55));
                REQUIRE(b.cross_tier);
                REQUIRE(b.cross_subject);
                REQUIRE_FALSE(b.both_endpoints_mastered);
                found_partial_bridge = true;
            }
        }
        REQUIRE(found_partial_bridge);

        // Master both endpoints (>= 0.70) -> bridge becomes illuminated
        partial_snap.node_progress["computer_systems.stack_frames"].mastery = 0.75;
        const auto lit_state = graph.evaluate_map_state(partial_snap);
        bool found_lit_bridge = false;
        for (const auto& b : lit_state.bridge_edges) {
            if (b.from == "discrete_math.permutations_intro" && b.to == "computer_systems.stack_frames") {
                REQUIRE(b.status == EdgeStatus::Illuminated);
                REQUIRE(b.illumination == Catch::Approx(0.775));
                REQUIRE(b.both_endpoints_mastered);
                found_lit_bridge = true;
            }
        }
        REQUIRE(found_lit_bridge);
    }

    SECTION("Due-node sorting ranks fading reviewed cards ahead of nullopt retrievability and orders buckets deterministically") {
        constexpr std::int64_t kNow = 1'765'500'000'000LL;
        ProgressSnapshot snap;
        snap.now_ms = kNow;

        // Node A: reviewed overdue card with low retrievability (0.42) -> should be #1
        snap.cards.push_back(CardScheduleInput{
            "card_a", "discrete_math.permutations_intro", "tpl_a", 2, 5.0, 2.0, 3, 0,
            kNow - 500'000'000LL, kNow - 10'000LL, 0.42});

        // Node B: reviewed overdue card with higher retrievability (0.85) -> should be #2
        snap.cards.push_back(CardScheduleInput{
            "card_b", "digital_logic.bitwise_basics", "tpl_b", 2, 4.0, 5.0, 2, 0,
            kNow - 100'000'000LL, kNow - 50'000LL, 0.85});

        // Node C: unreviewed due card with std::nullopt retrievability, earlier due_at_ms -> should be #3
        snap.cards.push_back(CardScheduleInput{
            "card_c", "computer_systems.stack_frames", "tpl_c", 0, 0.0, 0.0, 0, 0,
            std::nullopt, kNow - 200'000LL, std::nullopt});

        // Node D: unreviewed due card with std::nullopt retrievability, later due_at_ms -> should be #4
        snap.cards.push_back(CardScheduleInput{
            "card_d", "cs_theory_algorithms.backtracking_complexity", "tpl_d", 0, 0.0, 0.0, 0, 0,
            std::nullopt, kNow - 5'000LL, std::nullopt});

        // Node E: in-progress (not due) -> should follow due_review bucket as continue_progress (#5)
        snap.node_progress["discrete_math.multiplication_rule"] =
            NodeProgressInput{"discrete_math.multiplication_rule", 0.45, 2, 1, false, kNow - 1000};

        const auto state = graph.evaluate_map_state(snap);
        REQUIRE(state.due_nodes.size() == 4);
        REQUIRE(state.due_nodes[0].node_id == "discrete_math.permutations_intro");
        REQUIRE(state.due_nodes[0].min_retrievability.has_value());
        REQUIRE(*state.due_nodes[0].min_retrievability == Catch::Approx(0.42));

        REQUIRE(state.due_nodes[1].node_id == "digital_logic.bitwise_basics");
        REQUIRE(state.due_nodes[1].min_retrievability.has_value());
        REQUIRE(*state.due_nodes[1].min_retrievability == Catch::Approx(0.85));

        REQUIRE(state.due_nodes[2].node_id == "computer_systems.stack_frames");
        REQUIRE_FALSE(state.due_nodes[2].min_retrievability.has_value());

        REQUIRE(state.due_nodes[3].node_id == "cs_theory_algorithms.backtracking_complexity");
        REQUIRE_FALSE(state.due_nodes[3].min_retrievability.has_value());

        REQUIRE(state.recommended_nodes.size() == 5);
        REQUIRE(state.recommended_nodes[0].reason == RecommendationReason::DueReview);
        REQUIRE(state.recommended_nodes[4].node_id == "discrete_math.multiplication_rule");
        REQUIRE(state.recommended_nodes[4].reason == RecommendationReason::ContinueProgress);
        REQUIRE(state.next_recommended_node_id == std::optional<std::string>("discrete_math.permutations_intro"));
    }
}

TEST_CASE("Graph & Node JSON-RPC IPC handlers integrate ProfileManager + FSRS-6 cleanly", "[graph][ipc]") {
    ScopedTempDir tmp;
    const auto profiles_dir = tmp.path() / "profiles";

    const ComplexityGraph graph =
        ComplexityGraph::load_from_directory(std::filesystem::path(SILICON_MIND_REPO_CONTENT_DIR));
    ProfileManager manager(profiles_dir);

    IpcRouter router;
    register_profile_handlers(router, manager);
    register_graph_handlers(router, graph, manager);

    REQUIRE(router.has_method("graph.get_map_state"));
    REQUIRE(router.has_method("node.get_detail"));

    // Decision 2 & Safeguard #3: works with no active profile and creates zero files on disk
    {
        const auto map_resp = call_rpc(router, "graph.get_map_state", nlohmann::json::object());
        REQUIRE(map_resp.contains("result"));
        const auto& result = map_resp.at("result");
        REQUIRE(result.at("active_profile_slug").is_null());
        REQUIRE(result.at("access_mode") == "open_nonlinear");
        REQUIRE(result.at("prereq_mastery_threshold").get<double>() == Catch::Approx(0.70));
        REQUIRE(result.at("nodes").size() == 5);
        REQUIRE(result.at("bridge_edges").size() == 2);
        for (const auto& node : result.at("nodes")) {
            REQUIRE(node.at("enterable").get<bool>());
            REQUIRE_FALSE(node.at("locked").get<bool>());
            REQUIRE(node.at("mastery").get<double>() == Catch::Approx(0.0));
        }

        const auto detail_resp = call_rpc(
            router,
            "node.get_detail",
            nlohmann::json{{"node_id", "discrete_math.permutations_intro"}});
        REQUIRE(detail_resp.contains("result"));
        REQUIRE(detail_resp.at("result").at("active_profile_slug").is_null());
        REQUIRE(detail_resp.at("result").at("enterable").get<bool>());
        REQUIRE(detail_resp.at("result").at("review_primer_recommended").get<bool>());
        REQUIRE_FALSE(std::filesystem::exists(profiles_dir));
    }

    // Create & select a profile, seed NodeProgress + FSRS cards (reviewed + unreviewed), and verify IPC state
    const auto create_resp = call_rpc(
        router,
        "profile.create",
        nlohmann::json{{"display_name", "Atlas Learner"}, {"profile_slug", "atlas-learner"}, {"select", true}});
    REQUIRE(create_resp.contains("result"));

    constexpr std::int64_t kMsPerDay = 86'400'000LL;
    constexpr std::int64_t kNow = 1'765'600'000'000LL;

    ProfileStore* store = manager.active_store();
    REQUIRE(store != nullptr);

    // Master prerequisite so permutations_intro clears review_primer_recommended
    store->upsert_node_progress(NodeProgress{
        "discrete_math.multiplication_rule", 0.80, 5, 4, false, kNow - kMsPerDay, kNow - kMsPerDay});
    store->upsert_node_progress(NodeProgress{
        "discrete_math.permutations_intro", 0.72, 3, 3, true, kNow - 3 * kMsPerDay, kNow - 3 * kMsPerDay});
    store->upsert_node_progress(NodeProgress{
        "computer_systems.stack_frames", 0.75, 4, 3, false, kNow - kMsPerDay, kNow - kMsPerDay});

    // Reviewed overdue card -> must compute live FSRS-6 retrievability (Safeguard #1)
    FsrsCardRecord reviewed_card;
    reviewed_card.card_id = "discrete_math.permutations_intro::tpl_perm_overflow_hunt_02";
    reviewed_card.node_id = "discrete_math.permutations_intro";
    reviewed_card.template_id = "tpl_perm_overflow_hunt_02";
    reviewed_card.state = 2;
    reviewed_card.difficulty = 5.1;
    reviewed_card.stability = 2.5;
    reviewed_card.reps = 2;
    reviewed_card.lapses = 0;
    reviewed_card.last_review_at_ms = kNow - 3 * kMsPerDay;
    reviewed_card.due_at_ms = kNow - kMsPerDay / 2;
    reviewed_card.updated_at_ms = kNow - 3 * kMsPerDay;
    store->upsert_fsrs_card(reviewed_card);

    // Unreviewed due card (reps == 0, stability == 0, last_review_at_ms == nullopt) -> retrievability MUST remain null
    FsrsCardRecord new_card;
    new_card.card_id = "computer_systems.stack_frames::tpl_stack_01";
    new_card.node_id = "computer_systems.stack_frames";
    new_card.template_id = "tpl_stack_01";
    new_card.state = 0;
    new_card.difficulty = 0.0;
    new_card.stability = 0.0;
    new_card.reps = 0;
    new_card.lapses = 0;
    new_card.last_review_at_ms = std::nullopt;
    new_card.due_at_ms = kNow - 2 * kMsPerDay;
    new_card.updated_at_ms = kNow - 2 * kMsPerDay;
    store->upsert_fsrs_card(new_card);

    const Fsrs6Scheduler expected_scheduler;
    const double expected_r = expected_scheduler.retrievability(2.5, 3.0);

    const auto map_resp = call_rpc(router, "graph.get_map_state", nlohmann::json{{"now_ms", kNow}});
    REQUIRE(map_resp.contains("result"));
    const auto& map_res = map_resp.at("result");
    REQUIRE(map_res.at("active_profile_slug") == "atlas-learner");
    REQUIRE(map_res.at("summary").at("mastered_nodes") == 3);
    REQUIRE(map_res.at("summary").at("total_due_cards") == 2);
    REQUIRE(map_res.at("summary").at("due_node_count") == 2);

    // Reviewed overdue node sorts ahead of unreviewed nullopt card despite later due_at_ms
    const auto& due_nodes = map_res.at("due_nodes");
    REQUIRE(due_nodes.size() == 2);
    REQUIRE(due_nodes[0].at("node_id") == "discrete_math.permutations_intro");
    REQUIRE(due_nodes[0].at("min_retrievability").get<double>() == Catch::Approx(expected_r).margin(1e-6));
    REQUIRE(due_nodes[1].at("node_id") == "computer_systems.stack_frames");
    REQUIRE(due_nodes[1].at("min_retrievability").is_null());

    // Bridge between permutations_intro (0.72) and stack_frames (0.75) is now illuminated
    bool saw_lit_bridge = false;
    for (const auto& b : map_res.at("bridge_edges")) {
        if (b.at("from") == "discrete_math.permutations_intro" && b.at("to") == "computer_systems.stack_frames") {
            REQUIRE(b.at("status") == "illuminated");
            REQUIRE(b.at("both_endpoints_mastered").get<bool>());
            saw_lit_bridge = true;
        }
    }
    REQUIRE(saw_lit_bridge);

    // node.get_detail reflects cleared review_primer_recommended and live retrievability
    const auto detail_resp = call_rpc(
        router,
        "node.get_detail",
        nlohmann::json{{"node_id", "discrete_math.permutations_intro"}, {"now_ms", kNow}});
    REQUIRE(detail_resp.contains("result"));
    const auto& detail = detail_resp.at("result");
    REQUIRE_FALSE(detail.at("review_primer_recommended").get<bool>());
    REQUIRE(detail.at("missing_prereq_count") == 0);
    REQUIRE(detail.at("min_retrievability").get<double>() == Catch::Approx(expected_r).margin(1e-6));
    REQUIRE(detail.at("prerequisites").size() == 1);
    REQUIRE_FALSE(detail.at("prerequisites")[0].at("below_threshold").get<bool>());

    // Confirmed profile.reset clears illumination and re-triggers review_primer_recommended
    const auto reset_resp = call_rpc(
        router,
        "profile.reset",
        nlohmann::json{{"confirm_token", "RESET"}});
    REQUIRE(reset_resp.contains("result"));

    const auto post_reset_map = call_rpc(router, "graph.get_map_state", nlohmann::json{{"now_ms", kNow}});
    REQUIRE(post_reset_map.at("result").at("summary").at("mastered_nodes") == 0);
    REQUIRE(post_reset_map.at("result").at("summary").at("overall_illumination").get<double>() == Catch::Approx(0.0));
    const auto post_reset_detail = call_rpc(
        router,
        "node.get_detail",
        nlohmann::json{{"node_id", "discrete_math.permutations_intro"}, {"now_ms", kNow}});
    REQUIRE(post_reset_detail.at("result").at("review_primer_recommended").get<bool>());

    // IPC error codes
    const auto not_found = call_rpc(router, "node.get_detail", nlohmann::json{{"node_id", "discrete_math.missing"}});
    REQUIRE(not_found.contains("error"));
    REQUIRE(not_found.at("error").at("code") == silicon_mind::ipc::kNodeNotFound);

    const auto bad_params = call_rpc(router, "node.get_detail", nlohmann::json::object());
    REQUIRE(bad_params.contains("error"));
    REQUIRE(bad_params.at("error").at("code") == silicon_mind::ipc::kInvalidParams);
}
