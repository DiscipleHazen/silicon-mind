#pragma once

#include <sqlite3.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace silicon_mind::storage {

inline std::string path_to_utf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.u8string();
    std::string out;
    out.reserve(u8.size());
    for (const char8_t ch : u8) {
        out.push_back(static_cast<char>(ch));
    }
    return out;
}

class SqliteError : public std::runtime_error {
public:
    SqliteError(int sqlite_code, const std::string& message)
        : std::runtime_error(message), sqlite_code_(sqlite_code) {}

    [[nodiscard]] int sqlite_code() const noexcept { return sqlite_code_; }

private:
    int sqlite_code_;
};

class SqliteDb {
public:
    SqliteDb() = default;
    ~SqliteDb() { close(); }

    SqliteDb(const SqliteDb&) = delete;
    SqliteDb& operator=(const SqliteDb&) = delete;

    SqliteDb(SqliteDb&& other) noexcept : db_(std::exchange(other.db_, nullptr)) {}
    SqliteDb& operator=(SqliteDb&& other) noexcept {
        if (this != &other) {
            close();
            db_ = std::exchange(other.db_, nullptr);
        }
        return *this;
    }

    static SqliteDb open(const std::filesystem::path& path,
                         int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE) {
        SqliteDb instance;
        const std::string utf8_path = path_to_utf8(path);
        const int rc = sqlite3_open_v2(utf8_path.c_str(), &instance.db_, flags, nullptr);
        if (rc != SQLITE_OK) {
            std::string msg = "Failed to open SQLite database '" + utf8_path + "'";
            if (instance.db_ != nullptr) {
                const char* err = sqlite3_errmsg(instance.db_);
                if (err != nullptr) {
                    msg += ": ";
                    msg += err;
                }
                instance.close();
            }
            throw SqliteError(rc, msg);
        }
        return instance;
    }

    void close() noexcept {
        if (db_ != nullptr) {
            sqlite3_close_v2(db_);
            db_ = nullptr;
        }
    }

    [[nodiscard]] bool is_open() const noexcept { return db_ != nullptr; }
    [[nodiscard]] sqlite3* get() const noexcept { return db_; }

    [[nodiscard]] std::string last_error_message() const {
        if (db_ == nullptr) {
            return "database handle is closed";
        }
        const char* msg = sqlite3_errmsg(db_);
        return msg != nullptr ? std::string(msg) : std::string("unknown SQLite error");
    }

    [[nodiscard]] std::int64_t last_insert_rowid() const noexcept {
        return db_ != nullptr ? static_cast<std::int64_t>(sqlite3_last_insert_rowid(db_)) : 0;
    }

    [[nodiscard]] int changes() const noexcept {
        return db_ != nullptr ? sqlite3_changes(db_) : 0;
    }

private:
    sqlite3* db_ = nullptr;
};

class SqliteStmt {
public:
    SqliteStmt() = default;

    SqliteStmt(const SqliteDb& db, std::string_view sql) : db_(db.get()) {
        if (db_ == nullptr) {
            throw SqliteError(SQLITE_MISUSE, "Cannot prepare statement on closed SQLite handle");
        }
        const int rc = sqlite3_prepare_v2(
            db_,
            sql.data(),
            static_cast<int>(sql.size()),
            &stmt_,
            nullptr);
        if (rc != SQLITE_OK) {
            throw SqliteError(rc, "sqlite3_prepare_v2 failed: " + db.last_error_message());
        }
    }

    ~SqliteStmt() { finalize(); }

    SqliteStmt(const SqliteStmt&) = delete;
    SqliteStmt& operator=(const SqliteStmt&) = delete;

    SqliteStmt(SqliteStmt&& other) noexcept
        : db_(std::exchange(other.db_, nullptr)),
          stmt_(std::exchange(other.stmt_, nullptr)) {}

    SqliteStmt& operator=(SqliteStmt&& other) noexcept {
        if (this != &other) {
            finalize();
            db_ = std::exchange(other.db_, nullptr);
            stmt_ = std::exchange(other.stmt_, nullptr);
        }
        return *this;
    }

    void bind_int(int index, int value) {
        const int rc = sqlite3_bind_int(stmt_, index, value);
        check_bind(rc, "sqlite3_bind_int");
    }

    void bind_int64(int index, std::int64_t value) {
        const int rc = sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value));
        check_bind(rc, "sqlite3_bind_int64");
    }

    void bind_double(int index, double value) {
        const int rc = sqlite3_bind_double(stmt_, index, value);
        check_bind(rc, "sqlite3_bind_double");
    }

    void bind_text(int index, std::string_view value) {
        const int rc = sqlite3_bind_text(
            stmt_,
            index,
            value.empty() ? "" : value.data(),
            static_cast<int>(value.size()),
            SQLITE_TRANSIENT);
        check_bind(rc, "sqlite3_bind_text");
    }

    void bind_null(int index) {
        const int rc = sqlite3_bind_null(stmt_, index);
        check_bind(rc, "sqlite3_bind_null");
    }

    void bind_optional_int64(int index, const std::optional<std::int64_t>& value) {
        if (value.has_value()) {
            bind_int64(index, *value);
        } else {
            bind_null(index);
        }
    }

    // Returns true when a row is ready (SQLITE_ROW), false when done (SQLITE_DONE).
    bool step() {
        const int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) {
            return true;
        }
        if (rc == SQLITE_DONE) {
            return false;
        }
        throw SqliteError(rc, "sqlite3_step failed: " + error_message());
    }

    void execute() {
        while (step()) {
            // Drain any pragma/returning result rows.
        }
    }

    void reset() {
        const int rc = sqlite3_reset(stmt_);
        if (rc != SQLITE_OK) {
            throw SqliteError(rc, "sqlite3_reset failed: " + error_message());
        }
        const int clear_rc = sqlite3_clear_bindings(stmt_);
        if (clear_rc != SQLITE_OK) {
            throw SqliteError(clear_rc, "sqlite3_clear_bindings failed: " + error_message());
        }
    }

    [[nodiscard]] bool col_is_null(int col) const noexcept {
        return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
    }

    [[nodiscard]] int col_int(int col) const noexcept {
        return sqlite3_column_int(stmt_, col);
    }

    [[nodiscard]] std::int64_t col_int64(int col) const noexcept {
        return static_cast<std::int64_t>(sqlite3_column_int64(stmt_, col));
    }

    [[nodiscard]] std::optional<std::int64_t> col_optional_int64(int col) const noexcept {
        if (col_is_null(col)) {
            return std::nullopt;
        }
        return col_int64(col);
    }

    [[nodiscard]] double col_double(int col) const noexcept {
        return sqlite3_column_double(stmt_, col);
    }

    [[nodiscard]] std::string col_text(int col) const {
        const unsigned char* text = sqlite3_column_text(stmt_, col);
        const int bytes = sqlite3_column_bytes(stmt_, col);
        if (text == nullptr || bytes <= 0) {
            return {};
        }
        return std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(bytes));
    }

private:
    void finalize() noexcept {
        if (stmt_ != nullptr) {
            sqlite3_finalize(stmt_);
            stmt_ = nullptr;
        }
    }

    [[nodiscard]] std::string error_message() const {
        if (db_ == nullptr) {
            return "database handle is null";
        }
        const char* msg = sqlite3_errmsg(db_);
        return msg != nullptr ? std::string(msg) : std::string("unknown SQLite error");
    }

    void check_bind(int rc, const char* fn_name) const {
        if (rc != SQLITE_OK) {
            throw SqliteError(rc, std::string(fn_name) + " failed: " + error_message());
        }
    }

    sqlite3* db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
};

class SqliteTransaction {
public:
    enum class Mode {
        Deferred,
        Immediate,
    };

    explicit SqliteTransaction(const SqliteDb& db, Mode mode = Mode::Immediate)
        : db_(db), active_(true) {
        SqliteStmt begin_stmt(
            db_,
            mode == Mode::Immediate ? "BEGIN IMMEDIATE;" : "BEGIN DEFERRED;");
        begin_stmt.execute();
    }

    ~SqliteTransaction() {
        if (active_) {
            try {
                SqliteStmt rollback_stmt(db_, "ROLLBACK;");
                rollback_stmt.execute();
            } catch (...) {
                // Swallow exceptions during stack unwinding.
            }
        }
    }

    SqliteTransaction(const SqliteTransaction&) = delete;
    SqliteTransaction& operator=(const SqliteTransaction&) = delete;

    void commit() {
        if (!active_) {
            return;
        }
        SqliteStmt commit_stmt(db_, "COMMIT;");
        commit_stmt.execute();
        active_ = false;
    }

    void rollback() {
        if (!active_) {
            return;
        }
        SqliteStmt rollback_stmt(db_, "ROLLBACK;");
        rollback_stmt.execute();
        active_ = false;
    }

private:
    const SqliteDb& db_;
    bool active_ = false;
};

} // namespace silicon_mind::storage
