#include "storage/profile_manager.hpp"
#include "storage/sqlite_raii.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

namespace silicon_mind::storage {

namespace {

constexpr std::size_t kMaxSlugLength = 64;
constexpr std::size_t kMaxDisplayNameLength = 80;

constexpr std::array<std::string_view, 22> kWindowsReservedNames = {
    "con", "prn", "aux", "nul",
    "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
    "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
};

std::string trim_ascii(std::string_view input) {
    std::size_t start = 0;
    while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start])) != 0) {
        ++start;
    }
    std::size_t end = input.size();
    while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1])) != 0) {
        --end;
    }
    return std::string(input.substr(start, end - start));
}

bool is_windows_reserved_name(std::string_view slug) {
    return std::find(kWindowsReservedNames.begin(), kWindowsReservedNames.end(), slug) !=
           kWindowsReservedNames.end();
}

} // namespace

ProfileManager::ProfileManager(std::filesystem::path profiles_dir)
    : profiles_dir_(std::move(profiles_dir)) {}

bool ProfileManager::is_valid_slug(std::string_view slug) {
    if (slug.empty() || slug.size() > kMaxSlugLength) {
        return false;
    }

    const unsigned char first = static_cast<unsigned char>(slug.front());
    const bool first_ok = (first >= 'a' && first <= 'z') || (first >= '0' && first <= '9');
    if (!first_ok) {
        return false;
    }

    for (const char ch : slug) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        const bool ok =
            (uch >= 'a' && uch <= 'z') ||
            (uch >= '0' && uch <= '9') ||
            uch == '-' ||
            uch == '_';
        if (!ok) {
            return false;
        }
    }

    if (is_windows_reserved_name(slug)) {
        return false;
    }

    return true;
}

std::string ProfileManager::derive_slug(std::string_view display_name) {
    std::string slug;
    slug.reserve(std::min(display_name.size(), kMaxSlugLength));

    bool last_was_dash = false;
    for (const char ch : display_name) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if ((uch >= 'a' && uch <= 'z') || (uch >= '0' && uch <= '9')) {
            slug.push_back(static_cast<char>(uch));
            last_was_dash = false;
        } else if (uch >= 'A' && uch <= 'Z') {
            slug.push_back(static_cast<char>(uch - 'A' + 'a'));
            last_was_dash = false;
        } else if (uch == '_') {
            if (!slug.empty()) {
                slug.push_back('_');
                last_was_dash = false;
            }
        } else {
            if (!slug.empty() && !last_was_dash) {
                slug.push_back('-');
                last_was_dash = true;
            }
        }
        if (slug.size() >= kMaxSlugLength) {
            break;
        }
    }

    while (!slug.empty() && (slug.back() == '-' || slug.back() == '_')) {
        slug.pop_back();
    }

    if (slug.empty() || is_windows_reserved_name(slug)) {
        return {};
    }

    return slug;
}

std::filesystem::path ProfileManager::profile_path_for_slug(std::string_view slug) const {
    return profiles_dir_ / (std::string(slug) + ".sqlite");
}

std::string ProfileManager::resolve_target_slug_locked(std::optional<std::string_view> requested_slug) const {
    if (requested_slug.has_value()) {
        if (!is_valid_slug(*requested_slug)) {
            throw StorageError(
                StorageErrorCode::InvalidArgument,
                "Invalid profile_slug: must match ^[a-z0-9][a-z0-9_-]{0,63}$ and not be a reserved name");
        }
        return std::string(*requested_slug);
    }

    if (!active_slug_.has_value() || active_store_ == nullptr) {
        throw StorageError(StorageErrorCode::NoActiveProfile, "No active profile selected");
    }
    return *active_slug_;
}

ProfileListResult ProfileManager::list_profiles() {
    std::scoped_lock lock(mutex_);

    ProfileListResult result;
    result.active_profile_slug = active_slug_;

    std::error_code ec;
    if (!std::filesystem::exists(profiles_dir_, ec) || !std::filesystem::is_directory(profiles_dir_, ec)) {
        return result;
    }

    for (const auto& entry : std::filesystem::directory_iterator(profiles_dir_, ec)) {
        if (ec) {
            break;
        }
        std::error_code entry_ec;
        if (!entry.is_regular_file(entry_ec) || entry_ec) {
            continue;
        }

        const std::filesystem::path entry_path = entry.path();
        // Strictly match exact ".sqlite" extension (skips .sqlite-wal, .sqlite-shm, etc.)
        if (path_to_utf8(entry_path.extension()) != ".sqlite") {
            continue;
        }

        const std::string slug = path_to_utf8(entry_path.stem());
        if (!is_valid_slug(slug)) {
            continue;
        }

        try {
            if (active_store_ != nullptr && active_slug_.has_value() && *active_slug_ == slug) {
                result.profiles.push_back(active_store_->get_summary());
            } else {
                ProfileStore store = ProfileStore::open(entry_path);
                if (!store.has_meta()) {
                    continue;
                }
                result.profiles.push_back(store.get_summary());
            }
        } catch (const StorageError&) {
            // Skip unreadable or non-Silicon-Mind sqlite files without failing listing.
        }
    }

    std::sort(
        result.profiles.begin(),
        result.profiles.end(),
        [](const ProfileSummary& a, const ProfileSummary& b) {
            if (a.meta.last_opened_at_ms != b.meta.last_opened_at_ms) {
                return a.meta.last_opened_at_ms > b.meta.last_opened_at_ms;
            }
            return a.meta.profile_slug < b.meta.profile_slug;
        });

    return result;
}

ProfileCreateResult ProfileManager::create_profile(const CreateProfileOptions& options) {
    std::scoped_lock lock(mutex_);

    const std::string trimmed_name = trim_ascii(options.display_name);
    if (trimmed_name.empty() || trimmed_name.size() > kMaxDisplayNameLength) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "display_name must be a non-empty string of at most 80 characters");
    }

    if (!std::isfinite(options.desired_retention) ||
        options.desired_retention < kMinDesiredRetention ||
        options.desired_retention > kMaxDesiredRetention) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "desired_retention must be between 0.70 and 0.97");
    }

    std::string slug;
    if (options.profile_slug.has_value()) {
        slug = *options.profile_slug;
        if (!is_valid_slug(slug)) {
            throw StorageError(
                StorageErrorCode::InvalidArgument,
                "Invalid profile_slug: must match ^[a-z0-9][a-z0-9_-]{0,63}$ and not be a reserved name");
        }
    } else {
        slug = derive_slug(trimmed_name);
        if (!is_valid_slug(slug)) {
            throw StorageError(
                StorageErrorCode::InvalidArgument,
                "Could not derive a valid profile_slug from display_name; specify profile_slug explicitly");
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(profiles_dir_, ec);
    if (ec) {
        throw StorageError(
            StorageErrorCode::DatabaseError,
            "Failed to create profiles directory: " + ec.message());
    }

    const std::filesystem::path db_path = profile_path_for_slug(slug);
    if (std::filesystem::exists(db_path, ec)) {
        throw StorageError(
            StorageErrorCode::AlreadyExists,
            "Profile already exists: " + slug);
    }

    auto store = std::make_unique<ProfileStore>(ProfileStore::open(db_path));

    const std::int64_t now = ProfileStore::current_epoch_ms();
    ProfileMeta meta;
    meta.profile_slug = slug;
    meta.display_name = trimmed_name;
    meta.schema_version = kProfileSchemaVersion;
    meta.desired_retention = options.desired_retention;
    meta.fsrs_weights_json = std::string(kDefaultFsrs6WeightsJson);
    meta.theme = std::string(kDefaultTheme);
    meta.textures_enabled = true;
    meta.preferences_json = std::string(kDefaultPreferencesJson);
    meta.created_at_ms = now;
    meta.updated_at_ms = now;
    meta.last_opened_at_ms = now;

    store->init_meta(meta);
    ProfileSummary summary = store->get_summary();

    if (options.select) {
        active_store_ = std::move(store);
        active_slug_ = slug;
    }

    ProfileCreateResult result;
    result.profile = std::move(summary);
    result.selected = options.select;
    return result;
}

ProfileSummary ProfileManager::select_profile(std::string_view profile_slug) {
    std::scoped_lock lock(mutex_);

    if (!is_valid_slug(profile_slug)) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "Invalid profile_slug: must match ^[a-z0-9][a-z0-9_-]{0,63}$ and not be a reserved name");
    }

    const std::filesystem::path db_path = profile_path_for_slug(profile_slug);
    std::error_code ec;
    if (!std::filesystem::exists(db_path, ec) || !std::filesystem::is_regular_file(db_path, ec)) {
        throw StorageError(
            StorageErrorCode::NotFound,
            "Profile not found: " + std::string(profile_slug));
    }

    if (active_store_ != nullptr && active_slug_.has_value() && *active_slug_ == profile_slug) {
        active_store_->touch_last_opened(ProfileStore::current_epoch_ms());
        return active_store_->get_summary();
    }

    auto store = std::make_unique<ProfileStore>(ProfileStore::open(db_path));
    if (!store->has_meta()) {
        throw StorageError(
            StorageErrorCode::DatabaseError,
            "Profile database is missing profile_meta: " + std::string(profile_slug));
    }

    store->touch_last_opened(ProfileStore::current_epoch_ms());
    ProfileSummary summary = store->get_summary();
    active_store_ = std::move(store);
    active_slug_ = std::string(profile_slug);
    return summary;
}

std::optional<std::string> ProfileManager::active_profile_slug() const {
    std::scoped_lock lock(mutex_);
    return active_slug_;
}

std::optional<ActiveProfileProgress> ProfileManager::active_profile_progress() const {
    std::scoped_lock lock(mutex_);
    if (!active_slug_.has_value() || active_store_ == nullptr) {
        return std::nullopt;
    }

    ActiveProfileProgress snapshot;
    snapshot.meta = active_store_->get_meta();
    snapshot.node_progress = active_store_->list_node_progress();
    snapshot.fsrs_cards = active_store_->list_fsrs_cards();
    return snapshot;
}

ReviewCommitResult ProfileManager::commit_active_review(
    std::string_view node_id,
    std::string_view card_id,
    const ReviewComputeFn& compute_fn) {
    std::scoped_lock lock(mutex_);
    if (!active_slug_.has_value() || active_store_ == nullptr) {
        throw StorageError(StorageErrorCode::NoActiveProfile, "No active profile selected");
    }

    ActiveReviewContext ctx;
    ctx.meta = active_store_->get_meta();
    ctx.node_progress = active_store_->get_node_progress(node_id);
    ctx.fsrs_card = active_store_->get_fsrs_card(card_id);

    const ReviewCommitInput input = compute_fn(ctx);
    return active_store_->commit_review(
        input.node_progress,
        input.fsrs_card,
        input.review_log,
        input.updated_at_ms);
}

ProfileStore* ProfileManager::active_store() noexcept {
    return active_store_.get();
}

const ProfileStore* ProfileManager::active_store() const noexcept {
    return active_store_.get();
}

ProfileExport ProfileManager::export_profile(std::optional<std::string_view> profile_slug) {
    std::scoped_lock lock(mutex_);

    const std::string target_slug = resolve_target_slug_locked(profile_slug);
    if (active_store_ != nullptr && active_slug_.has_value() && *active_slug_ == target_slug) {
        return active_store_->export_snapshot();
    }

    const std::filesystem::path db_path = profile_path_for_slug(target_slug);
    std::error_code ec;
    if (!std::filesystem::exists(db_path, ec) || !std::filesystem::is_regular_file(db_path, ec)) {
        throw StorageError(StorageErrorCode::NotFound, "Profile not found: " + target_slug);
    }

    ProfileStore store = ProfileStore::open(db_path);
    return store.export_snapshot();
}

ProfileResetResult ProfileManager::reset_profile(
    std::string_view confirm_token,
    std::optional<std::string_view> profile_slug) {
    // Reject invalid confirmation token immediately before touching disk or locks.
    if (confirm_token != kResetConfirmToken) {
        throw StorageError(
            StorageErrorCode::ResetConfirmationRequired,
            "Reset rejected: confirm_token must be exactly \"RESET\"");
    }

    std::scoped_lock lock(mutex_);
    const std::string target_slug = resolve_target_slug_locked(profile_slug);

    ProfileResetResult result;
    result.profile_slug = target_slug;

    if (active_store_ != nullptr && active_slug_.has_value() && *active_slug_ == target_slug) {
        result.cleared = active_store_->reset_progress(confirm_token);
        return result;
    }

    const std::filesystem::path db_path = profile_path_for_slug(target_slug);
    std::error_code ec;
    if (!std::filesystem::exists(db_path, ec) || !std::filesystem::is_regular_file(db_path, ec)) {
        throw StorageError(StorageErrorCode::NotFound, "Profile not found: " + target_slug);
    }

    ProfileStore store = ProfileStore::open(db_path);
    result.cleared = store.reset_progress(confirm_token);
    return result;
}

} // namespace silicon_mind::storage
