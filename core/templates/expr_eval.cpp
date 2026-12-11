#include "templates/expr_eval.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace silicon_mind::templates {

namespace {

constexpr int kMaxRecursionDepth = 64;
constexpr double kIntegerEpsilon = 1e-9;

std::string trim_sv(std::string_view sv) {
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

bool is_integral_double(double v) {
    if (!std::isfinite(v)) {
        return false;
    }
    const double rounded = std::round(v);
    return std::fabs(v - rounded) <= kIntegerEpsilon * std::max(1.0, std::fabs(v));
}

double eval_fact(double n_val) {
    if (!is_integral_double(n_val) || n_val < 0.0) {
        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            "fact(n) requires a non-negative integer argument");
    }
    const std::uint64_t n = static_cast<std::uint64_t>(std::llround(n_val));
    if (n > 170ULL) {
        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            "fact(n) overflows IEEE-754 double range for n > 170");
    }
    double acc = 1.0;
    for (std::uint64_t i = 2; i <= n; ++i) {
        acc *= static_cast<double>(i);
    }
    if (!std::isfinite(acc)) {
        throw TemplateError(TemplateErrorCode::ExpressionError, "fact(n) overflowed double range");
    }
    return acc;
}

double eval_perm(double n_val, double r_val) {
    if (!is_integral_double(n_val) || !is_integral_double(r_val) || n_val < 0.0 || r_val < 0.0) {
        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            "perm(n, r) requires non-negative integer arguments");
    }
    const std::uint64_t n = static_cast<std::uint64_t>(std::llround(n_val));
    const std::uint64_t r = static_cast<std::uint64_t>(std::llround(r_val));
    if (r > n) {
        return 0.0;
    }
    double acc = 1.0;
    for (std::uint64_t i = 0; i < r; ++i) {
        acc *= static_cast<double>(n - i);
        if (!std::isfinite(acc)) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "perm(n, r) overflows IEEE-754 double range");
        }
    }
    return acc;
}

double eval_comb(double n_val, double r_val) {
    if (!is_integral_double(n_val) || !is_integral_double(r_val) || n_val < 0.0 || r_val < 0.0) {
        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            "comb(n, r) requires non-negative integer arguments");
    }
    const std::uint64_t n = static_cast<std::uint64_t>(std::llround(n_val));
    const std::uint64_t r = static_cast<std::uint64_t>(std::llround(r_val));
    if (r > n) {
        return 0.0;
    }
    const std::uint64_t k = std::min(r, n - r);
    double acc = 1.0;
    for (std::uint64_t i = 1; i <= k; ++i) {
        acc = (acc * static_cast<double>(n - k + i)) / static_cast<double>(i);
        if (!std::isfinite(acc)) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "comb(n, r) overflows IEEE-754 double range");
        }
    }
    return acc;
}

class ExprParser {
public:
    ExprParser(std::string_view input, const ParamBindings& bindings)
        : input_(input), bindings_(bindings) {}

    double parse() {
        const double value = parse_additive(0);
        skip_ws();
        if (pos_ != input_.size()) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Unexpected trailing characters in expression at offset " + std::to_string(pos_));
        }
        if (!std::isfinite(value)) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Expression evaluated to a non-finite value");
        }
        return value;
    }

private:
    void check_depth(int depth) const {
        if (depth > kMaxRecursionDepth) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Expression exceeded maximum nesting depth");
        }
    }

    void skip_ws() {
        while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_])) != 0) {
            ++pos_;
        }
    }

    bool match(char expected) {
        skip_ws();
        if (pos_ < input_.size() && input_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    double parse_additive(int depth) {
        check_depth(depth);
        double lhs = parse_multiplicative(depth + 1);
        for (;;) {
            if (match('+')) {
                lhs += parse_multiplicative(depth + 1);
            } else if (match('-')) {
                lhs -= parse_multiplicative(depth + 1);
            } else {
                break;
            }
            if (!std::isfinite(lhs)) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "Arithmetic overflow in +/-");
            }
        }
        return lhs;
    }

    double parse_multiplicative(int depth) {
        check_depth(depth);
        double lhs = parse_power(depth + 1);
        for (;;) {
            if (match('*')) {
                lhs *= parse_power(depth + 1);
            } else if (match('/')) {
                const double rhs = parse_power(depth + 1);
                if (rhs == 0.0) {
                    throw TemplateError(TemplateErrorCode::ExpressionError, "Division by zero in expression");
                }
                lhs /= rhs;
            } else if (match('%')) {
                const double rhs = parse_power(depth + 1);
                if (rhs == 0.0) {
                    throw TemplateError(TemplateErrorCode::ExpressionError, "Modulo by zero in expression");
                }
                lhs = std::fmod(lhs, rhs);
            } else {
                break;
            }
            if (!std::isfinite(lhs)) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "Arithmetic overflow in *, /, or %");
            }
        }
        return lhs;
    }

    // Right-associative exponentiation: 2^3^2 == 2^(3^2); unary applies to exponent (2^-3)
    double parse_power(int depth) {
        check_depth(depth);
        double base = parse_unary(depth + 1);
        if (match('^')) {
            const double exponent = parse_power(depth + 1);
            const double res = std::pow(base, exponent);
            if (!std::isfinite(res)) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "Invalid or overflowing exponentiation");
            }
            return res;
        }
        return base;
    }

    double parse_unary(int depth) {
        check_depth(depth);
        if (match('+')) {
            return parse_unary(depth + 1);
        }
        if (match('-')) {
            return -parse_unary(depth + 1);
        }
        return parse_postfix(depth + 1);
    }

    // Support postfix factorial (e.g. 21! or n!) cleanly for math_input and formulas
    double parse_postfix(int depth) {
        check_depth(depth);
        double value = parse_primary(depth + 1);
        while (match('!')) {
            value = eval_fact(value);
        }
        return value;
    }

    double parse_primary(int depth) {
        check_depth(depth);
        skip_ws();
        if (pos_ >= input_.size()) {
            throw TemplateError(TemplateErrorCode::ExpressionError, "Unexpected end of expression");
        }

        if (match('(')) {
            const double inner = parse_additive(depth + 1);
            if (!match(')')) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "Missing closing ')' in expression");
            }
            return inner;
        }

        const unsigned char ch = static_cast<unsigned char>(input_[pos_]);
        if (std::isdigit(ch) != 0 || ch == '.') {
            return parse_number();
        }
        if (std::isalpha(ch) != 0 || ch == '_') {
            return parse_identifier_or_call(depth + 1);
        }

        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            std::string("Unexpected character '") + input_[pos_] + "' in expression");
    }

    double parse_number() {
        const std::size_t start = pos_;
        bool seen_digit = false;
        while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_])) != 0) {
            seen_digit = true;
            ++pos_;
        }
        if (pos_ < input_.size() && input_[pos_] == '.') {
            ++pos_;
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_])) != 0) {
                seen_digit = true;
                ++pos_;
            }
        }
        if (!seen_digit) {
            throw TemplateError(TemplateErrorCode::ExpressionError, "Malformed numeric literal in expression");
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            const std::size_t exp_pos = pos_;
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
                ++pos_;
            }
            bool exp_digits = false;
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_])) != 0) {
                exp_digits = true;
                ++pos_;
            }
            if (!exp_digits) {
                pos_ = exp_pos;
            }
        }

        const std::string token(input_.substr(start, pos_ - start));
        try {
            std::size_t parsed_len = 0;
            const double val = std::stod(token, &parsed_len);
            if (parsed_len != token.size() || !std::isfinite(val)) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "Invalid number: " + token);
            }
            return val;
        } catch (const TemplateError&) {
            throw;
        } catch (...) {
            throw TemplateError(TemplateErrorCode::ExpressionError, "Invalid number literal: " + token);
        }
    }

    double parse_identifier_or_call(int depth) {
        const std::size_t start = pos_;
        while (pos_ < input_.size()) {
            const unsigned char uch = static_cast<unsigned char>(input_[pos_]);
            if (std::isalnum(uch) != 0 || uch == '_') {
                ++pos_;
            } else {
                break;
            }
        }
        const std::string ident(input_.substr(start, pos_ - start));

        if (match('(')) {
            std::vector<double> args;
            if (!match(')')) {
                for (;;) {
                    args.push_back(parse_additive(depth + 1));
                    if (match(')')) {
                        break;
                    }
                    if (!match(',')) {
                        throw TemplateError(
                            TemplateErrorCode::ExpressionError,
                            "Expected ',' or ')' in call to '" + ident + "'");
                    }
                }
            }
            return evaluate_function(ident, args);
        }

        if (ident == "pi" || ident == "PI") {
            return 3.14159265358979323846;
        }
        if (ident == "e" || ident == "E") {
            return 2.71828182845904523536;
        }

        const auto it = bindings_.find(ident);
        if (it == bindings_.end()) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Unknown variable in expression: '" + ident + "'");
        }
        if (!it->second.is_number()) {
            throw TemplateError(
                TemplateErrorCode::ExpressionError,
                "Variable '" + ident + "' is not numeric and cannot be used in an arithmetic expression");
        }
        return it->second.get<double>();
    }

    static double evaluate_function(const std::string& name, const std::vector<double>& args) {
        auto require_arity = [&](std::size_t expected) {
            if (args.size() != expected) {
                throw TemplateError(
                    TemplateErrorCode::ExpressionError,
                    "Function '" + name + "' expects " + std::to_string(expected) + " argument(s)");
            }
        };

        if (name == "abs") {
            require_arity(1);
            return std::fabs(args[0]);
        }
        if (name == "floor") {
            require_arity(1);
            return std::floor(args[0]);
        }
        if (name == "ceil") {
            require_arity(1);
            return std::ceil(args[0]);
        }
        if (name == "round") {
            require_arity(1);
            return std::round(args[0]);
        }
        if (name == "sqrt") {
            require_arity(1);
            if (args[0] < 0.0) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "sqrt() requires non-negative argument");
            }
            return std::sqrt(args[0]);
        }
        if (name == "log2") {
            require_arity(1);
            if (args[0] <= 0.0) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "log2() requires positive argument");
            }
            return std::log2(args[0]);
        }
        if (name == "ln") {
            require_arity(1);
            if (args[0] <= 0.0) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "ln() requires positive argument");
            }
            return std::log(args[0]);
        }
        if (name == "fact") {
            require_arity(1);
            return eval_fact(args[0]);
        }
        if (name == "min") {
            require_arity(2);
            return std::min(args[0], args[1]);
        }
        if (name == "max") {
            require_arity(2);
            return std::max(args[0], args[1]);
        }
        if (name == "pow") {
            require_arity(2);
            const double res = std::pow(args[0], args[1]);
            if (!std::isfinite(res)) {
                throw TemplateError(TemplateErrorCode::ExpressionError, "pow() overflowed or invalid domain");
            }
            return res;
        }
        if (name == "perm") {
            require_arity(2);
            return eval_perm(args[0], args[1]);
        }
        if (name == "comb") {
            require_arity(2);
            return eval_comb(args[0], args[1]);
        }

        throw TemplateError(
            TemplateErrorCode::ExpressionError,
            "Unknown function in expression: '" + name + "'");
    }

    std::string_view input_;
    const ParamBindings& bindings_;
    std::size_t pos_ = 0;
};

} // namespace

std::string format_param_value(const nlohmann::json& value) {
    if (value.is_string()) {
        return value.get<std::string>();
    }
    if (value.is_boolean()) {
        return value.get<bool>() ? "true" : "false";
    }
    if (value.is_number_unsigned()) {
        return std::to_string(value.get<std::uint64_t>());
    }
    if (value.is_number_integer()) {
        return std::to_string(value.get<std::int64_t>());
    }
    if (value.is_number_float()) {
        const double d = value.get<double>();
        if (std::isfinite(d) && std::fabs(d) < 9.007199254740992e15 && is_integral_double(d)) {
            return std::to_string(static_cast<std::int64_t>(std::llround(d)));
        }
        std::ostringstream oss;
        oss << std::setprecision(12) << d;
        return oss.str();
    }
    return value.dump();
}

double evaluate_expression(std::string_view expression, const ParamBindings& bindings) {
    const std::string trimmed = trim_sv(expression);
    if (trimmed.empty()) {
        throw TemplateError(TemplateErrorCode::ExpressionError, "Expression must not be empty");
    }
    ExprParser parser(trimmed, bindings);
    return parser.parse();
}

std::string hydrate_string(std::string_view text, const ParamBindings& bindings) {
    std::string out;
    out.reserve(text.size());

    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t open = text.find("{{", pos);
        if (open == std::string_view::npos) {
            out.append(text.substr(pos));
            break;
        }
        out.append(text.substr(pos, open - pos));

        const std::size_t close = text.find("}}", open + 2);
        if (close == std::string_view::npos) {
            out.append(text.substr(open));
            break;
        }

        const std::string inner = trim_sv(text.substr(open + 2, close - (open + 2)));
        if (inner.empty()) {
            out.append(text.substr(open, (close + 2) - open));
        } else if (inner.front() == '=') {
            const double val = evaluate_expression(std::string_view(inner).substr(1), bindings);
            out.append(format_param_value(nlohmann::json(val)));
        } else {
            const auto it = bindings.find(inner);
            if (it != bindings.end()) {
                out.append(format_param_value(it->second));
            } else {
                // Leave unrecognized tokens intact (e.g. C++ initializer braces or literal placeholders)
                out.append(text.substr(open, (close + 2) - open));
            }
        }
        pos = close + 2;
    }

    return out;
}

nlohmann::json hydrate_json(const nlohmann::json& value, const ParamBindings& bindings) {
    if (value.is_string()) {
        return nlohmann::json(hydrate_string(value.get<std::string>(), bindings));
    }
    if (value.is_array()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& item : value) {
            arr.push_back(hydrate_json(item, bindings));
        }
        return arr;
    }
    if (value.is_object()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [k, v] : value.items()) {
            obj[k] = hydrate_json(v, bindings);
        }
        return obj;
    }
    return value;
}

} // namespace silicon_mind::templates
