#pragma once

#include "storage/profile_types.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace silicon_mind::storage {

class SqliteDb;

struct ReviewCommitResult {
    NodeProgress node_progress;
    FsrsCardRecord fsrs_card;
    ReviewLogRecord review_log;
};

class ProfileStore {
public:
    static ProfileStore open(const std::filesystem::path& db_path);

    ProfileStore(const ProfileStore&) = delete;
    ProfileStore& operator=(const ProfileStore&) = delete;
    ProfileStore(ProfileStore&&) noexcept;
    ProfileStore& operator=(ProfileStore&&) noexcept;
    ~ProfileStore();

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

    // SQLite pragma diagnostics
    [[nodiscard]] std::string journal_mode() const;
    [[nodiscard]] bool foreign_keys_enabled() const;

    // profile_meta
    void init_meta(const ProfileMeta& meta);
    [[nodiscard]] bool has_meta() const;
    [[nodiscard]] ProfileMeta get_meta() const;
    [[nodiscard]] ProfileSummary get_summary() const;
    void touch_last_opened(std::int64_t timestamp_ms);

    // node_progress
    void upsert_node_progress(const NodeProgress& progress);
    [[nodiscard]] std::optional<NodeProgress> get_node_progress(std::string_view node_id) const;
    [[nodiscard]] std::vector<NodeProgress> list_node_progress() const;

    // fsrs_cards
    void upsert_fsrs_card(const FsrsCardRecord& card);
    [[nodiscard]] std::optional<FsrsCardRecord> get_fsrs_card(std::string_view card_id) const;
    [[nodiscard]] std::vector<FsrsCardRecord> list_fsrs_cards() const;

    // review_logs
    std::int64_t append_review_log(const ReviewLogRecord& log);
    [[nodiscard]] std::vector<ReviewLogRecord> list_review_logs() const;

    // Atomic single-transaction commit (node_progress + fsrs_cards + review_logs + profile_meta.updated_at_ms)
    ReviewCommitResult commit_review(
        const NodeProgress& progress,
        const FsrsCardRecord& card,
        const ReviewLogRecord& log,
        std::int64_t updated_at_ms = 0);

    // Full consistent JSON export & confirmed reset
    [[nodiscard]] ProfileExport export_snapshot() const;
    ResetCounts reset_progress(std::string_view confirm_token);

    [[nodiscard]] static std::int64_t current_epoch_ms();

private:
    ProfileStore(std::filesystem::path db_path, std::unique_ptr<SqliteDb> db);

    void configure_pragmas();
    void ensure_schema();
    [[nodiscard]] std::int64_t count_table_rows(std::string_view sql) const;

    std::filesystem::path path_;
    std::unique_ptr<SqliteDb> db_;
};

} // namespace silicon_mind::storage
