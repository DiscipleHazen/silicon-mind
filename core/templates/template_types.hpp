#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace silicon_mind::templates {

inline constexpr std::uint64_t kMaxJsSafeSeed = 9007199254740991ULL; // 2^53 - 1
inline constexpr int kMinEstimatedSeconds = 15;
inline constexpr int kMaxEstimatedSeconds = 900;
inline constexpr double kMinDifficultyBase = 1.0;
inline constexpr double kMaxDifficultyBase = 10.0;

enum class TemplateErrorCode {
    IoError,
    ParseError,
    SchemaError,
    DuplicateTemplate,
    DanglingNodeReference,
    TemplateNotFound,
    ExpressionError,
    InvalidSubmission,
    SandboxRequired,
};

class TemplateError : public std::runtime_error {
public:
    TemplateError(TemplateErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] TemplateErrorCode code() const noexcept { return code_; }

private:
    TemplateErrorCode code_;
};

enum class QuestionMode {
    CppCode,
    MathInput,
    Mcq,
    VisualInteract,
    Parsons,
    MemoryTrace,
    BugHunt,
    BottleneckMatch,
    ParamTune,
};

[[nodiscard]] inline constexpr std::string_view to_string(QuestionMode mode) noexcept {
    switch (mode) {
        case QuestionMode::CppCode:
            return "cpp_code";
        case QuestionMode::MathInput:
            return "math_input";
        case QuestionMode::Mcq:
            return "mcq";
        case QuestionMode::VisualInteract:
            return "visual_interact";
        case QuestionMode::Parsons:
            return "parsons";
        case QuestionMode::MemoryTrace:
            return "memory_trace";
        case QuestionMode::BugHunt:
            return "bug_hunt";
        case QuestionMode::BottleneckMatch:
            return "bottleneck_match";
        case QuestionMode::ParamTune:
            return "param_tune";
    }
    return "mcq";
}

[[nodiscard]] inline std::optional<QuestionMode> question_mode_from_string(std::string_view s) noexcept {
    if (s == "cpp_code") return QuestionMode::CppCode;
    if (s == "math_input") return QuestionMode::MathInput;
    if (s == "mcq") return QuestionMode::Mcq;
    if (s == "visual_interact") return QuestionMode::VisualInteract;
    if (s == "parsons") return QuestionMode::Parsons;
    if (s == "memory_trace") return QuestionMode::MemoryTrace;
    if (s == "bug_hunt") return QuestionMode::BugHunt;
    if (s == "bottleneck_match") return QuestionMode::BottleneckMatch;
    if (s == "param_tune") return QuestionMode::ParamTune;
    return std::nullopt;
}

enum class ParamType {
    Int,
    Float,
    Choice,
    Expr,
};

[[nodiscard]] inline constexpr std::string_view to_string(ParamType type) noexcept {
    switch (type) {
        case ParamType::Int:
            return "int";
        case ParamType::Float:
            return "float";
        case ParamType::Choice:
            return "choice";
        case ParamType::Expr:
            return "expr";
    }
    return "int";
}

[[nodiscard]] inline std::optional<ParamType> param_type_from_string(std::string_view s) noexcept {
    if (s == "int") return ParamType::Int;
    if (s == "float") return ParamType::Float;
    if (s == "choice") return ParamType::Choice;
    if (s == "expr") return ParamType::Expr;
    return std::nullopt;
}

struct ParamSpec {
    ParamType type = ParamType::Int;
    std::optional<double> min_value;
    std::optional<double> max_value;
    std::optional<double> step;
    std::vector<nlohmann::json> choices;
    std::optional<std::string> formula;
};

struct SystemsLensBinding {
    std::string visualizer;
    std::string mode;
    std::optional<nlohmann::json> initial_snapshot;
    std::vector<nlohmann::json> reveal_steps;
    std::vector<std::string> watch_variables;
    bool highlight_overflow = false;
};

struct TemplateDef {
    std::string template_id;
    std::string node_id;
    std::vector<std::string> intersection_tags;
    QuestionMode mode = QuestionMode::Mcq;
    int estimated_seconds = 60;
    double difficulty_base = 5.0;
    bool is_review_warmup_friendly = false;
    std::map<std::string, ParamSpec> parameters; // ordered map for deterministic iteration
    std::string prompt_markdown;
    nlohmann::json payload;
    SystemsLensBinding systems_lens_binding;
    std::vector<std::string> hint_ladder;
    std::string solution_explanation_md;
    std::optional<std::string> file_rel_path;
};

// Concrete sampled/evaluated parameter bindings for a given (template_id, seed)
using ParamBindings = std::map<std::string, nlohmann::json>;

// Redacted exercise instance returned by exercise.instantiate (ZERO answer keys or solutions)
struct InstantiatedExercise {
    std::string template_id;
    std::string node_id;
    std::uint64_t seed = 0;
    QuestionMode mode = QuestionMode::Mcq;
    std::vector<std::string> intersection_tags;
    int estimated_seconds = 60;
    double difficulty_base = 5.0;
    bool is_review_warmup_friendly = false;
    ParamBindings parameters;
    std::string prompt_markdown;
    nlohmann::json payload; // strictly redacted per mode
    std::vector<std::string> hint_ladder;
    std::string visualizer;
    std::string lens_mode;
    std::vector<std::string> watch_variables;
    bool highlight_overflow = false;
    std::optional<nlohmann::json> initial_snapshot;
};

// Deterministic grading output returned by TemplateEngine::grade
struct GradeResult {
    std::string template_id;
    std::string node_id;
    std::uint64_t seed = 0;
    QuestionMode mode = QuestionMode::Mcq;
    bool correct = false;
    std::string feedback;
    std::string solution_explanation_md;
    nlohmann::json details = nlohmann::json::object();
    std::optional<nlohmann::json> initial_snapshot;
    std::vector<nlohmann::json> reveal_steps;
    std::optional<nlohmann::json> systems_lens_snapshot;
};

// ---------------------------------------------------------------------------
// JSON Serialization (nlohmann::json ADL)
// ---------------------------------------------------------------------------

inline void to_json(nlohmann::json& j, const InstantiatedExercise& e) {
    nlohmann::json params_obj = nlohmann::json::object();
    for (const auto& [k, v] : e.parameters) {
        params_obj[k] = v;
    }
    j = nlohmann::json{
        {"template_id", e.template_id},
        {"node_id", e.node_id},
        {"seed", e.seed},
        {"mode", std::string(to_string(e.mode))},
        {"intersection_tags", e.intersection_tags},
        {"estimated_seconds", e.estimated_seconds},
        {"difficulty_base", e.difficulty_base},
        {"is_review_warmup_friendly", e.is_review_warmup_friendly},
        {"parameters", std::move(params_obj)},
        {"prompt_markdown", e.prompt_markdown},
        {"payload", e.payload},
        {"hint_ladder", e.hint_ladder},
        {"systems_lens", {
            {"visualizer", e.visualizer},
            {"mode", e.lens_mode},
            {"watch_variables", e.watch_variables},
            {"highlight_overflow", e.highlight_overflow},
            {"initial_snapshot", e.initial_snapshot.has_value()
                ? *e.initial_snapshot
                : nlohmann::json(nullptr)},
        }},
        {"initial_snapshot", e.initial_snapshot.has_value()
            ? *e.initial_snapshot
            : nlohmann::json(nullptr)},
    };
}

inline void to_json(nlohmann::json& j, const GradeResult& g) {
    j = nlohmann::json{
        {"template_id", g.template_id},
        {"node_id", g.node_id},
        {"seed", g.seed},
        {"mode", std::string(to_string(g.mode))},
        {"correct", g.correct},
        {"feedback", g.feedback},
        {"solution_explanation_md", g.solution_explanation_md},
        {"details", g.details},
        {"initial_snapshot", g.initial_snapshot.has_value()
            ? *g.initial_snapshot
            : nlohmann::json(nullptr)},
        {"reveal_steps", g.reveal_steps},
        {"systems_lens_snapshot", g.systems_lens_snapshot.has_value()
            ? *g.systems_lens_snapshot
            : nlohmann::json(nullptr)},
    };
}

} // namespace silicon_mind::templates
