#pragma once

#include "templates/template_types.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace silicon_mind::templates {

// Formats a parameter JSON value cleanly for {{var}} text substitution
// (integers without ".0", floats without trailing zeros, strings verbatim).
[[nodiscard]] std::string format_param_value(const nlohmann::json& value);

// Evaluates an arithmetic/combinatorial expression using numeric variables from `bindings`.
// Supports: +, -, *, /, %, ^ (right-associative), unary +/-, parentheses, identifiers,
// and functions abs, min, max, floor, ceil, round, sqrt, pow, fact, perm, comb, log2, ln.
// Computes fact/perm/comb in IEEE-754 double range (supporting large values such as 21! .. 170!)
// while rejecting negative/non-integer arguments and non-finite (+Inf/NaN) results cleanly.
[[nodiscard]] double evaluate_expression(
    std::string_view expression,
    const ParamBindings& bindings);

// Substitutes {{var}} and {{= expr}} placeholders in `text` using `bindings`.
[[nodiscard]] std::string hydrate_string(
    std::string_view text,
    const ParamBindings& bindings);

// Recursively hydrates all string values inside a JSON tree using `bindings`.
[[nodiscard]] nlohmann::json hydrate_json(
    const nlohmann::json& value,
    const ParamBindings& bindings);

} // namespace silicon_mind::templates
