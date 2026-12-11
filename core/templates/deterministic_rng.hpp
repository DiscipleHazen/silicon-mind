#pragma once

#include "templates/template_types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace silicon_mind::templates {

// Cross-platform deterministic PRNG (SplitMix64 + unbiased rejection sampling).
// Deliberately avoids std::uniform_int_distribution / std::uniform_real_distribution
// so identical (template_id, seed) produces bit-identical results across MSVC, GCC, and Clang.
class DeterministicRng {
public:
    explicit DeterministicRng(std::uint64_t seed) noexcept
        : state_(seed) {}

    [[nodiscard]] static std::uint64_t fnv1a_64(std::string_view text) noexcept {
        std::uint64_t hash = 14695981039346656037ULL;
        for (const char ch : text) {
            hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(ch));
            hash *= 1099511628211ULL;
        }
        return hash;
    }

    [[nodiscard]] static std::uint64_t mix_seed(std::string_view template_id, std::uint64_t seed) noexcept {
        std::uint64_t z = seed ^ (fnv1a_64(template_id) + 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    [[nodiscard]] static DeterministicRng for_template(
        std::string_view template_id,
        std::uint64_t seed) noexcept {
        return DeterministicRng(mix_seed(template_id, seed));
    }

    // Generates a JS-safe non-negative seed in [1, 2^53 - 1] when the caller omits seed.
    [[nodiscard]] static std::uint64_t generate_auto_seed() {
        std::random_device rd;
        const std::uint64_t hi = static_cast<std::uint64_t>(rd());
        const std::uint64_t lo = static_cast<std::uint64_t>(rd());
        DeterministicRng mixer((hi << 32) ^ lo ^ 0xA0761D6478BD642FULL);
        return (mixer.next_u64() % kMaxJsSafeSeed) + 1ULL;
    }

    [[nodiscard]] std::uint64_t next_u64() noexcept {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    // Unbiased integer in [0, bound) using modulo rejection sampling.
    [[nodiscard]] std::uint64_t next_u64_below(std::uint64_t bound) {
        if (bound == 0ULL) {
            throw TemplateError(TemplateErrorCode::SchemaError, "RNG bound must be > 0");
        }
        if (bound == 1ULL) {
            return 0ULL;
        }
        const std::uint64_t threshold = (0ULL - bound) % bound;
        for (;;) {
            const std::uint64_t x = next_u64();
            if (x >= threshold) {
                return x % bound;
            }
        }
    }

    // Inclusive stepped integer range [min_val, max_val] with positive step.
    [[nodiscard]] std::int64_t next_int_range(
        std::int64_t min_val,
        std::int64_t max_val,
        std::int64_t step = 1) {
        if (step <= 0) {
            throw TemplateError(TemplateErrorCode::SchemaError, "Integer parameter step must be > 0");
        }
        if (min_val > max_val) {
            throw TemplateError(TemplateErrorCode::SchemaError, "Integer parameter min must be <= max");
        }
        const std::uint64_t span =
            static_cast<std::uint64_t>(max_val) - static_cast<std::uint64_t>(min_val);
        const std::uint64_t step_u = static_cast<std::uint64_t>(step);
        const std::uint64_t steps = span / step_u;
        const std::uint64_t pick = (steps == UINT64_MAX)
            ? next_u64()
            : next_u64_below(steps + 1ULL);
        const std::uint64_t offset = pick * step_u;
        return static_cast<std::int64_t>(static_cast<std::uint64_t>(min_val) + offset);
    }

    // Exact 53-bit IEEE-754 uniform double in [0.0, 1.0).
    [[nodiscard]] double next_unit_double() noexcept {
        constexpr double kInv2Pow53 = 1.0 / 9007199254740992.0;
        return static_cast<double>(next_u64() >> 11) * kInv2Pow53;
    }

    // Deterministic double range [min_val, max_val] with optional positive step.
    [[nodiscard]] double next_float_range(
        double min_val,
        double max_val,
        std::optional<double> step = std::nullopt) {
        if (!std::isfinite(min_val) || !std::isfinite(max_val) || min_val > max_val) {
            throw TemplateError(TemplateErrorCode::SchemaError, "Float parameter requires finite min <= max");
        }
        if (min_val == max_val) {
            return min_val;
        }
        if (step.has_value()) {
            if (!std::isfinite(*step) || *step <= 0.0) {
                throw TemplateError(TemplateErrorCode::SchemaError, "Float parameter step must be finite and > 0");
            }
            const double count_d = std::floor(((max_val - min_val) / *step) + 1e-12);
            const std::uint64_t max_steps =
                count_d > 0.0 ? static_cast<std::uint64_t>(count_d) : 0ULL;
            const std::uint64_t idx = next_u64_below(max_steps + 1ULL);
            const double val = min_val + static_cast<double>(idx) * (*step);
            return std::clamp(val, min_val, max_val);
        }
        return min_val + next_unit_double() * (max_val - min_val);
    }

    template <typename T>
    void shuffle(std::vector<T>& items) {
        if (items.size() <= 1) {
            return;
        }
        for (std::size_t i = items.size() - 1; i > 0; --i) {
            const std::size_t j = static_cast<std::size_t>(
                next_u64_below(static_cast<std::uint64_t>(i) + 1ULL));
            std::swap(items[i], items[j]);
        }
    }

private:
    std::uint64_t state_;
};

} // namespace silicon_mind::templates
