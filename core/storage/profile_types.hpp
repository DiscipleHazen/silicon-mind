#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace silicon_mind::storage {

inline constexpr int kProfileSchemaVersion = 1;
inline constexpr int kProfileExportFormatVersion = 1;
inline constexpr double kDefaultDesiredRetention = 0.90;
inline constexpr double kMinDesiredRetention = 0.70;
inline constexpr double kMaxDesiredRetention = 0.97;
inline constexpr std::string_view kDefaultTheme = "silicon-studio";
inline constexpr std::string_view kDefaultPreferencesJson = "{}";
inline constexpr std::string_view kDefaultFsrs6WeightsJson =
    "[0.212,1.2931,2.3065,8.2956,6.4133,0.8334,3.0194,0.001,1.8722,0.1666,"
    "0.796,1.4835,0.0614,0.2629,1.6483,0.6014,1.8729,0.5425,0.0912,0.0658,0.1542]";
inline constexpr std::string_view kResetConfirmToken = "RESET";

enum class StorageErrorCode {
    InvalidArgument,
    NotFound,
    AlreadyExists,
    ResetConfirmationRequired,
    NoActiveProfile,
    DatabaseError,
};

class StorageError : public std::runtime_error {
public:
    StorageError(StorageErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] StorageErrorCode code() const noexcept { return code_; }

private:
    StorageErrorCode code_;
};

struct ProfileMeta {
    std::string profile_slug;
    std::string display_name;
    int schema_version = kProfileSchemaVersion;
    double desired_retention = kDefaultDesiredRetention;
    std::string fsrs_weights_json = std::string(kDefaultFsrs6WeightsJson);
    std::string theme = std::string(kDefaultTheme);
    bool textures_enabled = true;
    std::string preferences_json = std::string(kDefaultPreferencesJson);
    std::int64_t created_at_ms = 0;
    std::int64_t updated_at_ms = 0;
    std::int64_t last_opened_at_ms = 0;
};

struct ProfileSummary {
    ProfileMeta meta;
    std::int64_t node_count = 0;
    std::int64_t card_count = 0;
    std::int64_t review_count = 0;
};

struct NodeProgress {
    std::string node_id;
    double mastery = 0.0;
    int attempts = 0;
    int correct_attempts = 0;
    bool primer_completed = false;
    std::optional<std::int64_t> last_practiced_at_ms;
    std::int64_t updated_at_ms = 0;
};

struct FsrsCardRecord {
    std::string card_id;
    std::string node_id;
    std::string template_id;
    int state = 0;
    double difficulty = 0.0;
    double stability = 0.0;
    int reps = 0;
    int lapses = 0;
    std::optional<std::int64_t> last_review_at_ms;
    std::int64_t due_at_ms = 0;
    std::int64_t updated_at_ms = 0;
};

struct ReviewLogRecord {
    std::int64_t log_id = 0;
    std::string card_id;
    std::string node_id;
    std::string template_id;
    std::int64_t seed = 0;
    int grade = 3;
    double elapsed_days = 0.0;
    double scheduled_days = 0.0;
    double difficulty_before = 0.0;
    double stability_before = 0.0;
    double difficulty_after = 0.0;
    double stability_after = 0.0;
    std::int64_t duration_ms = 0;
    std::int64_t reviewed_at_ms = 0;
};

struct ResetCounts {
    std::int64_t node_progress = 0;
    std::int64_t fsrs_cards = 0;
    std::int64_t review_logs = 0;
};

struct ProfileExport {
    int export_format_version = kProfileExportFormatVersion;
    std::int64_t exported_at_ms = 0;
    ProfileMeta profile_meta;
    std::vector<NodeProgress> node_progress;
    std::vector<FsrsCardRecord> fsrs_cards;
    std::vector<ReviewLogRecord> review_logs;
};

inline void to_json(nlohmann::json& j, const ProfileMeta& m) {
    j = nlohmann::json{
        {"profile_slug", m.profile_slug},
        {"display_name", m.display_name},
        {"schema_version", m.schema_version},
        {"desired_retention", m.desired_retention},
        {"fsrs_weights_json", m.fsrs_weights_json},
        {"theme", m.theme},
        {"textures_enabled", m.textures_enabled},
        {"preferences_json", m.preferences_json},
        {"created_at_ms", m.created_at_ms},
        {"updated_at_ms", m.updated_at_ms},
        {"last_opened_at_ms", m.last_opened_at_ms},
    };
}

inline void to_json(nlohmann::json& j, const ProfileSummary& s) {
    j = nlohmann::json{
        {"profile_slug", s.meta.profile_slug},
        {"display_name", s.meta.display_name},
        {"schema_version", s.meta.schema_version},
        {"desired_retention", s.meta.desired_retention},
        {"theme", s.meta.theme},
        {"textures_enabled", s.meta.textures_enabled},
        {"preferences_json", s.meta.preferences_json},
        {"created_at_ms", s.meta.created_at_ms},
        {"updated_at_ms", s.meta.updated_at_ms},
        {"last_opened_at_ms", s.meta.last_opened_at_ms},
        {"node_count", s.node_count},
        {"card_count", s.card_count},
        {"review_count", s.review_count},
    };
}

inline void to_json(nlohmann::json& j, const NodeProgress& n) {
    j = nlohmann::json{
        {"node_id", n.node_id},
        {"mastery", n.mastery},
        {"attempts", n.attempts},
        {"correct_attempts", n.correct_attempts},
        {"primer_completed", n.primer_completed},
        {"last_practiced_at_ms", n.last_practiced_at_ms.has_value()
            ? nlohmann::json(*n.last_practiced_at_ms)
            : nlohmann::json(nullptr)},
        {"updated_at_ms", n.updated_at_ms},
    };
}

inline void to_json(nlohmann::json& j, const FsrsCardRecord& c) {
    j = nlohmann::json{
        {"card_id", c.card_id},
        {"node_id", c.node_id},
        {"template_id", c.template_id},
        {"state", c.state},
        {"difficulty", c.difficulty},
        {"stability", c.stability},
        {"reps", c.reps},
        {"lapses", c.lapses},
        {"last_review_at_ms", c.last_review_at_ms.has_value()
            ? nlohmann::json(*c.last_review_at_ms)
            : nlohmann::json(nullptr)},
        {"due_at_ms", c.due_at_ms},
        {"updated_at_ms", c.updated_at_ms},
    };
}

inline void to_json(nlohmann::json& j, const ReviewLogRecord& r) {
    j = nlohmann::json{
        {"log_id", r.log_id},
        {"card_id", r.card_id},
        {"node_id", r.node_id},
        {"template_id", r.template_id},
        {"seed", r.seed},
        {"grade", r.grade},
        {"elapsed_days", r.elapsed_days},
        {"scheduled_days", r.scheduled_days},
        {"difficulty_before", r.difficulty_before},
        {"stability_before", r.stability_before},
        {"difficulty_after", r.difficulty_after},
        {"stability_after", r.stability_after},
        {"duration_ms", r.duration_ms},
        {"reviewed_at_ms", r.reviewed_at_ms},
    };
}

inline void to_json(nlohmann::json& j, const ResetCounts& c) {
    j = nlohmann::json{
        {"node_progress", c.node_progress},
        {"fsrs_cards", c.fsrs_cards},
        {"review_logs", c.review_logs},
    };
}

inline void to_json(nlohmann::json& j, const ProfileExport& e) {
    j = nlohmann::json{
        {"export_format_version", e.export_format_version},
        {"exported_at_ms", e.exported_at_ms},
        {"profile_meta", e.profile_meta},
        {"node_progress", e.node_progress},
        {"fsrs_cards", e.fsrs_cards},
        {"review_logs", e.review_logs},
    };
}

} // namespace silicon_mind::storage
