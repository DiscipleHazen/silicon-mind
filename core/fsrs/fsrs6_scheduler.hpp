#pragma once

#include "fsrs/fsrs_types.hpp"

namespace silicon_mind::fsrs {

class Fsrs6Scheduler {
public:
    Fsrs6Scheduler();
    explicit Fsrs6Scheduler(const SchedulerConfig& config);
    explicit Fsrs6Scheduler(
        const Weights& weights,
        double desired_retention = kDefaultDesiredRetention,
        double max_interval_days = kMaxIntervalDays);

    [[nodiscard]] const Weights& weights() const noexcept { return weights_; }
    [[nodiscard]] double desired_retention() const noexcept { return desired_retention_; }
    [[nodiscard]] double max_interval_days() const noexcept { return max_interval_days_; }
    [[nodiscard]] double decay() const noexcept { return decay_; }
    [[nodiscard]] double factor() const noexcept { return factor_; }

    // Core scheduling API
    [[nodiscard]] Card init_card(Grade grade) const;
    [[nodiscard]] Card next_state(const Card& card, double elapsed_days, Grade grade) const;
    [[nodiscard]] double retrievability(const Card& card, double elapsed_days) const;
    [[nodiscard]] double retrievability(double stability, double elapsed_days) const;
    [[nodiscard]] double next_interval(double stability) const;
    [[nodiscard]] double next_interval(double stability, double desired_retention) const;
    [[nodiscard]] int next_interval_rounded_days(double stability) const;
    [[nodiscard]] int next_interval_rounded_days(double stability, double desired_retention) const;

    // Atomic review & 4-grade interval preview helpers
    [[nodiscard]] ReviewResult review(const Card& card, double elapsed_days, Grade grade) const;
    [[nodiscard]] ReviewResult review(
        const Card& card,
        double elapsed_days,
        Grade grade,
        double desired_retention) const;
    [[nodiscard]] PreviewOptions preview_grades(const Card& card, double elapsed_days) const;
    [[nodiscard]] PreviewOptions preview_grades(
        const Card& card,
        double elapsed_days,
        double desired_retention) const;

    // Direct 21-parameter FSRS-6 mathematical primitives
    [[nodiscard]] double initial_stability(Grade grade) const;
    [[nodiscard]] double initial_difficulty(Grade grade, bool clamp = true) const;
    [[nodiscard]] double next_difficulty(double difficulty, Grade grade) const;
    [[nodiscard]] double next_recall_stability(
        double difficulty,
        double stability,
        double retrievability,
        Grade grade) const;
    [[nodiscard]] double next_forget_stability(
        double difficulty,
        double stability,
        double retrievability) const;
    [[nodiscard]] double next_short_term_stability(double stability, Grade grade) const;

private:
    Weights weights_;
    double desired_retention_;
    double max_interval_days_;
    double decay_;
    double factor_;
};

} // namespace silicon_mind::fsrs
