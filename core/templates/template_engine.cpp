#include "templates/template_engine.hpp"
#include "templates/deterministic_rng.hpp"
#include "templates/expr_eval.hpp"
#include "templates/template_loader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace silicon_mind::templates {

namespace {

constexpr double kDefaultNumericTolerance = 1e-6;
constexpr double kRelativeNumericTolerance = 1e-9;

std::string trim_copy(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start])) != 0) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1])) != 0) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

bool numbers_match(double actual, double expected, double abs_tol) {
    if (!std::isfinite(actual) || !std::isfinite(expected)) {
        return false;
    }
    const double eff_tol = std::max(abs_tol, kRelativeNumericTolerance * std::fabs(expected));
    return std::fabs(actual - expected) <= eff_tol;
}

double resolve_expected_number(
    const nlohmann::json& value,
    const ParamBindings& bindings,
    std::string_view context) {
    if (value.is_number() && !value.is_boolean()) {
        const double d = value.get<double>();
        if (!std::isfinite(d)) {
            throw TemplateError(TemplateErrorCode::SchemaError, std::string(context) + ": non-finite number");
        }
        return d;
    }
    if (value.is_string()) {
        return evaluate_expression(value.get<std::string>(), bindings);
    }
    throw TemplateError(
        TemplateErrorCode::SchemaError,
        std::string(context) + ": expected numeric or expression value");
}

int resolve_expected_int(
    const nlohmann::json& value,
    const ParamBindings& bindings,
    std::string_view context) {
    if (value.is_number_integer() && !value.is_boolean()) {
        return value.get<int>();
    }
    const double d = resolve_expected_number(value, bindings, context);
    return static_cast<int>(std::llround(d));
}

ParamBindings sample_parameters(const TemplateDef& def, DeterministicRng& rng) {
    ParamBindings bindings;

    // Pass 1: Sample all non-expr parameters in deterministic lexicographical key order (std::map).
    std::vector<std::string> expr_keys;
    for (const auto& [name, spec] : def.parameters) {
        switch (spec.type) {
            case ParamType::Int: {
                const std::int64_t min_v = static_cast<std::int64_t>(std::llround(*spec.min_value));
                const std::int64_t max_v = static_cast<std::int64_t>(std::llround(*spec.max_value));
                const std::int64_t step_v = spec.step.has_value()
                    ? static_cast<std::int64_t>(std::llround(*spec.step))
                    : 1LL;
                bindings.emplace(name, nlohmann::json(rng.next_int_range(min_v, max_v, step_v)));
                break;
            }
            case ParamType::Float: {
                bindings.emplace(
                    name,
                    nlohmann::json(rng.next_float_range(*spec.min_value, *spec.max_value, spec.step)));
                break;
            }
            case ParamType::Choice: {
                const std::size_t pick = static_cast<std::size_t>(
                    rng.next_u64_below(static_cast<std::uint64_t>(spec.choices.size())));
                bindings.emplace(name, spec.choices[pick]);
                break;
            }
            case ParamType::Expr: {
                expr_keys.push_back(name);
                break;
            }
        }
    }

    // Pass 2: Iteratively resolve expr parameters so exprs may reference earlier/other exprs.
    std::size_t remaining = expr_keys.size();
    std::vector<bool> resolved(expr_keys.size(), false);
    std::string last_error;

    while (remaining > 0) {
        bool progressed = false;
        for (std::size_t i = 0; i < expr_keys.size(); ++i) {
            if (resolved[i]) {
                continue;
            }
            const std::string& name = expr_keys[i];
            const std::string& formula = *def.parameters.at(name).formula;
            try {
                const double val = evaluate_expression(formula, bindings);
                if (std::fabs(val) < 9.007199254740992e15 && std::floor(val) == val) {
                    bindings.emplace(name, nlohmann::json(static_cast<std::int64_t>(std::llround(val))));
                } else {
                    bindings.emplace(name, nlohmann::json(val));
                }
                resolved[i] = true;
                --remaining;
                progressed = true;
            } catch (const TemplateError& ex) {
                last_error = "parameter '" + name + "': " + ex.what();
            }
        }
        if (!progressed) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Failed to resolve expr parameter(s) (missing dependency or cycle): " + last_error);
        }
    }

    return bindings;
}

// Strict per-mode allow-listed redaction so ground-truth fields can NEVER leak on instantiate.
nlohmann::json build_redacted_payload(
    QuestionMode mode,
    const nlohmann::json& hydrated_payload,
    DeterministicRng& rng,
    std::vector<std::string>& out_parsons_scrambled) {
    nlohmann::json out = nlohmann::json::object();

    auto copy_if_present = [&](const char* key) {
        if (hydrated_payload.contains(key)) {
            out[key] = hydrated_payload.at(key);
        }
    };

    switch (mode) {
        case QuestionMode::BugHunt: {
            copy_if_present("cpp_lines");
            copy_if_present("language");
            copy_if_present("selectable_lines");
            break;
        }
        case QuestionMode::Mcq: {
            copy_if_present("question_type");
            if (hydrated_payload.contains("options") && hydrated_payload.at("options").is_array()) {
                nlohmann::json clean_opts = nlohmann::json::array();
                for (const auto& opt : hydrated_payload.at("options")) {
                    if (opt.is_string()) {
                        clean_opts.push_back(opt);
                    } else if (opt.is_object()) {
                        nlohmann::json clean = nlohmann::json::object();
                        if (opt.contains("id")) clean["id"] = opt.at("id");
                        if (opt.contains("label")) clean["label"] = opt.at("label");
                        if (opt.contains("text")) clean["text"] = opt.at("text");
                        if (opt.contains("code")) clean["code"] = opt.at("code");
                        clean_opts.push_back(std::move(clean));
                    }
                }
                out["options"] = std::move(clean_opts);
            }
            break;
        }
        case QuestionMode::MathInput: {
            copy_if_present("input_format");
            copy_if_present("units");
            copy_if_present("placeholder");
            copy_if_present("variables");
            break;
        }
        case QuestionMode::Parsons: {
            copy_if_present("language");
            std::vector<std::string> lines;
            if (hydrated_payload.contains("scrambled_lines") && hydrated_payload.at("scrambled_lines").is_array()) {
                for (const auto& l : hydrated_payload.at("scrambled_lines")) {
                    if (l.is_string()) {
                        lines.push_back(l.get<std::string>());
                    }
                }
            } else if (hydrated_payload.contains("correct_lines") && hydrated_payload.at("correct_lines").is_array()) {
                for (const auto& l : hydrated_payload.at("correct_lines")) {
                    if (l.is_string()) {
                        lines.push_back(l.get<std::string>());
                    }
                }
                std::vector<std::string> original = lines;
                rng.shuffle(lines);
                // Ensure deterministic scramble differs from original when > 1 unique line exists
                if (lines.size() > 1 && lines == original) {
                    std::rotate(lines.begin(), lines.begin() + 1, lines.end());
                }
            }
            out_parsons_scrambled = lines;
            out["scrambled_lines"] = lines;
            break;
        }
        case QuestionMode::MemoryTrace: {
            copy_if_present("cpp_lines");
            copy_if_present("language");
            copy_if_present("target_line");
            if (hydrated_payload.contains("prompts") && hydrated_payload.at("prompts").is_array()) {
                nlohmann::json clean_prompts = nlohmann::json::array();
                for (const auto& p : hydrated_payload.at("prompts")) {
                    if (p.is_object()) {
                        nlohmann::json item = nlohmann::json::object();
                        if (p.contains("name")) item["name"] = p.at("name");
                        if (p.contains("label")) item["label"] = p.at("label");
                        if (p.contains("type")) item["type"] = p.at("type");
                        clean_prompts.push_back(std::move(item));
                    } else if (p.is_string()) {
                        clean_prompts.push_back(p);
                    }
                }
                out["prompts"] = std::move(clean_prompts);
            } else if (hydrated_payload.contains("expected_values") && hydrated_payload.at("expected_values").is_object()) {
                // Expose only the variable names to trace, never their expected values
                nlohmann::json keys = nlohmann::json::array();
                for (const auto& [k, _] : hydrated_payload.at("expected_values").items()) {
                    keys.push_back(k);
                }
                out["trace_variables"] = std::move(keys);
            }
            break;
        }
        case QuestionMode::BottleneckMatch: {
            copy_if_present("metric");
            if (hydrated_payload.contains("variants") && hydrated_payload.at("variants").is_array()) {
                nlohmann::json clean_variants = nlohmann::json::array();
                for (const auto& v : hydrated_payload.at("variants")) {
                    if (v.is_object()) {
                        nlohmann::json item = nlohmann::json::object();
                        if (v.contains("id")) item["id"] = v.at("id");
                        if (v.contains("label")) item["label"] = v.at("label");
                        if (v.contains("code")) item["code"] = v.at("code");
                        if (v.contains("description")) item["description"] = v.at("description");
                        clean_variants.push_back(std::move(item));
                    }
                }
                out["variants"] = std::move(clean_variants);
            }
            break;
        }
        case QuestionMode::ParamTune: {
            copy_if_present("goal_description");
            if (hydrated_payload.contains("sliders") && hydrated_payload.at("sliders").is_array()) {
                nlohmann::json clean_sliders = nlohmann::json::array();
                for (const auto& s : hydrated_payload.at("sliders")) {
                    if (s.is_object()) {
                        nlohmann::json item = nlohmann::json::object();
                        if (s.contains("name")) item["name"] = s.at("name");
                        if (s.contains("label")) item["label"] = s.at("label");
                        if (s.contains("min")) item["min"] = s.at("min");
                        if (s.contains("max")) item["max"] = s.at("max");
                        if (s.contains("step")) item["step"] = s.at("step");
                        if (s.contains("initial")) item["initial"] = s.at("initial");
                        if (s.contains("units")) item["units"] = s.at("units");
                        clean_sliders.push_back(std::move(item));
                    }
                }
                out["sliders"] = std::move(clean_sliders);
            }
            break;
        }
        case QuestionMode::VisualInteract: {
            copy_if_present("canvas_type");
            copy_if_present("initial_state");
            copy_if_present("interactive_controls");
            copy_if_present("instructions");
            break;
        }
        case QuestionMode::CppCode: {
            copy_if_present("starter_code");
            copy_if_present("function_signature");
            copy_if_present("visible_tests");
            copy_if_present("language");
            break;
        }
    }

    return out;
}

} // namespace

TemplateEngine::TemplateEngine(std::vector<TemplateDef> templates)
    : templates_(std::move(templates)) {
    for (std::size_t i = 0; i < templates_.size(); ++i) {
        const auto& tpl = templates_[i];
        if (!index_by_id_.emplace(tpl.template_id, i).second) {
            throw TemplateError(
                TemplateErrorCode::DuplicateTemplate,
                "Duplicate template_id in TemplateEngine: '" + tpl.template_id + "'");
        }
        indices_by_node_[tpl.node_id].push_back(i);
    }
}

TemplateEngine TemplateEngine::from_templates(std::vector<TemplateDef> templates) {
    return TemplateEngine(std::move(templates));
}

TemplateEngine TemplateEngine::load_from_directory(
    const std::filesystem::path& content_dir,
    const std::unordered_set<std::string>* valid_node_ids) {
    return TemplateEngine(TemplateLoader::load_from_directory(content_dir, valid_node_ids));
}

bool TemplateEngine::has_template(std::string_view template_id) const {
    return index_by_id_.find(std::string(template_id)) != index_by_id_.end();
}

const TemplateDef& TemplateEngine::get_template(std::string_view template_id) const {
    const auto it = index_by_id_.find(std::string(template_id));
    if (it == index_by_id_.end()) {
        throw TemplateError(
            TemplateErrorCode::TemplateNotFound,
            "Template not found: '" + std::string(template_id) + "'");
    }
    return templates_[it->second];
}

std::vector<std::string> TemplateEngine::template_ids_for_node(std::string_view node_id) const {
    std::vector<std::string> ids;
    const auto it = indices_by_node_.find(std::string(node_id));
    if (it != indices_by_node_.end()) {
        ids.reserve(it->second.size());
        for (const std::size_t idx : it->second) {
            ids.push_back(templates_[idx].template_id);
        }
    }
    return ids;
}

TemplateEngine::ResolvedInstance TemplateEngine::resolve_instance(
    const TemplateDef& def,
    std::uint64_t seed) const {
    DeterministicRng rng = DeterministicRng::for_template(def.template_id, seed);

    ResolvedInstance inst;
    inst.parameters = sample_parameters(def, rng);
    inst.hydrated_payload = hydrate_json(def.payload, inst.parameters);
    inst.redacted_payload = build_redacted_payload(
        def.mode,
        inst.hydrated_payload,
        rng,
        inst.parsons_scrambled_lines);
    inst.prompt_markdown = hydrate_string(def.prompt_markdown, inst.parameters);

    inst.hint_ladder.reserve(def.hint_ladder.size());
    for (const auto& hint : def.hint_ladder) {
        inst.hint_ladder.push_back(hydrate_string(hint, inst.parameters));
    }

    inst.solution_explanation_md = hydrate_string(def.solution_explanation_md, inst.parameters);

    if (def.systems_lens_binding.initial_snapshot.has_value()) {
        inst.initial_snapshot = hydrate_json(*def.systems_lens_binding.initial_snapshot, inst.parameters);
    }

    inst.reveal_steps.reserve(def.systems_lens_binding.reveal_steps.size());
    for (const auto& step : def.systems_lens_binding.reveal_steps) {
        inst.reveal_steps.push_back(hydrate_json(step, inst.parameters));
    }

    return inst;
}

InstantiatedExercise TemplateEngine::instantiate(
    std::string_view template_id,
    std::uint64_t seed) const {
    const TemplateDef& def = get_template(template_id);
    ResolvedInstance resolved = resolve_instance(def, seed);

    InstantiatedExercise ex;
    ex.template_id = def.template_id;
    ex.node_id = def.node_id;
    ex.seed = seed;
    ex.mode = def.mode;
    ex.intersection_tags = def.intersection_tags;
    ex.estimated_seconds = def.estimated_seconds;
    ex.difficulty_base = def.difficulty_base;
    ex.is_review_warmup_friendly = def.is_review_warmup_friendly;
    ex.parameters = std::move(resolved.parameters);
    ex.prompt_markdown = std::move(resolved.prompt_markdown);
    ex.payload = std::move(resolved.redacted_payload);
    ex.hint_ladder = std::move(resolved.hint_ladder);
    ex.visualizer = def.systems_lens_binding.visualizer;
    ex.lens_mode = def.systems_lens_binding.mode;
    ex.watch_variables = def.systems_lens_binding.watch_variables;
    ex.highlight_overflow = def.systems_lens_binding.highlight_overflow;
    ex.initial_snapshot = std::move(resolved.initial_snapshot);
    return ex;
}

GradeResult TemplateEngine::grade(
    std::string_view template_id,
    std::uint64_t seed,
    const nlohmann::json& response) const {
    const TemplateDef& def = get_template(template_id);

    if (def.mode == QuestionMode::CppCode) {
        throw TemplateError(
            TemplateErrorCode::SandboxRequired,
            "Template '" + def.template_id +
                "' uses mode 'cpp_code', which requires the isolated C++20 sandbox (not yet enabled in Phase 1 Step 1.5)");
    }

    if (!response.is_object()) {
        throw TemplateError(
            TemplateErrorCode::InvalidSubmission,
            "Submission 'response' must be a JSON object");
    }

    ResolvedInstance inst = resolve_instance(def, seed);
    const nlohmann::json& payload = inst.hydrated_payload;

    GradeResult result;
    result.template_id = def.template_id;
    result.node_id = def.node_id;
    result.seed = seed;
    result.mode = def.mode;
    result.solution_explanation_md = inst.solution_explanation_md;
    result.initial_snapshot = inst.initial_snapshot;
    result.reveal_steps = inst.reveal_steps;
    if (!inst.reveal_steps.empty()) {
        result.systems_lens_snapshot = inst.reveal_steps.back();
    } else {
        result.systems_lens_snapshot = inst.initial_snapshot;
    }

    switch (def.mode) {
        case QuestionMode::BugHunt: {
            int selected = -1;
            if (response.contains("selected_line_index") &&
                response.at("selected_line_index").is_number_integer() &&
                !response.at("selected_line_index").is_boolean()) {
                selected = response.at("selected_line_index").get<int>();
            } else if (response.contains("line_index") &&
                       response.at("line_index").is_number_integer() &&
                       !response.at("line_index").is_boolean()) {
                selected = response.at("line_index").get<int>();
            } else {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "bug_hunt response requires integer 'selected_line_index' (or 'line_index')");
            }

            std::vector<int> expected_lines;
            if (payload.contains("correct_line_index")) {
                expected_lines.push_back(resolve_expected_int(
                    payload.at("correct_line_index"),
                    inst.parameters,
                    "bug_hunt.correct_line_index"));
            } else if (payload.contains("correct_lines") && payload.at("correct_lines").is_array()) {
                for (const auto& item : payload.at("correct_lines")) {
                    expected_lines.push_back(resolve_expected_int(item, inst.parameters, "bug_hunt.correct_lines"));
                }
            } else {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "bug_hunt template payload must define 'correct_line_index' or 'correct_lines'");
            }

            result.correct =
                std::find(expected_lines.begin(), expected_lines.end(), selected) != expected_lines.end();
            result.details = nlohmann::json{
                {"selected_line_index", selected},
                {"expected_line_indices", expected_lines},
            };
            result.feedback = result.correct
                ? "Correct! You pinpointed the exact faulty C++ line."
                : "Not quite—line " + std::to_string(selected + 1) +
                      " is not the root fault. Inspect the highlighted Systems Lens step.";
            break;
        }

        case QuestionMode::Mcq: {
            std::optional<int> selected_idx;
            std::optional<std::string> selected_id;
            if (response.contains("selected_index") &&
                response.at("selected_index").is_number_integer() &&
                !response.at("selected_index").is_boolean()) {
                selected_idx = response.at("selected_index").get<int>();
            }
            if (response.contains("selected_option_id") && response.at("selected_option_id").is_string()) {
                selected_id = response.at("selected_option_id").get<std::string>();
            }
            if (!selected_idx.has_value() && !selected_id.has_value()) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "mcq response requires 'selected_index' (int) or 'selected_option_id' (string)");
            }

            if (payload.contains("correct_index")) {
                const int expected_idx = resolve_expected_int(
                    payload.at("correct_index"),
                    inst.parameters,
                    "mcq.correct_index");
                if (!selected_idx.has_value() && selected_id.has_value() &&
                    payload.contains("options") && payload.at("options").is_array()) {
                    const auto& opts = payload.at("options");
                    for (std::size_t i = 0; i < opts.size(); ++i) {
                        if (opts[i].is_object() && opts[i].contains("id") &&
                            opts[i].at("id").is_string() &&
                            opts[i].at("id").get<std::string>() == *selected_id) {
                            selected_idx = static_cast<int>(i);
                            break;
                        }
                    }
                }
                result.correct = selected_idx.has_value() && (*selected_idx == expected_idx);
                result.details = nlohmann::json{
                    {"selected_index", selected_idx.has_value() ? nlohmann::json(*selected_idx) : nlohmann::json(nullptr)},
                    {"correct_index", expected_idx},
                };
            } else if (payload.contains("correct_option_id") && payload.at("correct_option_id").is_string()) {
                const std::string expected_id = payload.at("correct_option_id").get<std::string>();
                if (!selected_id.has_value() && selected_idx.has_value() &&
                    payload.contains("options") && payload.at("options").is_array()) {
                    const auto& opts = payload.at("options");
                    if (*selected_idx >= 0 && static_cast<std::size_t>(*selected_idx) < opts.size() &&
                        opts[static_cast<std::size_t>(*selected_idx)].is_object() &&
                        opts[static_cast<std::size_t>(*selected_idx)].contains("id")) {
                        selected_id = opts[static_cast<std::size_t>(*selected_idx)].at("id").get<std::string>();
                    }
                }
                result.correct = selected_id.has_value() && (*selected_id == expected_id);
                result.details = nlohmann::json{
                    {"selected_option_id", selected_id.has_value() ? nlohmann::json(*selected_id) : nlohmann::json(nullptr)},
                    {"correct_option_id", expected_id},
                };
            } else {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "mcq template payload must define 'correct_index' or 'correct_option_id'");
            }

            // Optional distractor-specific feedback
            if (!result.correct && payload.contains("options") && payload.at("options").is_array() &&
                selected_idx.has_value() && *selected_idx >= 0 &&
                static_cast<std::size_t>(*selected_idx) < payload.at("options").size()) {
                const auto& chosen = payload.at("options")[static_cast<std::size_t>(*selected_idx)];
                if (chosen.is_object() && chosen.contains("feedback") && chosen.at("feedback").is_string()) {
                    result.feedback = chosen.at("feedback").get<std::string>();
                }
            }
            if (result.feedback.empty()) {
                result.feedback = result.correct
                    ? "Correct choice!"
                    : "Incorrect selection—review the explanation and hardware trace.";
            }
            break;
        }

        case QuestionMode::MathInput: {
            if (!response.contains("answer")) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "math_input response requires 'answer'");
            }
            const auto& ans = response.at("answer");
            const double tolerance =
                (payload.contains("tolerance") && payload.at("tolerance").is_number())
                    ? std::max(0.0, payload.at("tolerance").get<double>())
                    : kDefaultNumericTolerance;

            const bool has_expr = payload.contains("expected_expr") && payload.at("expected_expr").is_string();
            const bool has_numeric_expected =
                has_expr || (payload.contains("expected_answer") && payload.at("expected_answer").is_number());

            if (has_numeric_expected) {
                const double expected = has_expr
                    ? evaluate_expression(payload.at("expected_expr").get<std::string>(), inst.parameters)
                    : payload.at("expected_answer").get<double>();

                std::optional<double> actual;
                if (ans.is_number() && !ans.is_boolean()) {
                    actual = ans.get<double>();
                } else if (ans.is_string()) {
                    try {
                        actual = evaluate_expression(ans.get<std::string>(), ParamBindings{});
                    } catch (const TemplateError&) {
                        actual = std::nullopt;
                    }
                } else {
                    throw TemplateError(
                        TemplateErrorCode::InvalidSubmission,
                        "math_input 'answer' must be a number or numeric expression string");
                }

                result.correct = actual.has_value() && numbers_match(*actual, expected, tolerance);
                result.details = nlohmann::json{
                    {"submitted", ans},
                    {"evaluated_submitted", actual.has_value() ? nlohmann::json(*actual) : nlohmann::json(nullptr)},
                    {"expected", expected},
                    {"tolerance", tolerance},
                };
            } else if (payload.contains("expected_answer") && payload.at("expected_answer").is_string()) {
                if (!ans.is_string()) {
                    throw TemplateError(
                        TemplateErrorCode::InvalidSubmission,
                        "math_input symbolic 'answer' must be a string");
                }
                const std::string expected_str = trim_copy(payload.at("expected_answer").get<std::string>());
                const std::string actual_str = trim_copy(ans.get<std::string>());
                result.correct = (actual_str == expected_str);
                result.details = nlohmann::json{
                    {"submitted", actual_str},
                    {"expected", expected_str},
                };
            } else {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "math_input template payload must define 'expected_expr' or 'expected_answer'");
            }

            result.feedback = result.correct
                ? "Correct value!"
                : "Value does not match the expected result—check the formula derivation.";
            break;
        }

        case QuestionMode::Parsons: {
            std::vector<std::string> expected_lines;
            if (payload.contains("correct_lines") && payload.at("correct_lines").is_array()) {
                for (const auto& l : payload.at("correct_lines")) {
                    if (l.is_string()) {
                        expected_lines.push_back(l.get<std::string>());
                    }
                }
            } else if (payload.contains("correct_order") && payload.at("correct_order").is_array()) {
                for (const auto& idx_val : payload.at("correct_order")) {
                    const int idx = resolve_expected_int(idx_val, inst.parameters, "parsons.correct_order");
                    if (idx < 0 || static_cast<std::size_t>(idx) >= inst.parsons_scrambled_lines.size()) {
                        throw TemplateError(
                            TemplateErrorCode::SchemaError,
                            "parsons correct_order index out of bounds");
                    }
                    expected_lines.push_back(inst.parsons_scrambled_lines[static_cast<std::size_t>(idx)]);
                }
            } else {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "parsons template payload must define 'correct_lines' or 'correct_order'");
            }

            std::vector<std::string> submitted_lines;
            if (response.contains("lines") && response.at("lines").is_array()) {
                for (const auto& l : response.at("lines")) {
                    if (!l.is_string()) {
                        throw TemplateError(
                            TemplateErrorCode::InvalidSubmission,
                            "parsons response 'lines' items must be strings");
                    }
                    submitted_lines.push_back(l.get<std::string>());
                }
            } else if (response.contains("order") && response.at("order").is_array()) {
                for (const auto& idx_val : response.at("order")) {
                    if (idx_val.is_boolean() || !idx_val.is_number_integer()) {
                        throw TemplateError(
                            TemplateErrorCode::InvalidSubmission,
                            "parsons response 'order' items must be integer indices");
                    }
                    const int idx = idx_val.get<int>();
                    if (idx < 0 || static_cast<std::size_t>(idx) >= inst.parsons_scrambled_lines.size()) {
                        throw TemplateError(
                            TemplateErrorCode::InvalidSubmission,
                            "parsons response 'order' index out of range");
                    }
                    submitted_lines.push_back(inst.parsons_scrambled_lines[static_cast<std::size_t>(idx)]);
                }
            } else {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "parsons response requires 'order' (int[]) or 'lines' (string[])");
            }

            result.correct = (submitted_lines == expected_lines);
            result.details = nlohmann::json{
                {"submitted_lines", submitted_lines},
                {"expected_lines", expected_lines},
            };
            result.feedback = result.correct
                ? "Correct ordering!"
                : "Line ordering is not quite right—check control flow and dependencies.";
            break;
        }

        case QuestionMode::MemoryTrace: {
            if (!payload.contains("expected_values") || !payload.at("expected_values").is_object()) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "memory_trace template payload must define object 'expected_values'");
            }
            if (!response.contains("values") || !response.at("values").is_object()) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "memory_trace response requires object 'values'");
            }

            const auto& expected_obj = payload.at("expected_values");
            const auto& submitted_obj = response.at("values");
            const double tolerance =
                (payload.contains("tolerance") && payload.at("tolerance").is_number())
                    ? std::max(0.0, payload.at("tolerance").get<double>())
                    : kDefaultNumericTolerance;

            bool all_ok = true;
            nlohmann::json slot_results = nlohmann::json::object();
            for (const auto& [slot, exp_val] : expected_obj.items()) {
                bool slot_ok = false;
                if (submitted_obj.contains(slot)) {
                    const auto& sub_val = submitted_obj.at(slot);
                    if (exp_val.is_number() && !exp_val.is_boolean() &&
                        sub_val.is_number() && !sub_val.is_boolean()) {
                        slot_ok = numbers_match(sub_val.get<double>(), exp_val.get<double>(), tolerance);
                    } else if (exp_val.is_string() && sub_val.is_string()) {
                        slot_ok = (trim_copy(sub_val.get<std::string>()) == trim_copy(exp_val.get<std::string>()));
                    } else {
                        slot_ok = (sub_val == exp_val);
                    }
                }
                slot_results[slot] = slot_ok;
                if (!slot_ok) {
                    all_ok = false;
                }
            }

            result.correct = all_ok;
            result.details = nlohmann::json{
                {"slot_results", std::move(slot_results)},
                {"expected_values", expected_obj},
            };
            result.feedback = result.correct
                ? "Exact stack/memory trace match!"
                : "One or more traced memory values differ—compare against the Systems Lens state.";
            break;
        }

        case QuestionMode::BottleneckMatch: {
            std::optional<std::string> selected_id;
            std::optional<int> selected_idx;
            if (response.contains("selected_id") && response.at("selected_id").is_string()) {
                selected_id = response.at("selected_id").get<std::string>();
            }
            if (response.contains("selected_index") &&
                response.at("selected_index").is_number_integer() &&
                !response.at("selected_index").is_boolean()) {
                selected_idx = response.at("selected_index").get<int>();
            }
            if (!selected_id.has_value() && !selected_idx.has_value()) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "bottleneck_match response requires 'selected_id' (string) or 'selected_index' (int)");
            }

            if (payload.contains("correct_variant_id") && payload.at("correct_variant_id").is_string()) {
                const std::string expected_id = payload.at("correct_variant_id").get<std::string>();
                if (!selected_id.has_value() && selected_idx.has_value() &&
                    payload.contains("variants") && payload.at("variants").is_array()) {
                    const auto& vars = payload.at("variants");
                    if (*selected_idx >= 0 && static_cast<std::size_t>(*selected_idx) < vars.size() &&
                        vars[static_cast<std::size_t>(*selected_idx)].is_object() &&
                        vars[static_cast<std::size_t>(*selected_idx)].contains("id")) {
                        selected_id = vars[static_cast<std::size_t>(*selected_idx)].at("id").get<std::string>();
                    }
                }
                result.correct = selected_id.has_value() && (*selected_id == expected_id);
                result.details = nlohmann::json{
                    {"selected_id", selected_id.has_value() ? nlohmann::json(*selected_id) : nlohmann::json(nullptr)},
                    {"correct_variant_id", expected_id},
                };
            } else if (payload.contains("correct_index")) {
                const int expected_idx = resolve_expected_int(
                    payload.at("correct_index"),
                    inst.parameters,
                    "bottleneck_match.correct_index");
                result.correct = selected_idx.has_value() && (*selected_idx == expected_idx);
                result.details = nlohmann::json{
                    {"selected_index", selected_idx.has_value() ? nlohmann::json(*selected_idx) : nlohmann::json(nullptr)},
                    {"correct_index", expected_idx},
                };
            } else {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "bottleneck_match template payload must define 'correct_variant_id' or 'correct_index'");
            }

            result.feedback = result.correct
                ? "Correct performance winner!"
                : "Not the faster implementation—check cache locality, branching, and Big-O growth.";
            break;
        }

        case QuestionMode::ParamTune: {
            if (!response.contains("values") || !response.at("values").is_object()) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "param_tune response requires object 'values'");
            }
            const auto& submitted = response.at("values");
            const double tolerance =
                (payload.contains("tolerance") && payload.at("tolerance").is_number())
                    ? std::max(0.0, payload.at("tolerance").get<double>())
                    : kDefaultNumericTolerance;

            bool checked_any = false;
            bool all_ok = true;
            nlohmann::json checks = nlohmann::json::object();

            if (payload.contains("target_ranges") && payload.at("target_ranges").is_object()) {
                checked_any = true;
                for (const auto& [name, range] : payload.at("target_ranges").items()) {
                    bool ok = false;
                    if (submitted.contains(name) && submitted.at(name).is_number() &&
                        !submitted.at(name).is_boolean()) {
                        const double v = submitted.at(name).get<double>();
                        double lo = -std::numeric_limits<double>::infinity();
                        double hi = std::numeric_limits<double>::infinity();
                        if (range.is_object()) {
                            if (range.contains("min")) {
                                lo = resolve_expected_number(range.at("min"), inst.parameters, "param_tune.min");
                            }
                            if (range.contains("max")) {
                                hi = resolve_expected_number(range.at("max"), inst.parameters, "param_tune.max");
                            }
                        } else if (range.is_array() && range.size() == 2) {
                            lo = resolve_expected_number(range[0], inst.parameters, "param_tune.min");
                            hi = resolve_expected_number(range[1], inst.parameters, "param_tune.max");
                        }
                        ok = std::isfinite(v) && (v >= lo - tolerance) && (v <= hi + tolerance);
                    }
                    checks[name] = ok;
                    if (!ok) {
                        all_ok = false;
                    }
                }
            }

            if (payload.contains("target_values") && payload.at("target_values").is_object()) {
                checked_any = true;
                for (const auto& [name, target] : payload.at("target_values").items()) {
                    bool ok = false;
                    if (submitted.contains(name) && submitted.at(name).is_number() &&
                        !submitted.at(name).is_boolean()) {
                        const double expected = resolve_expected_number(target, inst.parameters, "param_tune.target");
                        ok = numbers_match(submitted.at(name).get<double>(), expected, tolerance);
                    }
                    checks[name] = ok;
                    if (!ok) {
                        all_ok = false;
                    }
                }
            }

            if (payload.contains("invariant_expr") && payload.at("invariant_expr").is_string()) {
                checked_any = true;
                ParamBindings merged = inst.parameters;
                for (const auto& [k, v] : submitted.items()) {
                    if (v.is_number() && !v.is_boolean()) {
                        merged[k] = v;
                    }
                }
                const double inv_val = evaluate_expression(payload.at("invariant_expr").get<std::string>(), merged);
                bool inv_ok = false;
                if (payload.contains("invariant_target")) {
                    const double target = resolve_expected_number(
                        payload.at("invariant_target"),
                        inst.parameters,
                        "param_tune.invariant_target");
                    inv_ok = numbers_match(inv_val, target, tolerance);
                } else {
                    inv_ok = (std::fabs(inv_val) > tolerance);
                }
                checks["invariant"] = inv_ok;
                if (!inv_ok) {
                    all_ok = false;
                }
            }

            if (!checked_any) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "param_tune template payload must define 'target_ranges', 'target_values', or 'invariant_expr'");
            }

            result.correct = all_ok;
            result.details = nlohmann::json{{"checks", std::move(checks)}};
            result.feedback = result.correct
                ? "Parameters satisfy all system invariants!"
                : "One or more parameters are outside the invariant target window.";
            break;
        }

        case QuestionMode::VisualInteract: {
            if (!response.contains("state")) {
                throw TemplateError(
                    TemplateErrorCode::InvalidSubmission,
                    "visual_interact response requires 'state'");
            }
            if (!payload.contains("expected_state")) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "visual_interact template payload must define 'expected_state'");
            }
            result.correct = (response.at("state") == payload.at("expected_state"));
            result.details = nlohmann::json{
                {"submitted_state", response.at("state")},
                {"expected_state", payload.at("expected_state")},
            };
            result.feedback = result.correct
                ? "Interactive canvas state matches!"
                : "Canvas state does not match the target configuration yet.";
            break;
        }

        case QuestionMode::CppCode:
            break;
    }

    return result;
}

} // namespace silicon_mind::templates
