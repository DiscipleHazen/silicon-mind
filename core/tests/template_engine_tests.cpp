#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "fsrs/fsrs6_scheduler.hpp"
#include "graph/complexity_graph.hpp"
#include "ipc/exercise_handlers.hpp"
#include "ipc/graph_handlers.hpp"
#include "ipc/ipc_router.hpp"
#include "ipc/profile_handlers.hpp"
#include "storage/profile_manager.hpp"
#include "storage/profile_store.hpp"
#include "templates/deterministic_rng.hpp"
#include "templates/expr_eval.hpp"
#include "templates/template_engine.hpp"
#include "templates/template_loader.hpp"
#include "templates/template_types.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

using silicon_mind::graph::ComplexityGraph;
using silicon_mind::ipc::IpcRouter;
using silicon_mind::ipc::register_exercise_handlers;
using silicon_mind::ipc::register_graph_handlers;
using silicon_mind::ipc::register_profile_handlers;
using silicon_mind::storage::ProfileManager;
using silicon_mind::storage::ProfileStore;
using silicon_mind::templates::DeterministicRng;
using silicon_mind::templates::ParamBindings;
using silicon_mind::templates::QuestionMode;
using silicon_mind::templates::TemplateDef;
using silicon_mind::templates::TemplateEngine;
using silicon_mind::templates::TemplateError;
using silicon_mind::templates::TemplateErrorCode;
using silicon_mind::templates::TemplateLoader;
using silicon_mind::templates::evaluate_expression;

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& prefix = "sm_tpl_test_") {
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

nlohmann::json make_minimal_snapshot(const std::string& visualizer = "bit_register_viewer") {
    return nlohmann::json{
        {"visualizer", visualizer},
        {"title", "Register Step {{n}}"},
        {"step_index", 0},
        {"total_steps", 2},
        {"big_o", {{"time", "O(1)"}, {"space", "O(1)"}}},
        {"annotation", "Snapshot hydrated with n = {{n}}."},
    };
}

nlohmann::json make_reveal_snapshot(const std::string& visualizer = "bit_register_viewer") {
    return nlohmann::json{
        {"visualizer", visualizer},
        {"title", "Reveal Step {{n}}"},
        {"step_index", 1},
        {"total_steps", 2},
        {"big_o", {{"time", "O(1)"}, {"space", "O(1)"}}},
        {"annotation", "Revealed hardware trace for n = {{n}}."},
    };
}

nlohmann::json make_template_json(
    const std::string& template_id,
    const std::string& node_id,
    const std::string& mode,
    const nlohmann::json& parameters,
    const std::string& prompt_md,
    const nlohmann::json& payload,
    const std::string& visualizer = "bit_register_viewer") {
    return nlohmann::json{
        {"template_id", template_id},
        {"node_id", node_id},
        {"intersection_tags", nlohmann::json::array({"discrete_math", "computer_systems"})},
        {"mode", mode},
        {"estimated_seconds", 60},
        {"difficulty_base", 4.0},
        {"is_review_warmup_friendly", true},
        {"parameters", parameters},
        {"prompt_markdown", prompt_md},
        {"payload", payload},
        {"systems_lens_binding", {
            {"visualizer", visualizer},
            {"mode", "static_steps"},
            {"initial_snapshot", make_minimal_snapshot(visualizer)},
            {"reveal_steps", nlohmann::json::array({make_reveal_snapshot(visualizer)})},
        }},
        {"hint_ladder", nlohmann::json::array({"Check the value of {{n}} carefully."})},
        {"solution_explanation_md", "Complete solution explanation for n = {{n}}."},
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

std::unordered_set<std::string> node_id_set(const ComplexityGraph& graph) {
    std::unordered_set<std::string> ids;
    for (const auto& n : graph.catalog().nodes) {
        ids.insert(n.id);
    }
    return ids;
}

} // namespace

TEST_CASE("TemplateEngine loads real content/ tpl_perm_overflow_hunt_02 cleanly with determinism and redaction", "[templates][content]") {
    const std::filesystem::path content_dir(SILICON_MIND_REPO_CONTENT_DIR);
    const ComplexityGraph graph = ComplexityGraph::load_from_directory(content_dir);
    const auto valid_nodes = node_id_set(graph);

    const TemplateEngine engine = TemplateEngine::load_from_directory(content_dir, &valid_nodes);
    REQUIRE(engine.template_count() == 6);
    REQUIRE(engine.has_template("tpl_perm_overflow_hunt_02"));
    REQUIRE(engine.has_template("tpl_mult_rule_mcq_01"));
    REQUIRE(engine.has_template("tpl_bitwise_mask_mcq_01"));
    REQUIRE(engine.has_template("tpl_stack_frame_layout_mcq_01"));
    REQUIRE(engine.has_template("tpl_stack_dangling_bug_02"));
    REQUIRE(engine.has_template("tpl_backtrack_stack_mcq_01"));

    // Verify all 6 vertical-slice templates instantiate with strict answer-key redaction
    for (const char* tid : {
             "tpl_perm_overflow_hunt_02",
             "tpl_mult_rule_mcq_01",
             "tpl_bitwise_mask_mcq_01",
             "tpl_stack_frame_layout_mcq_01",
             "tpl_stack_dangling_bug_02",
             "tpl_backtrack_stack_mcq_01"}) {
        const nlohmann::json inst_json(engine.instantiate(tid, 1337ULL));
        REQUIRE_FALSE(inst_json.contains("solution_explanation_md"));
        REQUIRE_FALSE(inst_json.contains("reveal_steps"));
        REQUIRE(inst_json.at("initial_snapshot").is_object());
        REQUIRE_FALSE(inst_json.at("payload").contains("correct_index"));
        REQUIRE_FALSE(inst_json.at("payload").contains("correct_line_index"));
    }

    // Verify memory_stack_grid MCQ grading on computer_systems.stack_frames
    const auto stack_ok = engine.grade(
        "tpl_stack_frame_layout_mcq_01",
        1337ULL,
        nlohmann::json{{"selected_index", 1}});
    REQUIRE(stack_ok.correct);
    REQUIRE(stack_ok.systems_lens_snapshot.has_value());
    REQUIRE(stack_ok.systems_lens_snapshot->at("visualizer") == "memory_stack_grid");
    REQUIRE(stack_ok.systems_lens_snapshot->contains("call_stack_frames"));

    const auto& def = engine.get_template("tpl_perm_overflow_hunt_02");
    REQUIRE(def.node_id == "discrete_math.permutations_intro");
    REQUIRE(def.mode == QuestionMode::BugHunt);

    // Cross-run determinism for identical (template_id, seed)
    const auto inst_a = engine.instantiate("tpl_perm_overflow_hunt_02", 424242ULL);
    const auto inst_b = engine.instantiate("tpl_perm_overflow_hunt_02", 424242ULL);
    const nlohmann::json json_a(inst_a);
    const nlohmann::json json_b(inst_b);
    REQUIRE(json_a == json_b);

    // Parameter range & prompt hydration checks
    const std::int64_t n_val = inst_a.parameters.at("n").get<std::int64_t>();
    const std::int64_t r_val = inst_a.parameters.at("r").get<std::int64_t>();
    REQUIRE(n_val >= 21);
    REQUIRE(n_val <= 25);
    REQUIRE(r_val == 21);
    REQUIRE(inst_a.prompt_markdown.find("{{n}}") == std::string::npos);
    REQUIRE(inst_a.prompt_markdown.find("{{r}}") == std::string::npos);
    REQUIRE(inst_a.prompt_markdown.find(std::to_string(n_val)) != std::string::npos);

    // Strict answer-key redaction check
    REQUIRE(json_a.at("payload").contains("cpp_lines"));
    REQUIRE_FALSE(json_a.at("payload").contains("correct_line_index"));
    REQUIRE_FALSE(json_a.contains("solution_explanation_md"));
    REQUIRE_FALSE(json_a.contains("reveal_steps"));
    REQUIRE(json_a.at("initial_snapshot").is_object());
    REQUIRE(json_a.at("initial_snapshot").at("visualizer") == "bit_register_viewer");

    // Distinct seeds produce distinct valid parameter values across [21, 25]
    std::set<std::int64_t> observed_n;
    for (std::uint64_t s = 1; s <= 40; ++s) {
        const auto inst = engine.instantiate("tpl_perm_overflow_hunt_02", s);
        const std::int64_t n = inst.parameters.at("n").get<std::int64_t>();
        REQUIRE(n >= 21);
        REQUIRE(n <= 25);
        observed_n.insert(n);
    }
    REQUIRE(observed_n.size() >= 4);

    // Deterministic grading on wrong and right lines
    const auto wrong = engine.grade("tpl_perm_overflow_hunt_02", 424242ULL, nlohmann::json{{"selected_line_index", 1}});
    REQUIRE_FALSE(wrong.correct);
    REQUIRE_FALSE(wrong.solution_explanation_md.empty());
    REQUIRE(wrong.reveal_steps.size() == 1);
    REQUIRE(wrong.systems_lens_snapshot.has_value());

    const auto right = engine.grade("tpl_perm_overflow_hunt_02", 424242ULL, nlohmann::json{{"selected_line_index", 3}});
    REQUIRE(right.correct);
    REQUIRE(right.systems_lens_snapshot.has_value());
    REQUIRE(right.systems_lens_snapshot->at("bit_register_viewer").at("registers")[0].at("overflow_flag").get<bool>());
}

TEST_CASE("TemplateLoader rejects malformed JSON, duplicates, path traversal, bad schemas, and dangling node_id", "[templates][validation]") {
    const std::unordered_set<std::string> valid_nodes = {"discrete_math.permutations_intro"};

    auto expect_dir_error = [&](const std::filesystem::path& dir, TemplateErrorCode expected) {
        bool threw = false;
        try {
            [[maybe_unused]] const auto tpls = TemplateLoader::load_from_directory(dir, &valid_nodes);
        } catch (const TemplateError& ex) {
            threw = true;
            REQUIRE(ex.code() == expected);
        }
        REQUIRE(threw);
    };

    SECTION("Malformed JSON throws ParseError") {
        ScopedTempDir tmp;
        write_text_file(tmp.path() / "subjects/discrete_math/templates/tpl_bad.json", "{ broken json");
        expect_dir_error(tmp.path(), TemplateErrorCode::ParseError);
    }

    SECTION("Duplicate template_id throws DuplicateTemplate") {
        ScopedTempDir tmp;
        const auto tpl = make_template_json(
            "tpl_dup_01",
            "discrete_math.permutations_intro",
            "bug_hunt",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 21}, {"max", 25}}}},
            "Find the bug for n = {{n}}.",
            nlohmann::json{{"cpp_lines", nlohmann::json::array({"a", "b"})}, {"correct_line_index", 1}});
        write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_a.json", tpl);
        write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_b.json", tpl);
        expect_dir_error(tmp.path(), TemplateErrorCode::DuplicateTemplate);
    }

    SECTION("Path traversal is rejected via load_relative_file") {
        ScopedTempDir tmp;
        bool threw = false;
        try {
            [[maybe_unused]] const auto def =
                TemplateLoader::load_relative_file(tmp.path(), "../outside.json", &valid_nodes);
        } catch (const TemplateError& ex) {
            threw = true;
            REQUIRE(ex.code() == TemplateErrorCode::SchemaError);
        }
        REQUIRE(threw);
    }

    SECTION("Dangling node_id throws DanglingNodeReference") {
        ScopedTempDir tmp;
        const auto tpl = make_template_json(
            "tpl_dangling_01",
            "discrete_math.nonexistent_node",
            "bug_hunt",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 21}, {"max", 25}}}},
            "Find the bug for n = {{n}}.",
            nlohmann::json{{"cpp_lines", nlohmann::json::array({"a", "b"})}, {"correct_line_index", 1}});
        write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_dangling_01.json", tpl);
        expect_dir_error(tmp.path(), TemplateErrorCode::DanglingNodeReference);
    }

    SECTION("Unknown mode, invalid param range, and unknown top-level key throw SchemaError") {
        {
            ScopedTempDir tmp;
            auto tpl = make_template_json(
                "tpl_bad_mode",
                "discrete_math.permutations_intro",
                "telepathy_quiz",
                nlohmann::json::object(),
                "Prompt text long enough.",
                nlohmann::json::object());
            write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_bad_mode.json", tpl);
            expect_dir_error(tmp.path(), TemplateErrorCode::SchemaError);
        }
        {
            ScopedTempDir tmp;
            auto tpl = make_template_json(
                "tpl_bad_range",
                "discrete_math.permutations_intro",
                "mcq",
                nlohmann::json{{"n", {{"type", "int"}, {"min", 30}, {"max", 20}}}},
                "Prompt text long enough.",
                nlohmann::json::object());
            write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_bad_range.json", tpl);
            expect_dir_error(tmp.path(), TemplateErrorCode::SchemaError);
        }
        {
            ScopedTempDir tmp;
            auto tpl = make_template_json(
                "tpl_extra_key",
                "discrete_math.permutations_intro",
                "mcq",
                nlohmann::json::object(),
                "Prompt text long enough.",
                nlohmann::json::object());
            tpl["rogue_field"] = 123;
            write_json_file(tmp.path() / "subjects/discrete_math/templates/tpl_extra_key.json", tpl);
            expect_dir_error(tmp.path(), TemplateErrorCode::SchemaError);
        }
    }
}

TEST_CASE("Expression evaluator handles large combinatorial values cleanly while guarding overflow", "[templates][expr]") {
    ParamBindings vars;
    vars["n"] = 25;
    vars["r"] = 21;

    // Safeguard #2: large values intentionally used for 64-bit overflow lessons (21!, 25!, perm(25, 21)) succeed cleanly
    REQUIRE(evaluate_expression("fact(20)", vars) == Catch::Approx(2432902008176640000.0).epsilon(1e-12));
    REQUIRE(evaluate_expression("fact(21)", vars) == Catch::Approx(51090942171709440000.0).epsilon(1e-12));
    REQUIRE(evaluate_expression("21!", vars) == Catch::Approx(51090942171709440000.0).epsilon(1e-12));
    REQUIRE(evaluate_expression("fact(n)", vars) == Catch::Approx(1.5511210043330986e25).epsilon(1e-12));
    REQUIRE(evaluate_expression("perm(n, r)", vars) == Catch::Approx(6.463004184721244e23).epsilon(1e-12));
    REQUIRE(evaluate_expression("comb(50, 25)", vars) == Catch::Approx(1.26410606437752e14).epsilon(1e-12));
    REQUIRE(evaluate_expression("2^3^2", vars) == Catch::Approx(512.0));

    // Overflow beyond IEEE-754 double (> 170!), negative factorial, and division by zero fail cleanly
    for (const std::string bad_expr : {"fact(171)", "fact(-1)", "10 / 0", "perm(200, 180)"}) {
        bool threw = false;
        try {
            [[maybe_unused]] const double v = evaluate_expression(bad_expr, vars);
        } catch (const TemplateError& ex) {
            threw = true;
            REQUIRE(ex.code() == TemplateErrorCode::ExpressionError);
        }
        REQUIRE(threw);
    }
}

TEST_CASE("TemplateEngine supports redaction and deterministic grading across all 9 schema modes", "[templates][modes]") {
    ScopedTempDir tmp;
    const auto tpl_dir = tmp.path() / "subjects/discrete_math/templates";

    // 1. mcq
    write_json_file(
        tpl_dir / "tpl_mode_mcq.json",
        make_template_json(
            "tpl_mode_mcq",
            "discrete_math.permutations_intro",
            "mcq",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 4}, {"max", 8}}}},
            "Select the right complexity for n = {{n}}.",
            nlohmann::json{
                {"options", nlohmann::json::array({
                    {{"id", "opt_a"}, {"text", "O(1)"}, {"is_correct", false}, {"feedback", "Loop runs n times."}},
                    {{"id", "opt_b"}, {"text", "O(n) for n={{n}}"}, {"is_correct", true}},
                })},
                {"correct_index", 1},
            }));

    // 2. math_input (with expr parameter & large factorial)
    write_json_file(
        tpl_dir / "tpl_mode_math.json",
        make_template_json(
            "tpl_mode_math",
            "discrete_math.permutations_intro",
            "math_input",
            nlohmann::json{
                {"n", {{"type", "int"}, {"min", 21}, {"max", 23}}},
                {"ans", {{"type", "expr"}, {"formula", "fact(n)"}}},
            },
            "Compute {{n}}! (exact double approximation allowed).",
            nlohmann::json{
                {"input_format", "numeric"},
                {"expected_expr", "fact(n)"},
                {"tolerance", 1e-6},
            }));

    // 3. parsons
    write_json_file(
        tpl_dir / "tpl_mode_parsons.json",
        make_template_json(
            "tpl_mode_parsons",
            "discrete_math.permutations_intro",
            "parsons",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 3}, {"max", 6}}}},
            "Order the C++ lines to sum 1..{{n}}.",
            nlohmann::json{
                {"correct_lines", nlohmann::json::array({
                    "int s = 0;",
                    "for (int i = 1; i <= {{n}}; ++i)",
                    "    s += i;",
                    "return s;",
                })},
            }));

    // 4. memory_trace
    write_json_file(
        tpl_dir / "tpl_mode_memtrace.json",
        make_template_json(
            "tpl_mode_memtrace",
            "discrete_math.permutations_intro",
            "memory_trace",
            nlohmann::json{
                {"n", {{"type", "int"}, {"min", 5}, {"max", 9}}},
                {"doubled", {{"type", "expr"}, {"formula", "n * 2"}}},
            },
            "Trace x and y at line 3 for n = {{n}}.",
            nlohmann::json{
                {"cpp_lines", nlohmann::json::array({"int x = {{n}};", "int y = x * 2;", "return y;"})},
                {"target_line", 2},
                {"expected_values", {{"x", "{{n}}"}, {"y", "{{doubled}}"}}},
            },
            "memory_stack_grid"));

    // 5. bottleneck_match
    write_json_file(
        tpl_dir / "tpl_mode_bottleneck.json",
        make_template_json(
            "tpl_mode_bottleneck",
            "discrete_math.permutations_intro",
            "bottleneck_match",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 64}, {"max", 128}, {"step", 16}}}},
            "Pick the cache-friendly loop for stride {{n}}.",
            nlohmann::json{
                {"metric", "l1_cache_hits"},
                {"variants", nlohmann::json::array({
                    {{"id", "row_major"}, {"label", "Row-Major"}, {"code", "a[i][j]"}},
                    {{"id", "col_major"}, {"label", "Col-Major"}, {"code", "a[j][i]"}},
                })},
                {"correct_variant_id", "row_major"},
            },
            "cpu_pipeline_asm"));

    // 6. param_tune
    write_json_file(
        tpl_dir / "tpl_mode_paramtune.json",
        make_template_json(
            "tpl_mode_paramtune",
            "discrete_math.permutations_intro",
            "param_tune",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 10}, {"max", 20}}}},
            "Tune load_factor <= 0.75 for n = {{n}}.",
            nlohmann::json{
                {"goal_description", "Keep hash load factor in [0.5, 0.75]"},
                {"sliders", nlohmann::json::array({
                    {{"name", "load_factor"}, {"min", 0.1}, {"max", 1.0}, {"step", 0.05}, {"initial", 0.9}},
                })},
                {"target_ranges", {{"load_factor", {{"min", 0.5}, {"max", 0.75}}}}},
            },
            "big_o_plotter"));

    // 7. visual_interact
    write_json_file(
        tpl_dir / "tpl_mode_visual.json",
        make_template_json(
            "tpl_mode_visual",
            "discrete_math.permutations_intro",
            "visual_interact",
            nlohmann::json{{"n", {{"type", "choice"}, {"choices", nlohmann::json::array({5, 6})}}}},
            "Toggle the 4-bit register to represent {{n}}.",
            nlohmann::json{
                {"canvas_type", "bit_toggle"},
                {"initial_state", nlohmann::json::array({0, 0, 0, 0})},
                {"expected_state", nlohmann::json::array({0, 1, 0, 1})},
            }));

    // 8. cpp_code
    write_json_file(
        tpl_dir / "tpl_mode_cpp.json",
        make_template_json(
            "tpl_mode_cpp",
            "discrete_math.permutations_intro",
            "cpp_code",
            nlohmann::json{{"n", {{"type", "int"}, {"min", 1}, {"max", 5}}}},
            "Implement perm for n = {{n}}.",
            nlohmann::json{
                {"starter_code", "uint64_t f(uint64_t n) { return 0; }"},
                {"reference_solution", "uint64_t f(uint64_t n) { return n; }"},
                {"hidden_tests", nlohmann::json::array({1, 2, 3})},
            }));

    const std::unordered_set<std::string> valid_nodes = {"discrete_math.permutations_intro"};
    const TemplateEngine engine = TemplateEngine::load_from_directory(tmp.path(), &valid_nodes);
    REQUIRE(engine.template_count() == 8);

    // mcq: redaction + distractor feedback + correct grade
    {
        const auto inst = engine.instantiate("tpl_mode_mcq", 7ULL);
        REQUIRE_FALSE(inst.payload.contains("correct_index"));
        REQUIRE_FALSE(inst.payload.at("options")[0].contains("is_correct"));
        REQUIRE_FALSE(inst.payload.at("options")[0].contains("feedback"));

        const auto wrong = engine.grade("tpl_mode_mcq", 7ULL, nlohmann::json{{"selected_index", 0}});
        REQUIRE_FALSE(wrong.correct);
        REQUIRE(wrong.feedback == "Loop runs n times.");

        const auto right = engine.grade("tpl_mode_mcq", 7ULL, nlohmann::json{{"selected_option_id", "opt_b"}});
        REQUIRE(right.correct);
    }

    // math_input: redaction + large factorial expression input
    {
        const auto inst = engine.instantiate("tpl_mode_math", 99ULL);
        REQUIRE_FALSE(inst.payload.contains("expected_expr"));
        const std::int64_t n = inst.parameters.at("n").get<std::int64_t>();

        const auto right = engine.grade(
            "tpl_mode_math",
            99ULL,
            nlohmann::json{{"answer", std::to_string(n) + "!"}});
        REQUIRE(right.correct);

        const auto wrong = engine.grade("tpl_mode_math", 99ULL, nlohmann::json{{"answer", 42}});
        REQUIRE_FALSE(wrong.correct);
    }

    // parsons: deterministic scramble + redaction + order grading
    {
        const auto inst1 = engine.instantiate("tpl_mode_parsons", 123ULL);
        const auto inst2 = engine.instantiate("tpl_mode_parsons", 123ULL);
        REQUIRE_FALSE(inst1.payload.contains("correct_lines"));
        REQUIRE(inst1.payload.at("scrambled_lines") == inst2.payload.at("scrambled_lines"));

        const std::int64_t n = inst1.parameters.at("n").get<std::int64_t>();
        const std::vector<std::string> canonical = {
            "int s = 0;",
            "for (int i = 1; i <= " + std::to_string(n) + "; ++i)",
            "    s += i;",
            "return s;",
        };
        const auto& scrambled = inst1.payload.at("scrambled_lines");
        std::vector<int> order;
        for (const auto& line : canonical) {
            for (std::size_t idx = 0; idx < scrambled.size(); ++idx) {
                if (scrambled[idx].get<std::string>() == line) {
                    order.push_back(static_cast<int>(idx));
                    break;
                }
            }
        }
        REQUIRE(engine.grade("tpl_mode_parsons", 123ULL, nlohmann::json{{"order", order}}).correct);
        REQUIRE_FALSE(engine.grade("tpl_mode_parsons", 123ULL, nlohmann::json{{"order", {0, 1, 2, 3}}}).correct);
    }

    // memory_trace
    {
        const auto inst = engine.instantiate("tpl_mode_memtrace", 55ULL);
        REQUIRE_FALSE(inst.payload.contains("expected_values"));
        const std::int64_t n = inst.parameters.at("n").get<std::int64_t>();
        REQUIRE(engine.grade(
            "tpl_mode_memtrace",
            55ULL,
            nlohmann::json{{"values", {{"x", std::to_string(n)}, {"y", std::to_string(n * 2)}}}}).correct);
        REQUIRE_FALSE(engine.grade(
            "tpl_mode_memtrace",
            55ULL,
            nlohmann::json{{"values", {{"x", std::to_string(n)}, {"y", "0"}}}}).correct);
    }

    // bottleneck_match
    {
        const auto inst = engine.instantiate("tpl_mode_bottleneck", 11ULL);
        REQUIRE_FALSE(inst.payload.contains("correct_variant_id"));
        REQUIRE(engine.grade("tpl_mode_bottleneck", 11ULL, nlohmann::json{{"selected_id", "row_major"}}).correct);
        REQUIRE_FALSE(engine.grade("tpl_mode_bottleneck", 11ULL, nlohmann::json{{"selected_index", 1}}).correct);
    }

    // param_tune
    {
        const auto inst = engine.instantiate("tpl_mode_paramtune", 22ULL);
        REQUIRE_FALSE(inst.payload.contains("target_ranges"));
        REQUIRE(engine.grade("tpl_mode_paramtune", 22ULL, nlohmann::json{{"values", {{"load_factor", 0.65}}}}).correct);
        REQUIRE_FALSE(engine.grade("tpl_mode_paramtune", 22ULL, nlohmann::json{{"values", {{"load_factor", 0.90}}}}).correct);
    }

    // visual_interact
    {
        const auto inst = engine.instantiate("tpl_mode_visual", 33ULL);
        REQUIRE_FALSE(inst.payload.contains("expected_state"));
        REQUIRE(engine.grade("tpl_mode_visual", 33ULL, nlohmann::json{{"state", nlohmann::json::array({0, 1, 0, 1})}}).correct);
        REQUIRE_FALSE(engine.grade("tpl_mode_visual", 33ULL, nlohmann::json{{"state", nlohmann::json::array({0, 0, 0, 0})}}).correct);
    }

    // cpp_code: redacts reference_solution/hidden_tests on instantiate and returns SandboxRequired on grade
    {
        const auto inst = engine.instantiate("tpl_mode_cpp", 44ULL);
        REQUIRE(inst.payload.contains("starter_code"));
        REQUIRE_FALSE(inst.payload.contains("reference_solution"));
        REQUIRE_FALSE(inst.payload.contains("hidden_tests"));

        bool threw = false;
        try {
            [[maybe_unused]] const auto res = engine.grade("tpl_mode_cpp", 44ULL, nlohmann::json{{"code", "int main(){}"}});
        } catch (const TemplateError& ex) {
            threw = true;
            REQUIRE(ex.code() == TemplateErrorCode::SandboxRequired);
        }
        REQUIRE(threw);
    }
}

TEST_CASE("Exercise IPC flow: seed validation, forced grade=1 on wrong, atomic SQLite persistence, and live map glow", "[templates][ipc]") {
    ScopedTempDir tmp;
    const auto profiles_dir = tmp.path() / "profiles";
    const std::filesystem::path content_dir(SILICON_MIND_REPO_CONTENT_DIR);

    const ComplexityGraph graph = ComplexityGraph::load_from_directory(content_dir);
    const auto valid_nodes = node_id_set(graph);
    const TemplateEngine engine = TemplateEngine::load_from_directory(content_dir, &valid_nodes);
    ProfileManager manager(profiles_dir);

    IpcRouter router;
    register_profile_handlers(router, manager);
    register_graph_handlers(router, graph, manager);
    register_exercise_handlers(router, engine, graph, manager);

    REQUIRE(router.has_method("exercise.instantiate"));
    REQUIRE(router.has_method("exercise.submit"));

    // Safeguard #3: strict uint64_t seed validation rejects negative numbers, floats (incl. 42.0), booleans, strings
    for (const nlohmann::json bad_seed : {
             nlohmann::json(-1),
             nlohmann::json(42.5),
             nlohmann::json(42.0),
             nlohmann::json(true),
             nlohmann::json("42")}) {
        const auto r1 = call_rpc(
            router,
            "exercise.instantiate",
            nlohmann::json{{"template_id", "tpl_perm_overflow_hunt_02"}, {"seed", bad_seed}});
        REQUIRE(r1.contains("error"));
        REQUIRE(r1.at("error").at("code") == silicon_mind::ipc::kInvalidParams);

        const auto r2 = call_rpc(
            router,
            "exercise.submit",
            nlohmann::json{
                {"template_id", "tpl_perm_overflow_hunt_02"},
                {"seed", bad_seed},
                {"response", {{"selected_line_index", 3}}},
            });
        REQUIRE(r2.contains("error"));
        REQUIRE(r2.at("error").at("code") == silicon_mind::ipc::kInvalidParams);
    }

    // Auto-seed works when omitted and produces a safe positive seed; explicit uint64_t seed works too
    {
        const auto auto_inst = call_rpc(
            router,
            "exercise.instantiate",
            nlohmann::json{{"template_id", "tpl_perm_overflow_hunt_02"}});
        REQUIRE(auto_inst.contains("result"));
        const std::uint64_t generated_seed = auto_inst.at("result").at("seed").get<std::uint64_t>();
        REQUIRE(generated_seed >= 1ULL);
        REQUIRE(generated_seed <= silicon_mind::templates::kMaxJsSafeSeed);
    }

    // exercise.submit requires an active profile
    {
        const auto no_prof = call_rpc(
            router,
            "exercise.submit",
            nlohmann::json{
                {"template_id", "tpl_perm_overflow_hunt_02"},
                {"seed", 42ULL},
                {"response", {{"selected_line_index", 3}}},
            });
        REQUIRE(no_prof.contains("error"));
        REQUIRE(no_prof.at("error").at("code") == silicon_mind::ipc::kNoActiveProfile);
        REQUIRE_FALSE(std::filesystem::exists(profiles_dir));
    }

    // Create (unselected) then explicitly select profile
    const auto created = call_rpc(
        router,
        "profile.create",
        nlohmann::json{
            {"display_name", "Vertical Slice Tester"},
            {"profile_slug", "vs-tester"},
            {"desired_retention", 0.90},
            {"select", false},
        });
    REQUIRE(created.contains("result"));

    const auto selected = call_rpc(
        router,
        "profile.select",
        nlohmann::json{{"profile_slug", "vs-tester"}});
    REQUIRE(selected.contains("result"));

    // Instantiate with an explicit uint64_t seed
    constexpr std::uint64_t kSeed = 1234567890123ULL;
    const auto inst_resp = call_rpc(
        router,
        "exercise.instantiate",
        nlohmann::json{{"template_id", "tpl_perm_overflow_hunt_02"}, {"seed", kSeed}});
    REQUIRE(inst_resp.contains("result"));
    REQUIRE(inst_resp.at("result").at("seed").get<std::uint64_t>() == kSeed);
    REQUIRE_FALSE(inst_resp.at("result").at("payload").contains("correct_line_index"));

    constexpr std::int64_t kMsPerDay = 86'400'000LL;
    constexpr std::int64_t kT0 = 1'765'600'000'000LL;

    // 1. Wrong answer with caller attempting grade=4 -> Safeguard #1 MUST force grade=1 (Again)
    const auto wrong_resp = call_rpc(
        router,
        "exercise.submit",
        nlohmann::json{
            {"template_id", "tpl_perm_overflow_hunt_02"},
            {"seed", kSeed},
            {"response", {{"selected_line_index", 1}}},
            {"grade", 4},
            {"duration_ms", 8500},
            {"now_ms", kT0},
        });
    REQUIRE(wrong_resp.contains("result"));
    const auto& w = wrong_resp.at("result");
    REQUIRE_FALSE(w.at("correct").get<bool>());
    REQUIRE(w.at("grade") == 1);
    REQUIRE(w.at("audio_cue") == "incorrect_thud");
    REQUIRE(w.at("node_progress").at("attempts") == 1);
    REQUIRE(w.at("node_progress").at("correct_attempts") == 0);
    REQUIRE(w.at("node_progress").at("mastery").get<double>() == Catch::Approx(0.0));
    REQUIRE(w.at("fsrs_card").at("reps") == 1);
    const double s_after_again = w.at("fsrs_card").at("stability").get<double>();
    REQUIRE(s_after_again == Catch::Approx(silicon_mind::fsrs::kDefaultWeights[0]).margin(1e-6));

    // 2. Correct answer 1 day later with grade omitted -> Safeguard #1 defaults to grade=3 (Good)
    const auto right1_resp = call_rpc(
        router,
        "exercise.submit",
        nlohmann::json{
            {"template_id", "tpl_perm_overflow_hunt_02"},
            {"seed", kSeed},
            {"response", {{"selected_line_index", 3}}},
            {"duration_ms", 12000},
            {"now_ms", kT0 + kMsPerDay},
        });
    REQUIRE(right1_resp.contains("result"));
    const auto& r1 = right1_resp.at("result");
    REQUIRE(r1.at("correct").get<bool>());
    REQUIRE(r1.at("grade") == 3);
    REQUIRE(r1.at("audio_cue") == "correct_chime");
    REQUIRE(r1.at("node_progress").at("attempts") == 2);
    REQUIRE(r1.at("node_progress").at("correct_attempts") == 1);
    REQUIRE(r1.at("node_progress").at("mastery").get<double>() == Catch::Approx(0.35));
    REQUIRE(r1.at("fsrs_card").at("reps") == 2);
    REQUIRE(r1.at("fsrs_card").at("stability").get<double>() > s_after_again);
    REQUIRE(r1.at("updated_map_glow").at("glow").get<double>() == Catch::Approx(0.35));
    REQUIRE(r1.at("systems_lens_snapshot").is_object());
    REQUIRE(r1.at("reveal_steps").size() == 1);

    // 3. Two more correct answers to cross mastery >= 0.70 -> audio_cue becomes "mastery_chime"
    const auto right2_resp = call_rpc(
        router,
        "exercise.submit",
        nlohmann::json{
            {"template_id", "tpl_perm_overflow_hunt_02"},
            {"seed", kSeed},
            {"response", {{"selected_line_index", 3}}},
            {"grade", 4},
            {"now_ms", kT0 + 2 * kMsPerDay},
        });
    REQUIRE(right2_resp.contains("result"));
    const auto right3_resp = call_rpc(
        router,
        "exercise.submit",
        nlohmann::json{
            {"template_id", "tpl_perm_overflow_hunt_02"},
            {"seed", kSeed},
            {"response", {{"selected_line_index", 3}}},
            {"grade", 4},
            {"now_ms", kT0 + 4 * kMsPerDay},
        });
    REQUIRE(right3_resp.contains("result"));
    REQUIRE(right3_resp.at("result").at("node_progress").at("mastery").get<double>() >= 0.70);
    REQUIRE(right3_resp.at("result").at("audio_cue") == "mastery_chime");

    // 4. Verify live graph.get_map_state reflects updated mastery & glow
    const auto map_resp = call_rpc(
        router,
        "graph.get_map_state",
        nlohmann::json{{"now_ms", kT0 + 4 * kMsPerDay}});
    REQUIRE(map_resp.contains("result"));
    bool found_perm = false;
    for (const auto& node : map_resp.at("result").at("nodes")) {
        if (node.at("id") == "discrete_math.permutations_intro") {
            REQUIRE(node.at("mastery").get<double>() >= 0.70);
            REQUIRE(node.at("glow").get<double>() >= 0.70);
            REQUIRE(node.at("attempts") == 4);
            REQUIRE(node.at("correct_attempts") == 3);
            found_perm = true;
        }
    }
    REQUIRE(found_perm);

    // 5. Reopen SQLite database cleanly from disk and verify atomic persistence across all 3 tables
    {
        const auto db_path = profiles_dir / "vs-tester.sqlite";
        ProfileStore reopened = ProfileStore::open(db_path);

        const auto np = reopened.get_node_progress("discrete_math.permutations_intro");
        REQUIRE(np.has_value());
        REQUIRE(np->attempts == 4);
        REQUIRE(np->correct_attempts == 3);
        REQUIRE(np->mastery >= 0.70);

        const auto card = reopened.get_fsrs_card("discrete_math.permutations_intro::tpl_perm_overflow_hunt_02");
        REQUIRE(card.has_value());
        REQUIRE(card->reps == 4);
        REQUIRE(card->stability > s_after_again);

        const auto logs = reopened.list_review_logs();
        REQUIRE(logs.size() == 4);
        REQUIRE(static_cast<std::uint64_t>(logs[0].seed) == kSeed);
        REQUIRE(logs[0].grade == 1);
        REQUIRE(logs[1].grade == 3);
        REQUIRE(logs[2].grade == 4);
        REQUIRE(logs[3].grade == 4);
    }

    // 6. Unknown template_id returns -32007 (kTemplateNotFound)
    const auto unknown_tpl = call_rpc(
        router,
        "exercise.instantiate",
        nlohmann::json{{"template_id", "tpl_does_not_exist"}});
    REQUIRE(unknown_tpl.contains("error"));
    REQUIRE(unknown_tpl.at("error").at("code") == silicon_mind::ipc::kTemplateNotFound);
}
