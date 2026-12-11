#include "ipc/graph_handlers.hpp"

#include "fsrs/fsrs6_scheduler.hpp"
#include "fsrs/fsrs_types.hpp"
#include "graph/graph_types.hpp"
#include "storage/profile_store.hpp"
#include "storage/profile_types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace silicon_mind::ipc {

namespace {

constexpr double kMsPerDay = 86'400'000.0;

[[noreturn]] void rethrow_graph_error(const graph::GraphError& ex) {
    if (ex.code() == graph::GraphErrorCode::NodeNotFound) {
        throw IpcError(kNodeNotFound, ex.what());
    }
    throw IpcError(kGraphLoadError, ex.what());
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

std::int64_t resolve_now_ms(const nlohmann::json& params) {
    if (!params.contains("now_ms") || params.at("now_ms").is_null()) {
        return storage::ProfileStore::current_epoch_ms();
    }
    if (!params.at("now_ms").is_number_integer()) {
        throw IpcError(kInvalidParams, "Parameter 'now_ms' must be an integer timestamp in milliseconds");
    }
    return params.at("now_ms").get<std::int64_t>();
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

graph::ProgressSnapshot build_progress_snapshot(
    const storage::ProfileManager& profile_manager,
    std::int64_t now_ms) {
    graph::ProgressSnapshot snapshot;
    snapshot.now_ms = now_ms;

    const auto active = profile_manager.active_profile_progress();
    if (!active.has_value()) {
        // Decision 2: No active profile yet -> valid open-access baseline with null slug and 0.0 mastery.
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

        // Safeguard #1: Only compute live FSRS-6 retrievability for actually reviewed cards
        // with positive finite stability and a recorded last_review_at_ms.
        if (card.reps > 0 &&
            std::isfinite(card.stability) &&
            card.stability > 0.0 &&
            card.last_review_at_ms.has_value()) {
            const double elapsed_ms = static_cast<double>(now_ms - *card.last_review_at_ms);
            const double elapsed_days = std::max(0.0, elapsed_ms / kMsPerDay);
            input.retrievability = scheduler.retrievability(card.stability, elapsed_days);
        }

        snapshot.cards.push_back(std::move(input));
    }

    return snapshot;
}

} // namespace

void register_graph_handlers(
    IpcRouter& router,
    const graph::ComplexityGraph& graph,
    storage::ProfileManager& profile_manager) {
    router.register_method(
        "graph.get_map_state",
        [&graph, &profile_manager](const nlohmann::json& params) -> nlohmann::json {
            require_object_params(params);
            const std::int64_t now_ms = resolve_now_ms(params);

            try {
                const graph::ProgressSnapshot snapshot =
                    build_progress_snapshot(profile_manager, now_ms);
                const graph::MapState state = graph.evaluate_map_state(snapshot);
                return nlohmann::json(state);
            } catch (const graph::GraphError& ex) {
                rethrow_graph_error(ex);
            } catch (const storage::StorageError& ex) {
                rethrow_storage_error(ex);
            }
        });

    router.register_method(
        "node.get_detail",
        [&graph, &profile_manager](const nlohmann::json& params) -> nlohmann::json {
            require_object_params(params);
            const std::string node_id = get_required_non_empty_string(params, "node_id");
            const std::int64_t now_ms = resolve_now_ms(params);

            try {
                const graph::ProgressSnapshot snapshot =
                    build_progress_snapshot(profile_manager, now_ms);
                const graph::NodeDetail detail = graph.evaluate_node_detail(node_id, snapshot);
                return nlohmann::json(detail);
            } catch (const graph::GraphError& ex) {
                rethrow_graph_error(ex);
            } catch (const storage::StorageError& ex) {
                rethrow_storage_error(ex);
            }
        });
}

} // namespace silicon_mind::ipc
