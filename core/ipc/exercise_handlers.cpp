#include "ipc/exercise_handlers.hpp"

#include "fsrs/fsrs6_scheduler.hpp"
#include "fsrs/fsrs_types.hpp"
#include "graph/graph_types.hpp"
#include "storage/profile_store.hpp"
#include "storage/profile_types.hpp"
#include "templates/deterministic_rng.hpp"
#include "templates/template_types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace silicon_mind::ipc {

namespace {

constexpr double kMsPerDay = 86'400'000.0;

[[noreturn]] void rethrow_template_error(const templates::TemplateError& ex) {
    using templates::TemplateErrorCode;
    switch (ex.code()) {
        case TemplateErrorCode::TemplateNotFound:
            throw IpcError(kTemplateNotFound, ex.what());
        case TemplateErrorCode::InvalidSubmission:
            throw IpcError(kInvalidParams, ex.what());
        case TemplateErrorCode::SandboxRequired:
            throw IpcError(kSandboxNotAvailable, ex.what());
        case TemplateErrorCode::IoError:
        case TemplateErrorCode::ParseError:
        case TemplateErrorCode::SchemaError:
        case TemplateErrorCode::DuplicateTemplate:
        case TemplateErrorCode::DanglingNodeReference:
        case TemplateErrorCode::ExpressionError:
            throw IpcError(kInternalError, ex.what());
    }
    throw IpcError(kInternalError, ex.what());
}

[[noreturn]] void rethrow_storage_error(const storage::StorageError& ex) {
    using storage::StorageErrorCode;
    switch (ex.code()) {
        case StorageErrorCode::InvalidArgument:
            throw IpcError(kInvalidParams, ex.what());
        case StorageErrorCode::NotFound:
            throw IpcError(kProfileNotFound, ex.what());
        case StorageErrorCode::AlreadyExists:
            throw IpcError(kProfileAlreadyExists, ex.what());
        case StorageErrorCode::ResetConfirmationRequired:
            throw IpcError(kResetConfirmationRequired, ex.what());
        case StorageErrorCode::NoActiveProfile:
            throw IpcError(kNoActiveProfile, ex.what());
        case StorageErrorCode::DatabaseError:
            throw IpcError(kInternalError, ex.what());
    }
    throw IpcError(kInternalError, ex.what());
}

void require_object_params(const nlohmann::json& params) {
    if (!params.is_object()) {
        throw IpcError(kInvalidParams, "params must be a JSON object");
    }
}

std::string get_required_non_empty_string(const nlohmann::json& params, const char* key) {
    if (!params.contains(key) || !params.at(key).is_string()) {
        throw IpcError(kInvalidParams, std::string("Missing or non-string parameter '") + key + "'");
    }
    std::string value = params.at(key).get<std::string>();
    if (value.empty()) {
        throw IpcError(kInvalidParams, std::string("Parameter '") + key + "' must not be empty");
    }
    return value;
}

// Strict uint64_t seed validation: rejects negative numbers, floats (including 42.0), booleans, strings, etc.
std::uint64_t parse_strict_seed(const nlohmann::json& value) {
    if (value.is_boolean() || value.is_number_float() || !value.is_number_integer()) {
        throw IpcError(kInvalidParams, "Parameter 'seed' must be a non-negative integer");
    }
    if (!value.is_number_unsigned() && value.get<std::int64_t>() < 0) {
        throw IpcError(kInvalidParams, "Parameter 'seed' must be a non-negative integer");
    }
    return value.get<std::uint64_t>();
}

std::uint64_t resolve_optional_seed(const nlohmann::json& params) {
    if (!params.contains("seed") || params.at("seed").is_null()) {
        return templates::DeterministicRng::generate_auto_seed();
    }
    return parse_strict_seed(params.at("seed"));
}

std::uint64_t require_seed(const nlohmann::json& params) {
    if (!params.contains("seed") || params.at("seed").is_null()) {
        throw IpcError(kInvalidParams, "Missing required parameter 'seed'");
    }
    return parse_strict_seed(params.at("seed"));
}

std::optional<fsrs::Grade> parse_optional_grade(const nlohmann::json& params) {
    if (!params.contains("grade") || params.at("grade").is_null()) {
        return std::nullopt;
    }
    const auto& g = params.at("grade");
    if (g.is_boolean() || g.is_number_float() || !g.is_number_integer()) {
        throw IpcError(kInvalidParams, "Parameter 'grade' must be an integer in [1, 4]");
    }
    const std::int64_t val = g.get<std::int64_t>();
    if (val < 1 || val > 4) {
        throw IpcError(kInvalidParams, "Parameter 'grade' must be in [1, 4]");
    }
    return static_cast<fsrs::Grade>(static_cast<int>(val));
}

std::int64_t parse_optional_non_negative_int64(
    const nlohmann::json& params,
    const char* key,
    std::int64_t default_val) {
    if (!params.contains(key) || params.at(key).is_null()) {
        return default_val;
    }
    const auto& v = params.at(key);
    if (v.is_boolean() || v.is_number_float() || !v.is_number_integer()) {
        throw IpcError(kInvalidParams, std::string("Parameter '") + key + "' must be a non-negative integer");
    }
    const std::int64_t parsed = v.get<std::int64_t>();
    if (parsed < 0) {
        throw IpcError(kInvalidParams, std::string("Parameter '") + key + "' must be >= 0");
    }
    return parsed;
}

std::int64_t resolve_now_ms(const nlohmann::json& params) {
    if (!params.contains("now_ms") || params.at("now_ms").is_null()) {
        return storage::ProfileStore::current_epoch_ms();
    }
    const auto& v = params.at("now_ms");
    if (v.is_boolean() || v.is_number_float() || !v.is_number_integer()) {
        throw IpcError(kInvalidParams, "Parameter 'now_ms' must be an integer timestamp in milliseconds");
    }
    return v.get<std::int64_t>();
}

fsrs::Fsrs6Scheduler make_scheduler_for_profile(const storage::ProfileMeta& meta) {
    fsrs::Weights weights = fsrs::kDefaultWeights;
    const auto parsed = nlohmann::json::parse(meta.fsrs_weights_json, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_array() && parsed.size() == fsrs::kWeightCount) {
        fsrs::Weights candidate{};
        bool all_valid = true;
        for (std::size_t i = 0; i < fsrs::kWeightCount; ++i) {
            if (!parsed[i].is_number()) {
                all_valid = false;
                break;
            }
            const double val = parsed[i].get<double>();
            if (!std::isfinite(val)) {
                all_valid = false;
                break;
            }
            candidate[i] = val;
        }
        if (all_valid) {
            weights = candidate;
        }
    }

    double retention = fsrs::kDefaultDesiredRetention;
    if (std::isfinite(meta.desired_retention)) {
        retention = std::clamp(
            meta.desired_retention,
            fsrs::kMinDesiredRetention,
            fsrs::kMaxDesiredRetention);
    }

    try {
        return fsrs::Fsrs6Scheduler(weights, retention);
    } catch (...) {
        return fsrs::Fsrs6Scheduler();
    }
}

double compute_updated_mastery(double current_mastery, bool correct, fsrs::Grade grade) {
    const double m = std::isfinite(current_mastery) ? std::clamp(current_mastery, 0.0, 1.0) : 0.0;
    if (!correct) {
        return std::clamp(m * 0.75, 0.0, 1.0);
    }
    double alpha = 0.35;
    switch (grade) {
        case fsrs::Grade::Again:
            alpha = 0.15;
            break;
        case fsrs::Grade::Hard:
            alpha = 0.22;
            break;
        case fsrs::Grade::Good:
            alpha = 0.35;
            break;
        case fsrs::Grade::Easy:
            alpha = 0.42;
            break;
    }
    return std::clamp(m + alpha * (1.0 - m), 0.0, 1.0);
}

graph::ProgressSnapshot build_graph_snapshot(
    const storage::ProfileManager& profile_manager,
    std::int64_t now_ms) {
    graph::ProgressSnapshot snapshot;
    snapshot.now_ms = now_ms;

    const auto active = profile_manager.active_profile_progress();
    if (!active.has_value()) {
        return snapshot;
    }

    snapshot.active_profile_slug = active->meta.profile_slug;
    const fsrs::Fsrs6Scheduler scheduler = make_scheduler_for_profile(active->meta);

    snapshot.node_progress.reserve(active->node_progress.size());
    for (const auto& np : active->node_progress) {
        graph::NodeProgressInput input;
        input.node_id = np.node_id;
        input.mastery = np.mastery;
        input.attempts = np.attempts;
        input.correct_attempts = np.correct_attempts;
        input.primer_completed = np.primer_completed;
        input.last_practiced_at_ms = np.last_practiced_at_ms;
        snapshot.node_progress.insert_or_assign(np.node_id, std::move(input));
    }

    snapshot.cards.reserve(active->fsrs_cards.size());
    for (const auto& card : active->fsrs_cards) {
        graph::CardScheduleInput input;
        input.card_id = card.card_id;
        input.node_id = card.node_id;
        input.template_id = card.template_id;
        input.state = card.state;
        input.difficulty = card.difficulty;
        input.stability = card.stability;
        input.reps = card.reps;
        input.lapses = card.lapses;
        input.last_review_at_ms = card.last_review_at_ms;
        input.due_at_ms = card.due_at_ms;

        if (card.reps > 0 &&
            std::isfinite(card.stability) &&
            card.stability > 0.0 &&
            card.last_review_at_ms.has_value()) {
            const double elapsed_days =
                std::max(0.0, static_cast<double>(now_ms - *card.last_review_at_ms) / kMsPerDay);
            input.retrievability = scheduler.retrievability(card.stability, elapsed_days);
        }
        snapshot.cards.push_back(std::move(input));
    }

    return snapshot;
}

} // namespace

void register_exercise_handlers(
    IpcRouter& router,
    const templates::TemplateEngine& template_engine,
    const graph::ComplexityGraph& graph,
    storage::ProfileManager& profile_manager) {
    router.register_method(
        "exercise.instantiate",
        [&template_engine](const nlohmann::json& params) -> nlohmann::json {
            require_object_params(params);
            const std::string template_id = get_required_non_empty_string(params, "template_id");
            const std::uint64_t seed = resolve_optional_seed(params);

            try {
                const templates::InstantiatedExercise ex =
                    template_engine.instantiate(template_id, seed);
                return nlohmann::json(ex);
            } catch (const templates::TemplateError& ex) {
                rethrow_template_error(ex);
            }
        });

    router.register_method(
        "exercise.submit",
        [&template_engine, &graph, &profile_manager](const nlohmann::json& params) -> nlohmann::json {
            require_object_params(params);
            const std::string template_id = get_required_non_empty_string(params, "template_id");
            const std::uint64_t seed = require_seed(params);
            if (!params.contains("response") || !params.at("response").is_object()) {
                throw IpcError(kInvalidParams, "Missing or non-object parameter 'response'");
            }
            const auto requested_grade = parse_optional_grade(params);
            (void)parse_optional_non_negative_int64(params, "hints_used", 0);
            const std::int64_t duration_ms = parse_optional_non_negative_int64(params, "duration_ms", 0);
            const std::int64_t now_ms = resolve_now_ms(params);

            // Require an active profile before grading/persisting
            if (!profile_manager.active_profile_slug().has_value()) {
                throw IpcError(kNoActiveProfile, "No active profile selected");
            }

            templates::GradeResult graded;
            try {
                graded = template_engine.grade(template_id, seed, params.at("response"));
            } catch (const templates::TemplateError& ex) {
                rethrow_template_error(ex);
            }

            // Safeguard #1: Force grade = 1 (Again) when incorrect even if caller passed a higher grade;
            // default to 3 (Good) when correct and grade is omitted.
            const fsrs::Grade effective_grade = graded.correct
                ? requested_grade.value_or(fsrs::Grade::Good)
                : fsrs::Grade::Again;

            const std::string card_id = graded.node_id + "::" + graded.template_id;
            double mastery_before = 0.0;
            double retrievability_before = 0.0;

            storage::ReviewCommitResult committed;
            try {
                committed = profile_manager.commit_active_review(
                    graded.node_id,
                    card_id,
                    [&](const storage::ActiveReviewContext& ctx) -> storage::ReviewCommitInput {
                        const fsrs::Fsrs6Scheduler scheduler = make_scheduler_for_profile(ctx.meta);

                        fsrs::Card current_card{};
                        double elapsed_days = 0.0;
                        double difficulty_before = 0.0;
                        double stability_before = 0.0;

                        if (ctx.fsrs_card.has_value() && ctx.fsrs_card->reps > 0) {
                            current_card.state = static_cast<fsrs::CardState>(ctx.fsrs_card->state);
                            current_card.difficulty = ctx.fsrs_card->difficulty;
                            current_card.stability = ctx.fsrs_card->stability;
                            current_card.reps = ctx.fsrs_card->reps;
                            current_card.lapses = ctx.fsrs_card->lapses;
                            difficulty_before = current_card.difficulty;
                            stability_before = current_card.stability;

                            if (ctx.fsrs_card->last_review_at_ms.has_value()) {
                                const double delta_ms =
                                    static_cast<double>(now_ms - *ctx.fsrs_card->last_review_at_ms);
                                elapsed_days = std::max(0.0, delta_ms / kMsPerDay);
                            }
                        }

                        const fsrs::ReviewResult review_res =
                            scheduler.review(current_card, elapsed_days, effective_grade);
                        retrievability_before = review_res.retrievability;

                        storage::NodeProgress updated_progress;
                        if (ctx.node_progress.has_value()) {
                            updated_progress = *ctx.node_progress;
                        } else {
                            updated_progress.node_id = graded.node_id;
                        }
                        mastery_before = updated_progress.mastery;
                        updated_progress.attempts += 1;
                        if (graded.correct) {
                            updated_progress.correct_attempts += 1;
                        }
                        updated_progress.mastery = compute_updated_mastery(
                            updated_progress.mastery,
                            graded.correct,
                            effective_grade);
                        updated_progress.last_practiced_at_ms = now_ms;
                        updated_progress.updated_at_ms = now_ms;

                        storage::FsrsCardRecord updated_card;
                        updated_card.card_id = card_id;
                        updated_card.node_id = graded.node_id;
                        updated_card.template_id = graded.template_id;
                        updated_card.state = static_cast<int>(review_res.card.state);
                        updated_card.difficulty = review_res.card.difficulty;
                        updated_card.stability = review_res.card.stability;
                        updated_card.reps = review_res.card.reps;
                        updated_card.lapses = review_res.card.lapses;
                        updated_card.last_review_at_ms = now_ms;
                        const std::int64_t scheduled_ms = std::max<std::int64_t>(
                            0,
                            static_cast<std::int64_t>(std::llround(review_res.scheduled_days * kMsPerDay)));
                        updated_card.due_at_ms = now_ms + scheduled_ms;
                        updated_card.updated_at_ms = now_ms;

                        storage::ReviewLogRecord log_record;
                        log_record.card_id = card_id;
                        log_record.node_id = graded.node_id;
                        log_record.template_id = graded.template_id;
                        log_record.seed = static_cast<std::int64_t>(seed);
                        log_record.grade = fsrs::to_int(effective_grade);
                        log_record.elapsed_days = elapsed_days;
                        log_record.scheduled_days = review_res.scheduled_days;
                        log_record.difficulty_before = difficulty_before;
                        log_record.stability_before = stability_before;
                        log_record.difficulty_after = review_res.card.difficulty;
                        log_record.stability_after = review_res.card.stability;
                        log_record.duration_ms = duration_ms;
                        log_record.reviewed_at_ms = now_ms;

                        storage::ReviewCommitInput commit_in;
                        commit_in.node_progress = std::move(updated_progress);
                        commit_in.fsrs_card = std::move(updated_card);
                        commit_in.review_log = std::move(log_record);
                        commit_in.updated_at_ms = now_ms;
                        return commit_in;
                    });
            } catch (const storage::StorageError& ex) {
                rethrow_storage_error(ex);
            }

            // Re-evaluate updated map/node glow via ComplexityGraph
            const graph::ProgressSnapshot map_snapshot = build_graph_snapshot(profile_manager, now_ms);
            const graph::MapState updated_map = graph.evaluate_map_state(map_snapshot);

            double node_glow = committed.node_progress.mastery;
            int node_tier = 0;
            double tier_illumination = 0.0;
            for (const auto& n : updated_map.nodes) {
                if (n.id == graded.node_id) {
                    node_glow = n.glow;
                    node_tier = n.tier;
                    break;
                }
            }
            for (const auto& t : updated_map.tiers) {
                if (t.tier == node_tier) {
                    tier_illumination = t.illumination;
                    break;
                }
            }

            std::string audio_cue = "incorrect_thud";
            if (graded.correct) {
                const bool crossed_mastery =
                    mastery_before < graph::kPrereqMasteryThreshold &&
                    committed.node_progress.mastery >= graph::kPrereqMasteryThreshold;
                audio_cue = crossed_mastery ? "mastery_chime" : "correct_chime";
            }

            return nlohmann::json{
                {"template_id", graded.template_id},
                {"node_id", graded.node_id},
                {"seed", seed},
                {"mode", std::string(templates::to_string(graded.mode))},
                {"correct", graded.correct},
                {"feedback", graded.feedback},
                {"solution_explanation_md", graded.solution_explanation_md},
                {"details", graded.details},
                {"grade", fsrs::to_int(effective_grade)},
                {"retrievability_before", retrievability_before},
                {"audio_cue", audio_cue},
                {"fsrs_card", committed.fsrs_card},
                {"review_log", committed.review_log},
                {"node_progress", committed.node_progress},
                {"updated_map_glow", {
                    {"node_id", graded.node_id},
                    {"mastery", committed.node_progress.mastery},
                    {"glow", node_glow},
                    {"tier", node_tier},
                    {"tier_illumination", tier_illumination},
                    {"overall_mastery", updated_map.summary.overall_mastery},
                    {"overall_illumination", updated_map.summary.overall_illumination},
                    {"summary", updated_map.summary},
                }},
                {"initial_snapshot", graded.initial_snapshot.has_value()
                    ? *graded.initial_snapshot
                    : nlohmann::json(nullptr)},
                {"reveal_steps", graded.reveal_steps},
                {"systems_lens_snapshot", graded.systems_lens_snapshot.has_value()
                    ? *graded.systems_lens_snapshot
                    : nlohmann::json(nullptr)},
            };
        });
}

} // namespace silicon_mind::ipc
