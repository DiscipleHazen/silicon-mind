#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "fsrs/fsrs6_scheduler.hpp"
#include "fsrs/fsrs_types.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

using Catch::Approx;
using silicon_mind::fsrs::Card;
using silicon_mind::fsrs::CardState;
using silicon_mind::fsrs::Fsrs6Scheduler;
using silicon_mind::fsrs::Grade;
using silicon_mind::fsrs::PreviewOptions;
using silicon_mind::fsrs::ReviewResult;
using silicon_mind::fsrs::SchedulerConfig;
using silicon_mind::fsrs::Weights;
using silicon_mind::fsrs::clamp_desired_retention;
using silicon_mind::fsrs::grade_from_int;
using silicon_mind::fsrs::kDefaultDesiredRetention;
using silicon_mind::fsrs::kDefaultWeights;
using silicon_mind::fsrs::kMaxDesiredRetention;
using silicon_mind::fsrs::kMaxDifficulty;
using silicon_mind::fsrs::kMaxIntervalDays;
using silicon_mind::fsrs::kMaxStability;
using silicon_mind::fsrs::kMinDesiredRetention;
using silicon_mind::fsrs::kMinDifficulty;
using silicon_mind::fsrs::kMinStability;

TEST_CASE("Fsrs6Scheduler default weights and trainable w[20] forgetting curve", "[fsrs][fsrs6][curve]") {
    const Fsrs6Scheduler scheduler;

    REQUIRE(scheduler.weights().size() == 21);
    REQUIRE(scheduler.weights() == kDefaultWeights);
    REQUIRE(scheduler.desired_retention() == Approx(0.90).margin(1e-12));
    REQUIRE(scheduler.decay() == Approx(-0.1542).margin(1e-12));
    REQUIRE(scheduler.factor() == Approx(0.9803464944).margin(1e-7));

    SECTION("R(0, S) == 1.0, R(S, S) == 0.90, and R decays monotonically with elapsed days") {
        const double stability = 12.5;
        REQUIRE(scheduler.retrievability(stability, 0.0) == Approx(1.0).margin(1e-12));
        REQUIRE(scheduler.retrievability(stability, stability) == Approx(0.90).margin(1e-9));

        const double r1 = scheduler.retrievability(stability, 1.0);
        const double r5 = scheduler.retrievability(stability, 5.0);
        const double r12 = scheduler.retrievability(stability, stability);
        const double r40 = scheduler.retrievability(stability, 40.0);
        const double r400 = scheduler.retrievability(stability, 400.0);

        REQUIRE(r1 < 1.0);
        REQUIRE(r5 < r1);
        REQUIRE(r12 < r5);
        REQUIRE(r40 < r12);
        REQUIRE(r400 < r40);
        REQUIRE(r400 > 0.0);
    }

    SECTION("New or zero-stability cards have retrievability 0.0") {
        const Card new_card{};
        REQUIRE(scheduler.retrievability(new_card, 0.0) == 0.0);
        REQUIRE(scheduler.retrievability(new_card, 10.0) == 0.0);
        REQUIRE(scheduler.retrievability(0.0, 5.0) == 0.0);
    }

    SECTION("Custom w[20] decay values preserve R(S, S) == 0.90 and reshape tail decay") {
        const std::array<double, 4> decays = {0.10, 0.1542, 0.35, 0.80};
        double prev_tail_r = 1.0;

        for (double w20 : decays) {
            Weights custom = kDefaultWeights;
            custom[20] = w20;
            const Fsrs6Scheduler custom_scheduler(custom);

            REQUIRE(custom_scheduler.decay() == Approx(-w20).margin(1e-12));
            REQUIRE(custom_scheduler.retrievability(10.0, 10.0) == Approx(0.90).margin(1e-9));
            REQUIRE(custom_scheduler.next_interval(10.0, 0.90) == Approx(10.0).margin(1e-9));

            // Larger w[20] approaches exponential decay and drops faster beyond t = S
            const double tail_r = custom_scheduler.retrievability(10.0, 50.0);
            REQUIRE(tail_r < prev_tail_r);
            prev_tail_r = tail_r;
        }
    }
}

TEST_CASE("Fsrs6Scheduler matches FSRS-6 reference test vectors within 1e-4", "[fsrs][fsrs6][vectors]") {
    const Fsrs6Scheduler scheduler;

    SECTION("Initial card states for all 4 ratings") {
        const Card again = scheduler.init_card(Grade::Again);
        REQUIRE(again.state == CardState::Learning);
        REQUIRE(again.reps == 1);
        REQUIRE(again.lapses == 0);
        REQUIRE(again.stability == Approx(0.212000).margin(1e-4));
        REQUIRE(again.difficulty == Approx(6.413300).margin(1e-4));

        const Card hard = scheduler.init_card(Grade::Hard);
        REQUIRE(hard.state == CardState::Review);
        REQUIRE(hard.reps == 1);
        REQUIRE(hard.lapses == 0);
        REQUIRE(hard.stability == Approx(1.293100).margin(1e-4));
        REQUIRE(hard.difficulty == Approx(5.112171).margin(1e-4));

        const Card good = scheduler.init_card(Grade::Good);
        REQUIRE(good.state == CardState::Review);
        REQUIRE(good.reps == 1);
        REQUIRE(good.lapses == 0);
        REQUIRE(good.stability == Approx(2.306500).margin(1e-4));
        REQUIRE(good.difficulty == Approx(2.118104).margin(1e-4));

        const Card easy = scheduler.init_card(Grade::Easy);
        REQUIRE(easy.state == CardState::Review);
        REQUIRE(easy.reps == 1);
        REQUIRE(easy.lapses == 0);
        REQUIRE(easy.stability == Approx(8.295600).margin(1e-4));
        REQUIRE(easy.difficulty == Approx(1.000000).margin(1e-4));
        REQUIRE(scheduler.initial_difficulty(Grade::Easy, false) == Approx(-4.771631).margin(1e-4));
    }

    SECTION("Multi-step sequence exercising recall, hard, easy, lapse, and same-day review") {
        Card card{};

        // Initial review: Good
        const ReviewResult step0 = scheduler.review(card, 0.0, Grade::Good);
        REQUIRE(step0.retrievability == 0.0);
        REQUIRE(step0.card.stability == Approx(2.306500).margin(1e-4));
        REQUIRE(step0.card.difficulty == Approx(2.118104).margin(1e-4));
        REQUIRE(step0.scheduled_days == Approx(2.306500).margin(1e-4));
        card = step0.card;

        // Step 1: +2.0 days, Good
        const ReviewResult step1 = scheduler.review(card, 2.0, Grade::Good);
        REQUIRE(step1.retrievability == Approx(0.90949326).margin(1e-4));
        REQUIRE(step1.card.stability == Approx(10.96433234).margin(1e-4));
        REQUIRE(step1.card.difficulty == Approx(2.11121424).margin(1e-4));
        REQUIRE(step1.card.reps == 2);
        REQUIRE(step1.card.lapses == 0);
        REQUIRE(step1.card.state == CardState::Review);
        card = step1.card;

        // Step 2: +7.0 days, Hard
        const ReviewResult step2 = scheduler.review(card, 7.0, Grade::Hard);
        REQUIRE(step2.retrievability == Approx(0.92779044).margin(1e-4));
        REQUIRE(step2.card.stability == Approx(26.09513741).margin(1e-4));
        REQUIRE(step2.card.difficulty == Approx(4.74828476).margin(1e-4));
        REQUIRE(step2.card.reps == 3);
        REQUIRE(step2.card.lapses == 0);
        card = step2.card;

        // Step 3: +15.0 days, Easy
        const ReviewResult step3 = scheduler.review(card, 15.0, Grade::Easy);
        REQUIRE(step3.retrievability == Approx(0.93340289).margin(1e-4));
        REQUIRE(step3.card.stability == Approx(88.91416637).margin(1e-4));
        REQUIRE(step3.card.difficulty == Approx(2.97863463).margin(1e-4));
        REQUIRE(step3.card.reps == 4);
        REQUIRE(step3.card.lapses == 0);
        card = step3.card;

        // Step 4: +50.0 days, Again (lapse)
        const ReviewResult step4 = scheduler.review(card, 50.0, Grade::Again);
        REQUIRE(step4.retrievability == Approx(0.93453425).margin(1e-4));
        REQUIRE(step4.card.stability == Approx(3.49779925).margin(1e-4));
        REQUIRE(step4.card.difficulty == Approx(7.67735332).margin(1e-4));
        REQUIRE(step4.card.reps == 5);
        REQUIRE(step4.card.lapses == 1);
        REQUIRE(step4.card.state == CardState::Relearning);
        card = step4.card;

        // Step 5: +0.0 days (same-day review), Good -> retrievability populated as 1.0
        const ReviewResult step5 = scheduler.review(card, 0.0, Grade::Good);
        REQUIRE(step5.retrievability == Approx(1.0).margin(1e-9));
        REQUIRE(step5.card.stability == Approx(3.49779925).margin(1e-4));
        REQUIRE(step5.card.difficulty == Approx(7.66490433).margin(1e-4));
        REQUIRE(step5.card.reps == 6);
        REQUIRE(step5.card.lapses == 1);
        REQUIRE(step5.card.state == CardState::Review);
        card = step5.card;

        // Step 6: +2.0 days, Good
        const ReviewResult step6 = scheduler.review(card, 2.0, Grade::Good);
        REQUIRE(step6.retrievability == Approx(0.93367678).margin(1e-4));
        REQUIRE(step6.card.stability == Approx(6.83579719).margin(1e-4));
        REQUIRE(step6.card.difficulty == Approx(7.65246780).margin(1e-4));
        REQUIRE(step6.card.reps == 7);
        REQUIRE(step6.card.lapses == 1);
        REQUIRE(step6.card.state == CardState::Review);
    }
}

TEST_CASE("Fsrs6Scheduler preserves interval and stability monotonicity (Again < Hard < Good < Easy)",
          "[fsrs][fsrs6][monotonicity]") {
    const Fsrs6Scheduler scheduler;

    SECTION("New card preview") {
        const PreviewOptions p = scheduler.preview_grades(Card{}, 0.0);
        REQUIRE(p.again.scheduled_days < p.hard.scheduled_days);
        REQUIRE(p.hard.scheduled_days < p.good.scheduled_days);
        REQUIRE(p.good.scheduled_days < p.easy.scheduled_days);

        REQUIRE(p.again.card.difficulty > p.hard.card.difficulty);
        REQUIRE(p.hard.card.difficulty > p.good.card.difficulty);
        REQUIRE(p.good.card.difficulty > p.easy.card.difficulty);
    }

    SECTION("Long-term review across early, on-time, and overdue intervals") {
        const Card reviewed = scheduler.next_state(scheduler.init_card(Grade::Good), 2.0, Grade::Good);
        const std::array<double, 3> elapsed_cases = {1.0, reviewed.stability, reviewed.stability * 3.0};

        for (double elapsed : elapsed_cases) {
            const PreviewOptions p = scheduler.preview_grades(reviewed, elapsed);
            REQUIRE(p.again.card.stability < reviewed.stability);
            REQUIRE(p.hard.card.stability > reviewed.stability);
            REQUIRE(p.good.card.stability > p.hard.card.stability);
            REQUIRE(p.easy.card.stability > p.good.card.stability);

            REQUIRE(p.again.scheduled_days < p.hard.scheduled_days);
            REQUIRE(p.hard.scheduled_days < p.good.scheduled_days);
            REQUIRE(p.good.scheduled_days < p.easy.scheduled_days);

            REQUIRE(p.again.card.difficulty > p.hard.card.difficulty);
            REQUIRE(p.hard.card.difficulty > p.good.card.difficulty);
            REQUIRE(p.good.card.difficulty > p.easy.card.difficulty);
        }
    }

    SECTION("Same-day short-term reviews across small, medium, and mature stabilities") {
        const std::array<double, 3> stabilities = {0.212, 2.3065, 50.0};
        const std::array<double, 2> elapsed_cases = {0.0, 0.25};

        for (double s : stabilities) {
            Card card{};
            card.state = CardState::Review;
            card.stability = s;
            card.difficulty = 5.0;
            card.reps = 3;

            for (double elapsed : elapsed_cases) {
                const PreviewOptions p = scheduler.preview_grades(card, elapsed);
                REQUIRE(p.again.card.stability < p.hard.card.stability);
                REQUIRE(p.hard.card.stability < p.good.card.stability);
                REQUIRE(p.good.card.stability < p.easy.card.stability);

                REQUIRE(p.again.scheduled_days < p.hard.scheduled_days);
                REQUIRE(p.hard.scheduled_days < p.good.scheduled_days);
                REQUIRE(p.good.scheduled_days < p.easy.scheduled_days);

                // Good and Easy same-day reviews must never decrease stability
                REQUIRE(p.good.card.stability >= s);
                REQUIRE(p.easy.card.stability > s);
            }
        }
    }
}

TEST_CASE("Fsrs6Scheduler same-day review behavior, boundary, and clock skew", "[fsrs][fsrs6][same-day]") {
    const Fsrs6Scheduler scheduler;
    const Card card = scheduler.init_card(Grade::Good); // S = 2.3065, D = 2.118104

    SECTION("Same-day review() populates actual retrievability rather than 0.0") {
        const ReviewResult at_zero = scheduler.review(card, 0.0, Grade::Good);
        REQUIRE(at_zero.retrievability == Approx(1.0).margin(1e-12));

        const double expected_r_6h = scheduler.retrievability(card, 0.25);
        const ReviewResult at_6h = scheduler.review(card, 0.25, Grade::Good);
        REQUIRE(expected_r_6h > 0.90);
        REQUIRE(expected_r_6h < 1.0);
        REQUIRE(at_6h.retrievability == Approx(expected_r_6h).margin(1e-12));
    }

    SECTION("Large stability short-term Good review clamps stability increment >= 1.0") {
        const double s_large = 100.0;
        const double next_s_good = scheduler.next_short_term_stability(s_large, Grade::Good);
        const double next_s_easy = scheduler.next_short_term_stability(s_large, Grade::Easy);
        const double next_s_again = scheduler.next_short_term_stability(s_large, Grade::Again);

        REQUIRE(next_s_good == Approx(s_large).margin(1e-9));
        REQUIRE(next_s_easy > s_large);
        REQUIRE(next_s_again < s_large);
    }

    SECTION("elapsed_days < 1.0 uses short-term path and elapsed_days >= 1.0 uses long-term path") {
        const Card short_term = scheduler.next_state(card, 0.999, Grade::Good);
        const Card long_term = scheduler.next_state(card, 1.0, Grade::Good);

        REQUIRE(short_term.stability == Approx(scheduler.next_short_term_stability(card.stability, Grade::Good)).margin(1e-9));
        const double r_at_1d = scheduler.retrievability(card, 1.0);
        REQUIRE(long_term.stability == Approx(scheduler.next_recall_stability(card.difficulty, card.stability, r_at_1d, Grade::Good)).margin(1e-9));
        REQUIRE(long_term.stability > short_term.stability);
    }

    SECTION("Negative elapsed_days (clock skew) clamps safely to 0.0") {
        const ReviewResult neg = scheduler.review(card, -0.5, Grade::Hard);
        const ReviewResult zero = scheduler.review(card, 0.0, Grade::Hard);

        REQUIRE(neg.retrievability == Approx(1.0).margin(1e-12));
        REQUIRE(neg.card.stability == Approx(zero.card.stability).margin(1e-12));
        REQUIRE(neg.card.difficulty == Approx(zero.card.difficulty).margin(1e-12));
        REQUIRE(neg.scheduled_days == Approx(zero.scheduled_days).margin(1e-12));
    }
}

TEST_CASE("Fsrs6Scheduler custom desired retention scaling, clamping, and rounded intervals",
          "[fsrs][fsrs6][retention]") {
    const Fsrs6Scheduler scheduler;
    const double stability = 20.0;

    SECTION("next_interval(S, r) is exact inverse of retrievability(S, t)") {
        const std::array<double, 6> retentions = {0.70, 0.80, 0.85, 0.90, 0.95, 0.97};
        double prev_interval = std::numeric_limits<double>::infinity();

        for (double r : retentions) {
            const double interval = scheduler.next_interval(stability, r);
            REQUIRE(interval > 0.0);
            REQUIRE(interval < prev_interval);
            REQUIRE(scheduler.retrievability(stability, interval) == Approx(r).margin(1e-9));
            prev_interval = interval;
        }
        REQUIRE(scheduler.next_interval(stability, 0.90) == Approx(stability).margin(1e-9));
    }

    SECTION("Out-of-range desired_retention clamps to [0.70, 0.97]") {
        REQUIRE(clamp_desired_retention(0.50) == Approx(kMinDesiredRetention));
        REQUIRE(clamp_desired_retention(0.999) == Approx(kMaxDesiredRetention));

        REQUIRE(scheduler.next_interval(stability, 0.40) == Approx(scheduler.next_interval(stability, 0.70)).margin(1e-12));
        REQUIRE(scheduler.next_interval(stability, 0.995) == Approx(scheduler.next_interval(stability, 0.97)).margin(1e-12));

        const Fsrs6Scheduler low_cfg(kDefaultWeights, 0.50);
        const Fsrs6Scheduler high_cfg(kDefaultWeights, 0.99);
        REQUIRE(low_cfg.desired_retention() == Approx(0.70));
        REQUIRE(high_cfg.desired_retention() == Approx(0.97));
    }

    SECTION("next_interval_rounded_days clamps std::lround to [1, floor(max_interval_days)]") {
        // Sub-day stability rounds up to floor of 1 day
        REQUIRE(scheduler.next_interval_rounded_days(0.212, 0.90) == 1);
        REQUIRE(scheduler.next_interval_rounded_days(1.2931, 0.90) == 1);
        REQUIRE(scheduler.next_interval_rounded_days(2.3065, 0.90) == 2);
        REQUIRE(scheduler.next_interval_rounded_days(8.2956, 0.90) == 8);

        // Fractional max_interval_days caps rounded interval at floor(max_interval_days)
        const Fsrs6Scheduler capped(kDefaultWeights, 0.90, 10.7);
        REQUIRE(capped.next_interval(500.0, 0.90) == Approx(10.7).margin(1e-12));
        REQUIRE(capped.next_interval_rounded_days(500.0, 0.90) == 10);
    }
}

TEST_CASE("Fsrs6Scheduler numerical stability, bounds clamping, and overflow resilience",
          "[fsrs][fsrs6][stability]") {
    const Fsrs6Scheduler scheduler;

    SECTION("200 consecutive Again lapses keep D in [1, 10], S >= S_min, and all outputs finite") {
        Card card = scheduler.init_card(Grade::Good);
        for (int i = 0; i < 200; ++i) {
            const ReviewResult res = scheduler.review(card, std::max(1.0, card.stability), Grade::Again);
            card = res.card;
            REQUIRE(std::isfinite(card.difficulty));
            REQUIRE(std::isfinite(card.stability));
            REQUIRE(std::isfinite(res.retrievability));
            REQUIRE(std::isfinite(res.scheduled_days));
            REQUIRE(card.difficulty >= kMinDifficulty);
            REQUIRE(card.difficulty <= kMaxDifficulty);
            REQUIRE(card.stability >= kMinStability);
            REQUIRE(card.stability <= kMaxStability);
        }
        // With linear damping + mean reversion (w[7]=0.001), repeated Again converges to fixed point D* ≈ 9.977996
        REQUIRE(card.difficulty == Approx(9.9779957082).margin(1e-6));

        // Explicit upper-bound clamping to kMaxDifficulty (10.0) when un-reverted delta exceeds 10
        Weights high_d = kDefaultWeights;
        high_d[4] = 15.0;
        high_d[6] = 10.0;
        high_d[7] = 0.0;
        const Fsrs6Scheduler high_d_scheduler(high_d);
        REQUIRE(high_d_scheduler.init_card(Grade::Again).difficulty == Approx(kMaxDifficulty).margin(1e-12));
        REQUIRE(high_d_scheduler.next_difficulty(9.5, Grade::Again) == Approx(kMaxDifficulty).margin(1e-12));
    }

    SECTION("200 consecutive Easy reviews saturate cleanly at S_max without Inf or NaN") {
        Card card = scheduler.init_card(Grade::Easy);
        for (int i = 0; i < 200; ++i) {
            const double elapsed = std::max(1.0, scheduler.next_interval(card.stability));
            const ReviewResult res = scheduler.review(card, elapsed, Grade::Easy);
            card = res.card;
            REQUIRE(std::isfinite(card.difficulty));
            REQUIRE(std::isfinite(card.stability));
            REQUIRE(std::isfinite(res.retrievability));
            REQUIRE(std::isfinite(res.scheduled_days));
            REQUIRE(card.difficulty >= kMinDifficulty);
            REQUIRE(card.difficulty <= kMaxDifficulty);
            REQUIRE(card.stability >= kMinStability);
            REQUIRE(card.stability <= kMaxStability);
            REQUIRE(res.scheduled_days <= kMaxIntervalDays);
        }
        REQUIRE(card.difficulty == Approx(kMinDifficulty).margin(1e-9));
        REQUIRE(card.stability == Approx(kMaxStability).margin(1e-9));
    }

    SECTION("Post-lapse upper cap prevents stability increase on Again even at tiny stability") {
        const double s = 0.5;
        const double s_after = scheduler.next_forget_stability(2.0, s, 0.2);
        const double expected_cap = s / std::exp(kDefaultWeights[17] * kDefaultWeights[18]);
        REQUIRE(s_after <= expected_cap + 1e-12);
        REQUIRE(s_after < s);
        REQUIRE(s_after >= kMinStability);
    }

    SECTION("Intermediate +Inf overflow in stability formulas clamps cleanly to kMaxStability") {
        Weights huge = kDefaultWeights;
        huge[8] = 1000.0;   // exp(1000) -> +Inf in recall stability
        huge[17] = 1000.0;  // exp(1000 * ...) -> +Inf in short-term Easy stability
        const Fsrs6Scheduler extreme(huge);

        const double recall_s = extreme.next_recall_stability(5.0, 10.0, 0.5, Grade::Good);
        REQUIRE(std::isfinite(recall_s));
        REQUIRE(recall_s == Approx(kMaxStability));

        const double short_s = extreme.next_short_term_stability(10.0, Grade::Easy);
        REQUIRE(std::isfinite(short_s));
        REQUIRE(short_s == Approx(kMaxStability));

        // Recall with R == 1.0 avoids Inf * 0.0 == NaN
        const double recall_r1 = extreme.next_recall_stability(5.0, 10.0, 1.0, Grade::Good);
        REQUIRE(std::isfinite(recall_r1));
        REQUIRE(recall_r1 == Approx(10.0));
    }

    SECTION("Extreme elapsed_days remains finite") {
        const Card card = scheduler.init_card(Grade::Good);
        const ReviewResult res = scheduler.review(card, 1e7, Grade::Good);
        REQUIRE(std::isfinite(res.retrievability));
        REQUIRE(res.retrievability >= 0.0);
        REQUIRE(res.retrievability <= 1.0);
        REQUIRE(std::isfinite(res.card.stability));
        REQUIRE(std::isfinite(res.card.difficulty));
        REQUIRE(std::isfinite(res.scheduled_days));
    }
}

TEST_CASE("Fsrs6Scheduler rejects invalid weights, grades, and non-finite inputs",
          "[fsrs][fsrs6][validation]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    REQUIRE_THROWS_AS(grade_from_int(0), std::invalid_argument);
    REQUIRE_THROWS_AS(grade_from_int(5), std::invalid_argument);
    REQUIRE(grade_from_int(1) == Grade::Again);
    REQUIRE(grade_from_int(4) == Grade::Easy);

    {
        Weights bad = kDefaultWeights;
        bad[10] = nan;
        REQUIRE_THROWS_AS(Fsrs6Scheduler(bad), std::invalid_argument);
    }
    {
        Weights bad = kDefaultWeights;
        bad[0] = 0.0;
        REQUIRE_THROWS_AS(Fsrs6Scheduler(bad), std::invalid_argument);
    }
    {
        Weights bad = kDefaultWeights;
        bad[20] = 0.0;
        REQUIRE_THROWS_AS(Fsrs6Scheduler(bad), std::invalid_argument);
    }
    {
        Weights bad = kDefaultWeights;
        bad[20] = -0.15;
        REQUIRE_THROWS_AS(Fsrs6Scheduler(bad), std::invalid_argument);
    }

    REQUIRE_THROWS_AS(Fsrs6Scheduler(kDefaultWeights, nan), std::invalid_argument);
    REQUIRE_THROWS_AS(Fsrs6Scheduler(kDefaultWeights, inf), std::invalid_argument);
    REQUIRE_THROWS_AS(Fsrs6Scheduler(kDefaultWeights, 0.90, 0.5), std::invalid_argument);

    const Fsrs6Scheduler scheduler;
    const Card card = scheduler.init_card(Grade::Good);
    REQUIRE_THROWS_AS(scheduler.init_card(static_cast<Grade>(0)), std::invalid_argument);
    REQUIRE_THROWS_AS(scheduler.next_state(card, nan, Grade::Good), std::invalid_argument);
    REQUIRE_THROWS_AS(scheduler.next_state(card, inf, Grade::Good), std::invalid_argument);
    REQUIRE_THROWS_AS(scheduler.next_interval(nan, 0.90), std::invalid_argument);
    REQUIRE_THROWS_AS(scheduler.next_interval(10.0, nan), std::invalid_argument);
    REQUIRE_THROWS_AS(scheduler.next_recall_stability(5.0, 10.0, 0.9, Grade::Again), std::invalid_argument);
}
