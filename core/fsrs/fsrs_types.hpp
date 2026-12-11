#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace silicon_mind::fsrs {

inline constexpr std::size_t kWeightCount = 21;
using Weights = std::array<double, kWeightCount>;

// Default 21-parameter FSRS-6 weights (exact match to docs/ARCHITECTURE.md)
inline constexpr Weights kDefaultWeights = {
    0.212,  1.2931, 2.3065, 8.2956,
    6.4133, 0.8334, 3.0194, 0.001,
    1.8722, 0.1666, 0.796,  1.4835,
    0.0614, 0.2629, 1.6483, 0.6014,
    1.8729, 0.5425, 0.0912, 0.0658,
    0.1542
};

inline constexpr double kMinDifficulty = 1.0;
inline constexpr double kMaxDifficulty = 10.0;
inline constexpr double kMinStability = 0.001;
inline constexpr double kMaxStability = 36500.0;
inline constexpr double kDefaultDesiredRetention = 0.90;
inline constexpr double kMinDesiredRetention = 0.70;
inline constexpr double kMaxDesiredRetention = 0.97;
inline constexpr double kMaxIntervalDays = 36500.0;
inline constexpr double kMinDecay = 0.005;
inline constexpr double kSameDayThresholdDays = 1.0;

enum class CardState : int {
    New = 0,
    Learning = 1,
    Review = 2,
    Relearning = 3,
};

enum class Grade : int {
    Again = 1,
    Hard = 2,
    Good = 3,
    Easy = 4,
};

[[nodiscard]] constexpr int to_int(Grade grade) noexcept {
    return static_cast<int>(grade);
}

[[nodiscard]] constexpr bool is_valid_grade(Grade grade) noexcept {
    const int value = to_int(grade);
    return value >= 1 && value <= 4;
}

[[nodiscard]] inline Grade grade_from_int(int value) {
    if (value < 1 || value > 4) {
        throw std::invalid_argument("FSRS-6 grade must be in range [1, 4]");
    }
    return static_cast<Grade>(value);
}

[[nodiscard]] inline double clamp_desired_retention(double retention) {
    if (!std::isfinite(retention)) {
        throw std::invalid_argument("FSRS-6 desired_retention must be finite");
    }
    return std::clamp(retention, kMinDesiredRetention, kMaxDesiredRetention);
}

struct Card {
    CardState state = CardState::New;
    double difficulty = 0.0;
    double stability = 0.0;
    int reps = 0;
    int lapses = 0;
};

struct ReviewResult {
    Card card{};
    double retrievability = 0.0;
    double scheduled_days = 0.0;
};

struct PreviewOptions {
    ReviewResult again{};
    ReviewResult hard{};
    ReviewResult good{};
    ReviewResult easy{};
};

struct SchedulerConfig {
    Weights weights = kDefaultWeights;
    double desired_retention = kDefaultDesiredRetention;
    double max_interval_days = kMaxIntervalDays;
};

} // namespace silicon_mind::fsrs
