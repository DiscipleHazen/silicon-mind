#include "fsrs/fsrs6_scheduler.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>

namespace silicon_mind::fsrs {

namespace {

void require_finite(double value, const char* name) {
    if (!std::isfinite(value)) {
        throw std::invalid_argument(std::string("FSRS-6 ") + name + " must be finite");
    }
}

void validate_grade(Grade grade) {
    if (!is_valid_grade(grade)) {
        throw std::invalid_argument("FSRS-6 grade must be in range [1, 4]");
    }
}

bool is_uninitialized_card(const Card& card) noexcept {
    return card.state == CardState::New || card.reps <= 0 || card.stability <= 0.0;
}

double clamp_difficulty_value(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("FSRS-6 difficulty calculation produced NaN");
    }
    return std::clamp(value, kMinDifficulty, kMaxDifficulty);
}

double clamp_stability_output(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("FSRS-6 stability calculation produced NaN");
    }
    if (std::isinf(value)) {
        return value > 0.0 ? kMaxStability : kMinStability;
    }
    return std::clamp(value, kMinStability, kMaxStability);
}

void validate_weights(const Weights& weights) {
    for (std::size_t i = 0; i < kWeightCount; ++i) {
        if (!std::isfinite(weights[i])) {
            throw std::invalid_argument("All 21 FSRS-6 weights must be finite");
        }
    }
    for (std::size_t i = 0; i < 4; ++i) {
        if (weights[i] <= 0.0) {
            throw std::invalid_argument("FSRS-6 initial stability weights w[0..3] must be positive");
        }
    }
    if (weights[20] < kMinDecay) {
        throw std::invalid_argument("FSRS-6 forgetting curve decay weight w[20] must be >= kMinDecay");
    }
}

double compute_factor(double decay) {
    const double factor = std::pow(0.9, 1.0 / decay) - 1.0;
    if (!std::isfinite(factor) || factor <= 0.0) {
        throw std::invalid_argument("FSRS-6 w[20] produced a non-finite or non-positive forgetting curve factor");
    }
    return factor;
}

} // namespace

Fsrs6Scheduler::Fsrs6Scheduler()
    : Fsrs6Scheduler(SchedulerConfig{}) {}

Fsrs6Scheduler::Fsrs6Scheduler(const SchedulerConfig& config)
    : Fsrs6Scheduler(config.weights, config.desired_retention, config.max_interval_days) {}

Fsrs6Scheduler::Fsrs6Scheduler(
    const Weights& weights,
    double desired_retention,
    double max_interval_days)
    : weights_(weights),
      desired_retention_(clamp_desired_retention(desired_retention)),
      max_interval_days_(max_interval_days),
      decay_(0.0),
      factor_(0.0) {
    validate_weights(weights_);
    require_finite(max_interval_days_, "max_interval_days");
    if (max_interval_days_ < 1.0) {
        throw std::invalid_argument("FSRS-6 max_interval_days must be >= 1.0");
    }
    decay_ = -weights_[20];
    factor_ = compute_factor(decay_);
}

double Fsrs6Scheduler::initial_stability(Grade grade) const {
    validate_grade(grade);
    const auto index = static_cast<std::size_t>(to_int(grade) - 1);
    return clamp_stability_output(weights_[index]);
}

double Fsrs6Scheduler::initial_difficulty(Grade grade, bool clamp) const {
    validate_grade(grade);
    const double exponent = weights_[5] * static_cast<double>(to_int(grade) - 1);
    const double raw = weights_[4] - std::exp(exponent) + 1.0;
    if (std::isnan(raw)) {
        throw std::invalid_argument("FSRS-6 initial_difficulty calculation produced NaN");
    }
    if (!clamp) {
        return raw;
    }
    return clamp_difficulty_value(raw);
}

double Fsrs6Scheduler::next_difficulty(double difficulty, Grade grade) const {
    require_finite(difficulty, "difficulty");
    validate_grade(grade);

    const double clamped_d = clamp_difficulty_value(difficulty);
    const double delta_d = -weights_[6] * static_cast<double>(to_int(grade) - 3);
    const double linear_damping = (10.0 - clamped_d) * delta_d / 9.0;
    const double damped_d = clamped_d + linear_damping;

    // Mean reversion toward unclamped D0_raw(Easy), matching official fsrs-rs / py-fsrs FSRS-6
    const double easy_d0_raw = initial_difficulty(Grade::Easy, false);
    const double mean_reverted = weights_[7] * easy_d0_raw + (1.0 - weights_[7]) * damped_d;
    return clamp_difficulty_value(mean_reverted);
}

double Fsrs6Scheduler::next_recall_stability(
    double difficulty,
    double stability,
    double retrievability_value,
    Grade grade) const {
    require_finite(difficulty, "difficulty");
    require_finite(stability, "stability");
    require_finite(retrievability_value, "retrievability");
    validate_grade(grade);
    if (grade == Grade::Again) {
        throw std::invalid_argument("next_recall_stability requires Hard, Good, or Easy grade");
    }

    const double d = clamp_difficulty_value(difficulty);
    const double s = clamp_stability_output(stability);
    const double r = std::clamp(retrievability_value, 0.0, 1.0);

    const double one_minus_r = 1.0 - r;
    if (one_minus_r <= 0.0) {
        return s;
    }

    const double hard_penalty = (grade == Grade::Hard) ? weights_[15] : 1.0;
    const double easy_bonus = (grade == Grade::Easy) ? weights_[16] : 1.0;

    const double exp_w8 = std::exp(weights_[8]);
    const double s_pow = std::pow(s, -weights_[9]);
    const double r_boost = std::expm1(weights_[10] * one_minus_r);
    const double gain = exp_w8 * (11.0 - d) * s_pow * r_boost * hard_penalty * easy_bonus;
    if (std::isnan(gain)) {
        throw std::invalid_argument("FSRS-6 next_recall_stability calculation produced NaN");
    }
    if (std::isinf(gain)) {
        return gain > 0.0 ? kMaxStability : kMinStability;
    }

    return clamp_stability_output(s * (1.0 + gain));
}

double Fsrs6Scheduler::next_forget_stability(
    double difficulty,
    double stability,
    double retrievability_value) const {
    require_finite(difficulty, "difficulty");
    require_finite(stability, "stability");
    require_finite(retrievability_value, "retrievability");

    const double d = clamp_difficulty_value(difficulty);
    const double s = clamp_stability_output(stability);
    const double r = std::clamp(retrievability_value, 0.0, 1.0);

    const double s_f = weights_[11]
        * std::pow(d, -weights_[12])
        * (std::pow(s + 1.0, weights_[13]) - 1.0)
        * std::exp(weights_[14] * (1.0 - r));

    const double lapse_divisor = std::exp(weights_[17] * weights_[18]);
    if (std::isnan(s_f) || std::isnan(lapse_divisor)) {
        throw std::invalid_argument("FSRS-6 next_forget_stability calculation produced NaN");
    }

    const double s_max_lapse = std::isinf(lapse_divisor)
        ? kMinStability
        : (s / lapse_divisor);
    const double bounded = std::min(s_f, s_max_lapse);
    return clamp_stability_output(bounded);
}

double Fsrs6Scheduler::next_short_term_stability(double stability, Grade grade) const {
    require_finite(stability, "stability");
    validate_grade(grade);

    const double s = clamp_stability_output(stability);
    const double exponent = weights_[17] * (static_cast<double>(to_int(grade)) - 3.0 + weights_[18]);
    double s_inc = std::exp(exponent) * std::pow(s, -weights_[19]);
    if (std::isnan(s_inc)) {
        throw std::invalid_argument("FSRS-6 next_short_term_stability calculation produced NaN");
    }
    if (grade == Grade::Good || grade == Grade::Easy) {
        s_inc = std::max(s_inc, 1.0);
    }
    return clamp_stability_output(s * s_inc);
}

Card Fsrs6Scheduler::init_card(Grade grade) const {
    validate_grade(grade);

    Card card{};
    card.state = (grade == Grade::Again) ? CardState::Learning : CardState::Review;
    card.stability = initial_stability(grade);
    card.difficulty = initial_difficulty(grade, true);
    card.reps = 1;
    card.lapses = 0;
    return card;
}

double Fsrs6Scheduler::retrievability(double stability, double elapsed_days) const {
    require_finite(stability, "stability");
    require_finite(elapsed_days, "elapsed_days");

    if (stability <= 0.0) {
        return 0.0;
    }

    const double clamped_elapsed = std::max(0.0, elapsed_days);
    if (clamped_elapsed == 0.0) {
        return 1.0;
    }

    const double s = clamp_stability_output(stability);
    const double base = 1.0 + factor_ * (clamped_elapsed / s);
    if (std::isinf(base)) {
        return 0.0;
    }
    const double r = std::pow(base, decay_);
    if (std::isnan(r)) {
        throw std::invalid_argument("FSRS-6 retrievability calculation produced NaN");
    }
    return std::clamp(r, 0.0, 1.0);
}

double Fsrs6Scheduler::retrievability(const Card& card, double elapsed_days) const {
    require_finite(elapsed_days, "elapsed_days");
    require_finite(card.stability, "card.stability");

    if (is_uninitialized_card(card)) {
        return 0.0;
    }
    return retrievability(card.stability, elapsed_days);
}

double Fsrs6Scheduler::next_interval(double stability) const {
    return next_interval(stability, desired_retention_);
}

double Fsrs6Scheduler::next_interval(double stability, double desired_retention) const {
    require_finite(stability, "stability");
    const double r = clamp_desired_retention(desired_retention);

    if (stability <= 0.0) {
        return 0.0;
    }

    const double s = clamp_stability_output(stability);
    const double interval = (s / factor_) * (std::pow(r, 1.0 / decay_) - 1.0);
    if (std::isnan(interval)) {
        throw std::invalid_argument("FSRS-6 next_interval calculation produced NaN");
    }
    if (std::isinf(interval)) {
        return interval > 0.0 ? max_interval_days_ : 0.0;
    }
    return std::clamp(interval, 0.0, max_interval_days_);
}

int Fsrs6Scheduler::next_interval_rounded_days(double stability) const {
    return next_interval_rounded_days(stability, desired_retention_);
}

int Fsrs6Scheduler::next_interval_rounded_days(double stability, double desired_retention) const {
    const double continuous = next_interval(stability, desired_retention);
    const double max_days_floor = std::min(
        std::floor(max_interval_days_),
        static_cast<double>(std::numeric_limits<int>::max()));
    const long rounded = std::lround(std::min(continuous, max_days_floor));
    const long max_days = static_cast<long>(max_days_floor);
    return static_cast<int>(std::clamp(rounded, 1L, max_days));
}

Card Fsrs6Scheduler::next_state(const Card& card, double elapsed_days, Grade grade) const {
    require_finite(elapsed_days, "elapsed_days");
    require_finite(card.stability, "card.stability");
    require_finite(card.difficulty, "card.difficulty");
    validate_grade(grade);

    if (is_uninitialized_card(card)) {
        return init_card(grade);
    }

    const double clamped_elapsed = std::max(0.0, elapsed_days);
    const double current_d = clamp_difficulty_value(card.difficulty);
    const double current_s = clamp_stability_output(card.stability);

    double updated_s = current_s;
    if (clamped_elapsed < kSameDayThresholdDays) {
        updated_s = next_short_term_stability(current_s, grade);
    } else {
        const double r = retrievability(current_s, clamped_elapsed);
        if (grade == Grade::Again) {
            updated_s = next_forget_stability(current_d, current_s, r);
        } else {
            updated_s = next_recall_stability(current_d, current_s, r, grade);
        }
    }

    const double updated_d = next_difficulty(current_d, grade);

    Card next{};
    next.difficulty = updated_d;
    next.stability = updated_s;
    next.reps = card.reps + 1;
    if (grade == Grade::Again) {
        next.state = (card.state == CardState::Learning)
            ? CardState::Learning
            : CardState::Relearning;
        next.lapses = card.lapses + (card.state == CardState::Review ? 1 : 0);
    } else {
        next.state = CardState::Review;
        next.lapses = card.lapses;
    }
    return next;
}

ReviewResult Fsrs6Scheduler::review(const Card& card, double elapsed_days, Grade grade) const {
    return review(card, elapsed_days, grade, desired_retention_);
}

ReviewResult Fsrs6Scheduler::review(
    const Card& card,
    double elapsed_days,
    Grade grade,
    double desired_retention) const {
    require_finite(elapsed_days, "elapsed_days");
    require_finite(card.stability, "card.stability");
    require_finite(card.difficulty, "card.difficulty");
    validate_grade(grade);
    const double clamped_retention = clamp_desired_retention(desired_retention);

    const double clamped_elapsed = std::max(0.0, elapsed_days);
    // Populate retrievability for all initialized cards (including same-day reviews); 0.0 only for New/reps==0
    const double pre_review_r = is_uninitialized_card(card)
        ? 0.0
        : retrievability(card, clamped_elapsed);

    const Card updated = next_state(card, clamped_elapsed, grade);
    const double scheduled = next_interval(updated.stability, clamped_retention);

    return ReviewResult{updated, pre_review_r, scheduled};
}

PreviewOptions Fsrs6Scheduler::preview_grades(const Card& card, double elapsed_days) const {
    return preview_grades(card, elapsed_days, desired_retention_);
}

PreviewOptions Fsrs6Scheduler::preview_grades(
    const Card& card,
    double elapsed_days,
    double desired_retention) const {
    return PreviewOptions{
        review(card, elapsed_days, Grade::Again, desired_retention),
        review(card, elapsed_days, Grade::Hard, desired_retention),
        review(card, elapsed_days, Grade::Good, desired_retention),
        review(card, elapsed_days, Grade::Easy, desired_retention),
    };
}

} // namespace silicon_mind::fsrs
