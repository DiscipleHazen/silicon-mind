#pragma once

#include "storage/profile_store.hpp"
#include "storage/profile_types.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace silicon_mind::storage {

struct CreateProfileOptions {
    std::string display_name;
    std::optional<std::string> profile_slug;
    double desired_retention = kDefaultDesiredRetention;
    bool select = true;
};

struct ProfileListResult {
    std::optional<std::string> active_profile_slug;
    std::vector<ProfileSummary> profiles;
};

struct ProfileCreateResult {
    ProfileSummary profile;
    bool selected = false;
};

struct ProfileResetResult {
    std::string profile_slug;
    ResetCounts cleared;
};

struct ActiveProfileProgress {
    ProfileMeta meta;
    std::vector<NodeProgress> node_progress;
    std::vector<FsrsCardRecord> fsrs_cards;
};

struct ActiveReviewContext {
    ProfileMeta meta;
    std::optional<NodeProgress> node_progress;
    std::optional<FsrsCardRecord> fsrs_card;
};

struct ReviewCommitInput {
    NodeProgress node_progress;
    FsrsCardRecord fsrs_card;
    ReviewLogRecord review_log;
    std::int64_t updated_at_ms = 0;
};

using ReviewComputeFn = std::function<ReviewCommitInput(const ActiveReviewContext&)>;

class ProfileManager {
public:
    explicit ProfileManager(std::filesystem::path profiles_dir);

    ProfileManager(const ProfileManager&) = delete;
    ProfileManager& operator=(const ProfileManager&) = delete;

    [[nodiscard]] const std::filesystem::path& profiles_dir() const noexcept { return profiles_dir_; }

    [[nodiscard]] static bool is_valid_slug(std::string_view slug);
    [[nodiscard]] static std::string derive_slug(std::string_view display_name);

    [[nodiscard]] ProfileListResult list_profiles();
    ProfileCreateResult create_profile(const CreateProfileOptions& options);
    ProfileSummary select_profile(std::string_view profile_slug);

    [[nodiscard]] std::optional<std::string> active_profile_slug() const;
    [[nodiscard]] std::optional<ActiveProfileProgress> active_profile_progress() const;
    ReviewCommitResult commit_active_review(
        std::string_view node_id,
        std::string_view card_id,
        const ReviewComputeFn& compute_fn);
    [[nodiscard]] ProfileStore* active_store() noexcept;
    [[nodiscard]] const ProfileStore* active_store() const noexcept;

    [[nodiscard]] ProfileExport export_profile(std::optional<std::string_view> profile_slug = std::nullopt);
    ProfileResetResult reset_profile(
        std::string_view confirm_token,
        std::optional<std::string_view> profile_slug = std::nullopt);

private:
    [[nodiscard]] std::filesystem::path profile_path_for_slug(std::string_view slug) const;
    [[nodiscard]] std::string resolve_target_slug_locked(std::optional<std::string_view> requested_slug) const;

    std::filesystem::path profiles_dir_;
    mutable std::mutex mutex_;
    std::optional<std::string> active_slug_;
    std::unique_ptr<ProfileStore> active_store_;
};

} // namespace silicon_mind::storage
