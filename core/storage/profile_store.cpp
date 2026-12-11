#include "storage/profile_store.hpp"
#include "storage/sqlite_raii.hpp"

#include <chrono>
#include <utility>

namespace silicon_mind::storage {

namespace {

constexpr std::string_view kCreateProfileMetaSql = R"sql(
CREATE TABLE IF NOT EXISTS profile_meta (
    id                INTEGER PRIMARY KEY CHECK (id = 1),
    profile_slug      TEXT    NOT NULL,
    display_name      TEXT    NOT NULL,
    schema_version    INTEGER NOT NULL DEFAULT 1,
    desired_retention REAL    NOT NULL DEFAULT 0.90
                              CHECK (desired_retention >= 0.70 AND desired_retention <= 0.97),
    fsrs_weights_json TEXT    NOT NULL,
    theme             TEXT    NOT NULL DEFAULT 'silicon-studio',
    textures_enabled  INTEGER NOT NULL DEFAULT 1 CHECK (textures_enabled IN (0, 1)),
    preferences_json  TEXT    NOT NULL DEFAULT '{}',
    created_at_ms     INTEGER NOT NULL,
    updated_at_ms     INTEGER NOT NULL,
    last_opened_at_ms INTEGER NOT NULL
);
)sql";

constexpr std::string_view kCreateNodeProgressSql = R"sql(
CREATE TABLE IF NOT EXISTS node_progress (
    node_id              TEXT    PRIMARY KEY,
    mastery              REAL    NOT NULL DEFAULT 0.0 CHECK (mastery >= 0.0 AND mastery <= 1.0),
    attempts             INTEGER NOT NULL DEFAULT 0 CHECK (attempts >= 0),
    correct_attempts     INTEGER NOT NULL DEFAULT 0 CHECK (correct_attempts >= 0),
    primer_completed     INTEGER NOT NULL DEFAULT 0 CHECK (primer_completed IN (0, 1)),
    last_practiced_at_ms INTEGER,
    updated_at_ms        INTEGER NOT NULL
);
)sql";

constexpr std::string_view kCreateFsrsCardsSql = R"sql(
CREATE TABLE IF NOT EXISTS fsrs_cards (
    card_id           TEXT    PRIMARY KEY,
    node_id           TEXT    NOT NULL,
    template_id       TEXT    NOT NULL,
    state             INTEGER NOT NULL DEFAULT 0 CHECK (state BETWEEN 0 AND 3),
    difficulty        REAL    NOT NULL DEFAULT 0.0 CHECK (difficulty >= 0.0 AND difficulty <= 10.0),
    stability         REAL    NOT NULL DEFAULT 0.0 CHECK (stability >= 0.0),
    reps              INTEGER NOT NULL DEFAULT 0 CHECK (reps >= 0),
    lapses            INTEGER NOT NULL DEFAULT 0 CHECK (lapses >= 0),
    last_review_at_ms INTEGER,
    due_at_ms         INTEGER NOT NULL,
    updated_at_ms     INTEGER NOT NULL,
    FOREIGN KEY (node_id) REFERENCES node_progress(node_id) ON DELETE CASCADE
);
)sql";

constexpr std::string_view kCreateFsrsCardsNodeIdxSql =
    "CREATE INDEX IF NOT EXISTS idx_fsrs_cards_node_id ON fsrs_cards(node_id);";

constexpr std::string_view kCreateFsrsCardsDueIdxSql =
    "CREATE INDEX IF NOT EXISTS idx_fsrs_cards_due_at ON fsrs_cards(due_at_ms);";

constexpr std::string_view kCreateReviewLogsSql = R"sql(
CREATE TABLE IF NOT EXISTS review_logs (
    log_id            INTEGER PRIMARY KEY AUTOINCREMENT,
    card_id           TEXT    NOT NULL,
    node_id           TEXT    NOT NULL,
    template_id       TEXT    NOT NULL,
    seed              INTEGER NOT NULL,
    grade             INTEGER NOT NULL CHECK (grade BETWEEN 1 AND 4),
    elapsed_days      REAL    NOT NULL DEFAULT 0.0 CHECK (elapsed_days >= 0.0),
    scheduled_days    REAL    NOT NULL DEFAULT 0.0 CHECK (scheduled_days >= 0.0),
    difficulty_before REAL    NOT NULL DEFAULT 0.0,
    stability_before  REAL    NOT NULL DEFAULT 0.0,
    difficulty_after  REAL    NOT NULL DEFAULT 0.0,
    stability_after   REAL    NOT NULL DEFAULT 0.0,
    duration_ms       INTEGER NOT NULL DEFAULT 0 CHECK (duration_ms >= 0),
    reviewed_at_ms    INTEGER NOT NULL,
    FOREIGN KEY (card_id) REFERENCES fsrs_cards(card_id) ON DELETE CASCADE,
    FOREIGN KEY (node_id) REFERENCES node_progress(node_id) ON DELETE CASCADE
);
)sql";

constexpr std::string_view kCreateReviewLogsCardIdxSql =
    "CREATE INDEX IF NOT EXISTS idx_review_logs_card_id ON review_logs(card_id);";

constexpr std::string_view kCreateReviewLogsReviewedIdxSql =
    "CREATE INDEX IF NOT EXISTS idx_review_logs_reviewed_at ON review_logs(reviewed_at_ms);";

ProfileMeta read_meta_row(const SqliteStmt& stmt) {
    ProfileMeta meta;
    meta.profile_slug = stmt.col_text(0);
    meta.display_name = stmt.col_text(1);
    meta.schema_version = stmt.col_int(2);
    meta.desired_retention = stmt.col_double(3);
    meta.fsrs_weights_json = stmt.col_text(4);
    meta.theme = stmt.col_text(5);
    meta.textures_enabled = stmt.col_int(6) != 0;
    meta.preferences_json = stmt.col_text(7);
    meta.created_at_ms = stmt.col_int64(8);
    meta.updated_at_ms = stmt.col_int64(9);
    meta.last_opened_at_ms = stmt.col_int64(10);
    return meta;
}

NodeProgress read_node_progress_row(const SqliteStmt& stmt) {
    NodeProgress p;
    p.node_id = stmt.col_text(0);
    p.mastery = stmt.col_double(1);
    p.attempts = stmt.col_int(2);
    p.correct_attempts = stmt.col_int(3);
    p.primer_completed = stmt.col_int(4) != 0;
    p.last_practiced_at_ms = stmt.col_optional_int64(5);
    p.updated_at_ms = stmt.col_int64(6);
    return p;
}

FsrsCardRecord read_fsrs_card_row(const SqliteStmt& stmt) {
    FsrsCardRecord c;
    c.card_id = stmt.col_text(0);
    c.node_id = stmt.col_text(1);
    c.template_id = stmt.col_text(2);
    c.state = stmt.col_int(3);
    c.difficulty = stmt.col_double(4);
    c.stability = stmt.col_double(5);
    c.reps = stmt.col_int(6);
    c.lapses = stmt.col_int(7);
    c.last_review_at_ms = stmt.col_optional_int64(8);
    c.due_at_ms = stmt.col_int64(9);
    c.updated_at_ms = stmt.col_int64(10);
    return c;
}

ReviewLogRecord read_review_log_row(const SqliteStmt& stmt) {
    ReviewLogRecord r;
    r.log_id = stmt.col_int64(0);
    r.card_id = stmt.col_text(1);
    r.node_id = stmt.col_text(2);
    r.template_id = stmt.col_text(3);
    r.seed = stmt.col_int64(4);
    r.grade = stmt.col_int(5);
    r.elapsed_days = stmt.col_double(6);
    r.scheduled_days = stmt.col_double(7);
    r.difficulty_before = stmt.col_double(8);
    r.stability_before = stmt.col_double(9);
    r.difficulty_after = stmt.col_double(10);
    r.stability_after = stmt.col_double(11);
    r.duration_ms = stmt.col_int64(12);
    r.reviewed_at_ms = stmt.col_int64(13);
    return r;
}

} // namespace

ProfileStore::ProfileStore(std::filesystem::path db_path, std::unique_ptr<SqliteDb> db)
    : path_(std::move(db_path)), db_(std::move(db)) {
    configure_pragmas();
    ensure_schema();
}

ProfileStore::ProfileStore(ProfileStore&&) noexcept = default;
ProfileStore& ProfileStore::operator=(ProfileStore&&) noexcept = default;
ProfileStore::~ProfileStore() = default;

ProfileStore ProfileStore::open(const std::filesystem::path& db_path) {
    try {
        if (db_path.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(db_path.parent_path(), ec);
            if (ec) {
                throw StorageError(
                    StorageErrorCode::DatabaseError,
                    "Failed to create profile directory: " + ec.message());
            }
        }
        auto db = std::make_unique<SqliteDb>(SqliteDb::open(db_path));
        return ProfileStore(db_path, std::move(db));
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

void ProfileStore::configure_pragmas() {
    SqliteStmt(*db_, "PRAGMA foreign_keys = ON;").execute();
#ifdef __EMSCRIPTEN__
    SqliteStmt(*db_, "PRAGMA journal_mode = DELETE;").execute();
#else
    SqliteStmt(*db_, "PRAGMA journal_mode = WAL;").execute();
#endif
    SqliteStmt(*db_, "PRAGMA synchronous = NORMAL;").execute();
    SqliteStmt(*db_, "PRAGMA busy_timeout = 3000;").execute();
}

void ProfileStore::ensure_schema() {
    SqliteTransaction tx(*db_, SqliteTransaction::Mode::Immediate);
    SqliteStmt(*db_, kCreateProfileMetaSql).execute();
    SqliteStmt(*db_, kCreateNodeProgressSql).execute();
    SqliteStmt(*db_, kCreateFsrsCardsSql).execute();
    SqliteStmt(*db_, kCreateFsrsCardsNodeIdxSql).execute();
    SqliteStmt(*db_, kCreateFsrsCardsDueIdxSql).execute();
    SqliteStmt(*db_, kCreateReviewLogsSql).execute();
    SqliteStmt(*db_, kCreateReviewLogsCardIdxSql).execute();
    SqliteStmt(*db_, kCreateReviewLogsReviewedIdxSql).execute();
    tx.commit();
}

std::int64_t ProfileStore::current_epoch_ms() {
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
}

std::string ProfileStore::journal_mode() const {
    try {
        SqliteStmt stmt(*db_, "PRAGMA journal_mode;");
        if (stmt.step()) {
            return stmt.col_text(0);
        }
        return {};
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

bool ProfileStore::foreign_keys_enabled() const {
    try {
        SqliteStmt stmt(*db_, "PRAGMA foreign_keys;");
        if (stmt.step()) {
            return stmt.col_int(0) != 0;
        }
        return false;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

void ProfileStore::init_meta(const ProfileMeta& meta) {
    try {
        const std::int64_t now = current_epoch_ms();
        const std::int64_t created_at = meta.created_at_ms > 0 ? meta.created_at_ms : now;
        const std::int64_t updated_at = meta.updated_at_ms > 0 ? meta.updated_at_ms : created_at;
        const std::int64_t last_opened_at = meta.last_opened_at_ms > 0 ? meta.last_opened_at_ms : created_at;

        SqliteStmt stmt(*db_, R"sql(
            INSERT INTO profile_meta (
                id,
                profile_slug,
                display_name,
                schema_version,
                desired_retention,
                fsrs_weights_json,
                theme,
                textures_enabled,
                preferences_json,
                created_at_ms,
                updated_at_ms,
                last_opened_at_ms
            ) VALUES (1, ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);
        )sql");

        stmt.bind_text(1, meta.profile_slug);
        stmt.bind_text(2, meta.display_name);
        stmt.bind_int(3, meta.schema_version);
        stmt.bind_double(4, meta.desired_retention);
        stmt.bind_text(5, meta.fsrs_weights_json.empty()
            ? std::string_view(kDefaultFsrs6WeightsJson)
            : std::string_view(meta.fsrs_weights_json));
        stmt.bind_text(6, meta.theme.empty()
            ? std::string_view(kDefaultTheme)
            : std::string_view(meta.theme));
        stmt.bind_int(7, meta.textures_enabled ? 1 : 0);
        stmt.bind_text(8, meta.preferences_json.empty()
            ? std::string_view(kDefaultPreferencesJson)
            : std::string_view(meta.preferences_json));
        stmt.bind_int64(9, created_at);
        stmt.bind_int64(10, updated_at);
        stmt.bind_int64(11, last_opened_at);
        stmt.execute();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

bool ProfileStore::has_meta() const {
    try {
        SqliteStmt stmt(*db_, "SELECT 1 FROM profile_meta WHERE id = 1;");
        return stmt.step();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

ProfileMeta ProfileStore::get_meta() const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                profile_slug,
                display_name,
                schema_version,
                desired_retention,
                fsrs_weights_json,
                theme,
                textures_enabled,
                preferences_json,
                created_at_ms,
                updated_at_ms,
                last_opened_at_ms
            FROM profile_meta
            WHERE id = 1;
        )sql");
        if (!stmt.step()) {
            throw StorageError(StorageErrorCode::NotFound, "Profile metadata row is missing");
        }
        return read_meta_row(stmt);
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::int64_t ProfileStore::count_table_rows(std::string_view sql) const {
    SqliteStmt stmt(*db_, sql);
    if (stmt.step()) {
        return stmt.col_int64(0);
    }
    return 0;
}

ProfileSummary ProfileStore::get_summary() const {
    try {
        SqliteTransaction tx(*db_, SqliteTransaction::Mode::Deferred);
        ProfileSummary summary;
        summary.meta = get_meta();
        summary.node_count = count_table_rows("SELECT COUNT(*) FROM node_progress;");
        summary.card_count = count_table_rows("SELECT COUNT(*) FROM fsrs_cards;");
        summary.review_count = count_table_rows("SELECT COUNT(*) FROM review_logs;");
        tx.commit();
        return summary;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

void ProfileStore::touch_last_opened(std::int64_t timestamp_ms) {
    try {
        SqliteStmt stmt(*db_, "UPDATE profile_meta SET last_opened_at_ms = ?1 WHERE id = 1;");
        stmt.bind_int64(1, timestamp_ms);
        stmt.execute();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

void ProfileStore::upsert_node_progress(const NodeProgress& progress) {
    if (progress.node_id.empty()) {
        throw StorageError(StorageErrorCode::InvalidArgument, "node_id must not be empty");
    }
    try {
        const std::int64_t updated_at =
            progress.updated_at_ms > 0 ? progress.updated_at_ms : current_epoch_ms();
        SqliteStmt stmt(*db_, R"sql(
            INSERT INTO node_progress (
                node_id,
                mastery,
                attempts,
                correct_attempts,
                primer_completed,
                last_practiced_at_ms,
                updated_at_ms
            ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
            ON CONFLICT(node_id) DO UPDATE SET
                mastery = excluded.mastery,
                attempts = excluded.attempts,
                correct_attempts = excluded.correct_attempts,
                primer_completed = excluded.primer_completed,
                last_practiced_at_ms = excluded.last_practiced_at_ms,
                updated_at_ms = excluded.updated_at_ms;
        )sql");
        stmt.bind_text(1, progress.node_id);
        stmt.bind_double(2, progress.mastery);
        stmt.bind_int(3, progress.attempts);
        stmt.bind_int(4, progress.correct_attempts);
        stmt.bind_int(5, progress.primer_completed ? 1 : 0);
        stmt.bind_optional_int64(6, progress.last_practiced_at_ms);
        stmt.bind_int64(7, updated_at);
        stmt.execute();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::optional<NodeProgress> ProfileStore::get_node_progress(std::string_view node_id) const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                node_id,
                mastery,
                attempts,
                correct_attempts,
                primer_completed,
                last_practiced_at_ms,
                updated_at_ms
            FROM node_progress
            WHERE node_id = ?1;
        )sql");
        stmt.bind_text(1, node_id);
        if (!stmt.step()) {
            return std::nullopt;
        }
        return read_node_progress_row(stmt);
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::vector<NodeProgress> ProfileStore::list_node_progress() const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                node_id,
                mastery,
                attempts,
                correct_attempts,
                primer_completed,
                last_practiced_at_ms,
                updated_at_ms
            FROM node_progress
            ORDER BY node_id ASC;
        )sql");
        std::vector<NodeProgress> items;
        while (stmt.step()) {
            items.push_back(read_node_progress_row(stmt));
        }
        return items;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

void ProfileStore::upsert_fsrs_card(const FsrsCardRecord& card) {
    if (card.card_id.empty() || card.node_id.empty() || card.template_id.empty()) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "card_id, node_id, and template_id must not be empty");
    }
    try {
        const std::int64_t updated_at =
            card.updated_at_ms > 0 ? card.updated_at_ms : current_epoch_ms();
        SqliteStmt stmt(*db_, R"sql(
            INSERT INTO fsrs_cards (
                card_id,
                node_id,
                template_id,
                state,
                difficulty,
                stability,
                reps,
                lapses,
                last_review_at_ms,
                due_at_ms,
                updated_at_ms
            ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)
            ON CONFLICT(card_id) DO UPDATE SET
                node_id = excluded.node_id,
                template_id = excluded.template_id,
                state = excluded.state,
                difficulty = excluded.difficulty,
                stability = excluded.stability,
                reps = excluded.reps,
                lapses = excluded.lapses,
                last_review_at_ms = excluded.last_review_at_ms,
                due_at_ms = excluded.due_at_ms,
                updated_at_ms = excluded.updated_at_ms;
        )sql");
        stmt.bind_text(1, card.card_id);
        stmt.bind_text(2, card.node_id);
        stmt.bind_text(3, card.template_id);
        stmt.bind_int(4, card.state);
        stmt.bind_double(5, card.difficulty);
        stmt.bind_double(6, card.stability);
        stmt.bind_int(7, card.reps);
        stmt.bind_int(8, card.lapses);
        stmt.bind_optional_int64(9, card.last_review_at_ms);
        stmt.bind_int64(10, card.due_at_ms);
        stmt.bind_int64(11, updated_at);
        stmt.execute();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::optional<FsrsCardRecord> ProfileStore::get_fsrs_card(std::string_view card_id) const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                card_id,
                node_id,
                template_id,
                state,
                difficulty,
                stability,
                reps,
                lapses,
                last_review_at_ms,
                due_at_ms,
                updated_at_ms
            FROM fsrs_cards
            WHERE card_id = ?1;
        )sql");
        stmt.bind_text(1, card_id);
        if (!stmt.step()) {
            return std::nullopt;
        }
        return read_fsrs_card_row(stmt);
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::vector<FsrsCardRecord> ProfileStore::list_fsrs_cards() const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                card_id,
                node_id,
                template_id,
                state,
                difficulty,
                stability,
                reps,
                lapses,
                last_review_at_ms,
                due_at_ms,
                updated_at_ms
            FROM fsrs_cards
            ORDER BY card_id ASC;
        )sql");
        std::vector<FsrsCardRecord> items;
        while (stmt.step()) {
            items.push_back(read_fsrs_card_row(stmt));
        }
        return items;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::int64_t ProfileStore::append_review_log(const ReviewLogRecord& log) {
    if (log.card_id.empty() || log.node_id.empty() || log.template_id.empty()) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "card_id, node_id, and template_id must not be empty");
    }
    try {
        const std::int64_t reviewed_at =
            log.reviewed_at_ms > 0 ? log.reviewed_at_ms : current_epoch_ms();
        SqliteStmt stmt(*db_, R"sql(
            INSERT INTO review_logs (
                card_id,
                node_id,
                template_id,
                seed,
                grade,
                elapsed_days,
                scheduled_days,
                difficulty_before,
                stability_before,
                difficulty_after,
                stability_after,
                duration_ms,
                reviewed_at_ms
            ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13);
        )sql");
        stmt.bind_text(1, log.card_id);
        stmt.bind_text(2, log.node_id);
        stmt.bind_text(3, log.template_id);
        stmt.bind_int64(4, log.seed);
        stmt.bind_int(5, log.grade);
        stmt.bind_double(6, log.elapsed_days);
        stmt.bind_double(7, log.scheduled_days);
        stmt.bind_double(8, log.difficulty_before);
        stmt.bind_double(9, log.stability_before);
        stmt.bind_double(10, log.difficulty_after);
        stmt.bind_double(11, log.stability_after);
        stmt.bind_int64(12, log.duration_ms);
        stmt.bind_int64(13, reviewed_at);
        stmt.execute();
        return db_->last_insert_rowid();
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

std::vector<ReviewLogRecord> ProfileStore::list_review_logs() const {
    try {
        SqliteStmt stmt(*db_, R"sql(
            SELECT
                log_id,
                card_id,
                node_id,
                template_id,
                seed,
                grade,
                elapsed_days,
                scheduled_days,
                difficulty_before,
                stability_before,
                difficulty_after,
                stability_after,
                duration_ms,
                reviewed_at_ms
            FROM review_logs
            ORDER BY log_id ASC;
        )sql");
        std::vector<ReviewLogRecord> items;
        while (stmt.step()) {
            items.push_back(read_review_log_row(stmt));
        }
        return items;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

ReviewCommitResult ProfileStore::commit_review(
    const NodeProgress& progress,
    const FsrsCardRecord& card,
    const ReviewLogRecord& log,
    std::int64_t updated_at_ms) {
    if (progress.node_id.empty()) {
        throw StorageError(StorageErrorCode::InvalidArgument, "node_id must not be empty");
    }
    if (card.card_id.empty() || card.node_id.empty() || card.template_id.empty()) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "card_id, node_id, and template_id must not be empty");
    }
    if (log.card_id.empty() || log.node_id.empty() || log.template_id.empty()) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "review_log card_id, node_id, and template_id must not be empty");
    }
    if (card.node_id != progress.node_id || log.node_id != progress.node_id || log.card_id != card.card_id) {
        throw StorageError(
            StorageErrorCode::InvalidArgument,
            "commit_review records must reference matching node_id and card_id");
    }

    try {
        const std::int64_t now_ts = updated_at_ms > 0 ? updated_at_ms : current_epoch_ms();
        NodeProgress stored_progress = progress;
        stored_progress.updated_at_ms =
            stored_progress.updated_at_ms > 0 ? stored_progress.updated_at_ms : now_ts;

        FsrsCardRecord stored_card = card;
        stored_card.updated_at_ms =
            stored_card.updated_at_ms > 0 ? stored_card.updated_at_ms : now_ts;

        ReviewLogRecord stored_log = log;
        stored_log.reviewed_at_ms =
            stored_log.reviewed_at_ms > 0 ? stored_log.reviewed_at_ms : now_ts;

        SqliteTransaction tx(*db_, SqliteTransaction::Mode::Immediate);

        // 1. Upsert parent node_progress
        {
            SqliteStmt stmt(*db_, R"sql(
                INSERT INTO node_progress (
                    node_id,
                    mastery,
                    attempts,
                    correct_attempts,
                    primer_completed,
                    last_practiced_at_ms,
                    updated_at_ms
                ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
                ON CONFLICT(node_id) DO UPDATE SET
                    mastery = excluded.mastery,
                    attempts = excluded.attempts,
                    correct_attempts = excluded.correct_attempts,
                    primer_completed = excluded.primer_completed,
                    last_practiced_at_ms = excluded.last_practiced_at_ms,
                    updated_at_ms = excluded.updated_at_ms;
            )sql");
            stmt.bind_text(1, stored_progress.node_id);
            stmt.bind_double(2, stored_progress.mastery);
            stmt.bind_int(3, stored_progress.attempts);
            stmt.bind_int(4, stored_progress.correct_attempts);
            stmt.bind_int(5, stored_progress.primer_completed ? 1 : 0);
            stmt.bind_optional_int64(6, stored_progress.last_practiced_at_ms);
            stmt.bind_int64(7, stored_progress.updated_at_ms);
            stmt.execute();
        }

        // 2. Upsert child fsrs_cards
        {
            SqliteStmt stmt(*db_, R"sql(
                INSERT INTO fsrs_cards (
                    card_id,
                    node_id,
                    template_id,
                    state,
                    difficulty,
                    stability,
                    reps,
                    lapses,
                    last_review_at_ms,
                    due_at_ms,
                    updated_at_ms
                ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)
                ON CONFLICT(card_id) DO UPDATE SET
                    node_id = excluded.node_id,
                    template_id = excluded.template_id,
                    state = excluded.state,
                    difficulty = excluded.difficulty,
                    stability = excluded.stability,
                    reps = excluded.reps,
                    lapses = excluded.lapses,
                    last_review_at_ms = excluded.last_review_at_ms,
                    due_at_ms = excluded.due_at_ms,
                    updated_at_ms = excluded.updated_at_ms;
            )sql");
            stmt.bind_text(1, stored_card.card_id);
            stmt.bind_text(2, stored_card.node_id);
            stmt.bind_text(3, stored_card.template_id);
            stmt.bind_int(4, stored_card.state);
            stmt.bind_double(5, stored_card.difficulty);
            stmt.bind_double(6, stored_card.stability);
            stmt.bind_int(7, stored_card.reps);
            stmt.bind_int(8, stored_card.lapses);
            stmt.bind_optional_int64(9, stored_card.last_review_at_ms);
            stmt.bind_int64(10, stored_card.due_at_ms);
            stmt.bind_int64(11, stored_card.updated_at_ms);
            stmt.execute();
        }

        // 3. Append child review_logs
        {
            SqliteStmt stmt(*db_, R"sql(
                INSERT INTO review_logs (
                    card_id,
                    node_id,
                    template_id,
                    seed,
                    grade,
                    elapsed_days,
                    scheduled_days,
                    difficulty_before,
                    stability_before,
                    difficulty_after,
                    stability_after,
                    duration_ms,
                    reviewed_at_ms
                ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13);
            )sql");
            stmt.bind_text(1, stored_log.card_id);
            stmt.bind_text(2, stored_log.node_id);
            stmt.bind_text(3, stored_log.template_id);
            stmt.bind_int64(4, stored_log.seed);
            stmt.bind_int(5, stored_log.grade);
            stmt.bind_double(6, stored_log.elapsed_days);
            stmt.bind_double(7, stored_log.scheduled_days);
            stmt.bind_double(8, stored_log.difficulty_before);
            stmt.bind_double(9, stored_log.stability_before);
            stmt.bind_double(10, stored_log.difficulty_after);
            stmt.bind_double(11, stored_log.stability_after);
            stmt.bind_int64(12, stored_log.duration_ms);
            stmt.bind_int64(13, stored_log.reviewed_at_ms);
            stmt.execute();
            stored_log.log_id = db_->last_insert_rowid();
        }

        // 4. Touch profile_meta.updated_at_ms
        {
            SqliteStmt update_meta(*db_, "UPDATE profile_meta SET updated_at_ms = ?1 WHERE id = 1;");
            update_meta.bind_int64(1, now_ts);
            update_meta.execute();
        }

        tx.commit();
        return ReviewCommitResult{
            std::move(stored_progress),
            std::move(stored_card),
            std::move(stored_log),
        };
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

ProfileExport ProfileStore::export_snapshot() const {
    try {
        SqliteTransaction tx(*db_, SqliteTransaction::Mode::Deferred);
        ProfileExport snapshot;
        snapshot.export_format_version = kProfileExportFormatVersion;
        snapshot.exported_at_ms = current_epoch_ms();
        snapshot.profile_meta = get_meta();
        snapshot.node_progress = list_node_progress();
        snapshot.fsrs_cards = list_fsrs_cards();
        snapshot.review_logs = list_review_logs();
        tx.commit();
        return snapshot;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

ResetCounts ProfileStore::reset_progress(std::string_view confirm_token) {
    if (confirm_token != kResetConfirmToken) {
        throw StorageError(
            StorageErrorCode::ResetConfirmationRequired,
            "Reset rejected: confirm_token must be exactly \"RESET\"");
    }

    try {
        SqliteTransaction tx(*db_, SqliteTransaction::Mode::Immediate);

        ResetCounts counts;
        SqliteStmt(*db_, "DELETE FROM review_logs;").execute();
        counts.review_logs = db_->changes();

        SqliteStmt(*db_, "DELETE FROM fsrs_cards;").execute();
        counts.fsrs_cards = db_->changes();

        SqliteStmt(*db_, "DELETE FROM node_progress;").execute();
        counts.node_progress = db_->changes();

        SqliteStmt update_meta(*db_, "UPDATE profile_meta SET updated_at_ms = ?1 WHERE id = 1;");
        update_meta.bind_int64(1, current_epoch_ms());
        update_meta.execute();

        tx.commit();
        return counts;
    } catch (const SqliteError& ex) {
        throw StorageError(StorageErrorCode::DatabaseError, ex.what());
    }
}

} // namespace silicon_mind::storage
