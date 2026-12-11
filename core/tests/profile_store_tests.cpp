#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ipc/ipc_router.hpp"
#include "ipc/profile_handlers.hpp"
#include "storage/profile_manager.hpp"
#include "storage/profile_store.hpp"
#include "storage/profile_types.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

using silicon_mind::ipc::IpcRouter;
using silicon_mind::ipc::register_profile_handlers;
using silicon_mind::storage::CreateProfileOptions;
using silicon_mind::storage::FsrsCardRecord;
using silicon_mind::storage::NodeProgress;
using silicon_mind::storage::ProfileManager;
using silicon_mind::storage::ProfileMeta;
using silicon_mind::storage::ProfileStore;
using silicon_mind::storage::ReviewLogRecord;
using silicon_mind::storage::StorageError;
using silicon_mind::storage::StorageErrorCode;

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& prefix = "sm_storage_test_") {
        static std::atomic<std::uint64_t> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto id = counter.fetch_add(1, std::memory_order_relaxed);
        path_ = std::filesystem::temp_directory_path() /
                (prefix + std::to_string(stamp) + "_" + std::to_string(id));
        std::filesystem::create_directories(path_);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

nlohmann::json call_rpc(const IpcRouter& router, const std::string& method, const nlohmann::json& params) {
    const nlohmann::json req{
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", method},
        {"params", params},
    };
    return router.dispatch_json(req);
}

void seed_sample_progress(ProfileStore& store) {
    NodeProgress np;
    np.node_id = "discrete_math.permutations_intro";
    np.mastery = 0.78;
    np.attempts = 4;
    np.correct_attempts = 3;
    np.primer_completed = true;
    np.last_practiced_at_ms = 1765400001000LL;
    np.updated_at_ms = 1765400001000LL;
    store.upsert_node_progress(np);

    FsrsCardRecord card;
    card.card_id = "discrete_math.permutations_intro::tpl_perm_overflow_hunt_02";
    card.node_id = np.node_id;
    card.template_id = "tpl_perm_overflow_hunt_02";
    card.state = 2;
    card.difficulty = 5.12;
    card.stability = 3.45;
    card.reps = 2;
    card.lapses = 0;
    card.last_review_at_ms = 1765400001000LL;
    card.due_at_ms = 1765698081000LL;
    card.updated_at_ms = 1765400001000LL;
    store.upsert_fsrs_card(card);

    ReviewLogRecord log;
    log.card_id = card.card_id;
    log.node_id = np.node_id;
    log.template_id = card.template_id;
    log.seed = 424242LL;
    log.grade = 3;
    log.elapsed_days = 1.25;
    log.scheduled_days = 3.45;
    log.difficulty_before = 5.40;
    log.stability_before = 1.50;
    log.difficulty_after = 5.12;
    log.stability_after = 3.45;
    log.duration_ms = 18500;
    log.reviewed_at_ms = 1765400001000LL;
    const auto inserted_id = store.append_review_log(log);
    REQUIRE(inserted_id >= 1);
}

} // namespace

TEST_CASE("ProfileStore configures WAL mode, foreign keys, and schema with preferences_json", "[storage][sqlite]") {
    ScopedTempDir tmp;
    const auto db_path = tmp.path() / "lab-alpha.sqlite";

    ProfileStore store = ProfileStore::open(db_path);
    REQUIRE(store.journal_mode() == "wal");
    REQUIRE(store.foreign_keys_enabled());

    ProfileMeta meta;
    meta.profile_slug = "lab-alpha";
    meta.display_name = "Lab Alpha";
    meta.preferences_json = R"({"editor_font_size":14,"audio_sfx":true})";
    store.init_meta(meta);

    const auto loaded_meta = store.get_meta();
    REQUIRE(loaded_meta.profile_slug == "lab-alpha");
    REQUIRE(loaded_meta.display_name == "Lab Alpha");
    REQUIRE(loaded_meta.desired_retention == Catch::Approx(0.90));
    REQUIRE(loaded_meta.theme == "silicon-studio");
    REQUIRE(loaded_meta.textures_enabled);
    REQUIRE(loaded_meta.preferences_json == R"({"editor_font_size":14,"audio_sfx":true})");

    const nlohmann::json meta_json = loaded_meta;
    REQUIRE(meta_json.at("preferences_json") == R"({"editor_font_size":14,"audio_sfx":true})");
}

TEST_CASE("ProfileStore enforces foreign key constraints on fsrs_cards and review_logs", "[storage][sqlite][fk]") {
    ScopedTempDir tmp;
    ProfileStore store = ProfileStore::open(tmp.path() / "fk-test.sqlite");

    ProfileMeta meta;
    meta.profile_slug = "fk-test";
    meta.display_name = "FK Test";
    store.init_meta(meta);

    SECTION("orphan fsrs_card fails foreign key check") {
        FsrsCardRecord orphan;
        orphan.card_id = "orphan_card";
        orphan.node_id = "nonexistent.node";
        orphan.template_id = "tpl_01";
        orphan.due_at_ms = 1765400000000LL;
        REQUIRE_THROWS_AS(store.upsert_fsrs_card(orphan), StorageError);
    }

    SECTION("orphan review_log fails foreign key check") {
        NodeProgress np;
        np.node_id = "digital_logic.bitwise_basics";
        store.upsert_node_progress(np);

        ReviewLogRecord orphan_log;
        orphan_log.card_id = "nonexistent_card";
        orphan_log.node_id = np.node_id;
        orphan_log.template_id = "tpl_01";
        orphan_log.grade = 3;
        REQUIRE_THROWS_AS(store.append_review_log(orphan_log), StorageError);
    }
}

TEST_CASE("ProfileStore supports create -> write -> reopen -> export -> rejected reset -> confirmed reset", "[storage][lifecycle]") {
    ScopedTempDir tmp;
    const auto db_path = tmp.path() / "vertical-slice.sqlite";

    // 1. Create & write
    {
        ProfileStore store = ProfileStore::open(db_path);
        ProfileMeta meta;
        meta.profile_slug = "vertical-slice";
        meta.display_name = "Vertical Slice Learner";
        store.init_meta(meta);
        seed_sample_progress(store);
    }

    // 2. Reopen from disk & verify persistence + export
    {
        ProfileStore reopened = ProfileStore::open(db_path);
        REQUIRE(reopened.journal_mode() == "wal");
        REQUIRE(reopened.foreign_keys_enabled());

        const auto summary = reopened.get_summary();
        REQUIRE(summary.meta.profile_slug == "vertical-slice");
        REQUIRE(summary.meta.preferences_json == "{}");
        REQUIRE(summary.node_count == 1);
        REQUIRE(summary.card_count == 1);
        REQUIRE(summary.review_count == 1);

        const auto snapshot = reopened.export_snapshot();
        REQUIRE(snapshot.export_format_version == 1);
        REQUIRE(snapshot.profile_meta.display_name == "Vertical Slice Learner");
        REQUIRE(snapshot.node_progress.size() == 1);
        REQUIRE(snapshot.node_progress[0].mastery == Catch::Approx(0.78));
        REQUIRE(snapshot.node_progress[0].primer_completed);
        REQUIRE(snapshot.fsrs_cards.size() == 1);
        REQUIRE(snapshot.fsrs_cards[0].stability == Catch::Approx(3.45));
        REQUIRE(snapshot.review_logs.size() == 1);
        REQUIRE(snapshot.review_logs[0].seed == 424242LL);

        // 3. Rejected reset without exact "RESET" token
        REQUIRE_THROWS_AS(reopened.reset_progress(""), StorageError);
        REQUIRE_THROWS_AS(reopened.reset_progress("reset"), StorageError);
        REQUIRE_THROWS_AS(reopened.reset_progress(" RESET "), StorageError);
        REQUIRE_THROWS_AS(reopened.reset_progress("CONFIRM"), StorageError);

        // Verify nothing was deleted
        const auto after_rejected = reopened.get_summary();
        REQUIRE(after_rejected.node_count == 1);
        REQUIRE(after_rejected.card_count == 1);
        REQUIRE(after_rejected.review_count == 1);

        // 4. Confirmed reset with exact "RESET"
        const auto cleared = reopened.reset_progress("RESET");
        REQUIRE(cleared.node_progress == 1);
        REQUIRE(cleared.fsrs_cards == 1);
        REQUIRE(cleared.review_logs == 1);
    }

    // 5. Reopen again after confirmed reset: learning tables empty, profile_meta intact
    {
        ProfileStore after_reset = ProfileStore::open(db_path);
        const auto summary = after_reset.get_summary();
        REQUIRE(summary.meta.profile_slug == "vertical-slice");
        REQUIRE(summary.meta.display_name == "Vertical Slice Learner");
        REQUIRE(summary.node_count == 0);
        REQUIRE(summary.card_count == 0);
        REQUIRE(summary.review_count == 0);
    }
}

TEST_CASE("ProfileStore handles Unicode paths on Windows via UTF-8 conversion", "[storage][utf8]") {
    ScopedTempDir tmp("sm_utf8_");
    const std::filesystem::path unicode_dir = tmp.path() / std::filesystem::path(u8"lab_λ_α");
    const std::filesystem::path db_path = unicode_dir / "unicode-profile.sqlite";

    ProfileStore store = ProfileStore::open(db_path);
    ProfileMeta meta;
    meta.profile_slug = "unicode-profile";
    meta.display_name = "Lambda Lab";
    store.init_meta(meta);
    REQUIRE(store.get_meta().display_name == "Lambda Lab");
}

TEST_CASE("ProfileStore prepared statements resist SQL injection payloads", "[storage][security]") {
    ScopedTempDir tmp;
    ProfileStore store = ProfileStore::open(tmp.path() / "sqli.sqlite");

    const std::string evil_name = "Learner'; DROP TABLE node_progress; --";
    const std::string evil_node = "node'; DELETE FROM profile_meta; --";

    ProfileMeta meta;
    meta.profile_slug = "sqli";
    meta.display_name = evil_name;
    store.init_meta(meta);

    NodeProgress np;
    np.node_id = evil_node;
    np.mastery = 0.5;
    store.upsert_node_progress(np);

    REQUIRE(store.get_meta().display_name == evil_name);
    const auto fetched = store.get_node_progress(evil_node);
    REQUIRE(fetched.has_value());
    REQUIRE(fetched->node_id == evil_node);
}

TEST_CASE("profile.* JSON-RPC IPC handlers end-to-end", "[ipc][profile]") {
    ScopedTempDir tmp;
    ProfileManager manager(tmp.path());
    IpcRouter router;
    register_profile_handlers(router, manager);

    REQUIRE(router.has_method("profile.list"));
    REQUIRE(router.has_method("profile.create"));
    REQUIRE(router.has_method("profile.select"));
    REQUIRE(router.has_method("profile.export_json"));
    REQUIRE(router.has_method("profile.reset"));

    // Empty initial state
    {
        const auto res = call_rpc(router, "profile.list", nlohmann::json::object());
        REQUIRE(res.contains("result"));
        REQUIRE(res.at("result").at("active_profile_slug").is_null());
        REQUIRE(res.at("result").at("profiles").empty());

        const auto exp_err = call_rpc(router, "profile.export_json", nlohmann::json::object());
        REQUIRE(exp_err.at("error").at("code") == silicon_mind::ipc::kNoActiveProfile);
    }

    // Reject path traversal & reserved slugs
    for (const std::string bad_slug : {"../escape", "dir/sub", "a\\b", "has space", "UPPER", "con", "nul"}) {
        const auto res = call_rpc(router, "profile.create", {
            {"display_name", "Bad Slug Test"},
            {"profile_slug", bad_slug},
        });
        REQUIRE(res.contains("error"));
        REQUIRE(res.at("error").at("code") == silicon_mind::ipc::kInvalidParams);
    }

    // Create first profile (auto-selected)
    {
        const auto res = call_rpc(router, "profile.create", {
            {"display_name", "Systems Bench 1"},
            {"desired_retention", 0.92},
        });
        REQUIRE(res.contains("result"));
        REQUIRE(res.at("result").at("selected") == true);
        const auto& profile = res.at("result").at("profile");
        REQUIRE(profile.at("profile_slug") == "systems-bench-1");
        REQUIRE(profile.at("display_name") == "Systems Bench 1");
        REQUIRE(profile.at("desired_retention").get<double>() == Catch::Approx(0.92));
        REQUIRE(profile.at("preferences_json") == "{}");
    }

    // Duplicate create rejected with -32002
    {
        const auto dup = call_rpc(router, "profile.create", {
            {"display_name", "Duplicate"},
            {"profile_slug", "systems-bench-1"},
        });
        REQUIRE(dup.at("error").at("code") == silicon_mind::ipc::kProfileAlreadyExists);
    }

    // Create second profile without selecting
    {
        const auto res = call_rpc(router, "profile.create", {
            {"display_name", "Second Lab"},
            {"profile_slug", "second_lab"},
            {"select", false},
        });
        REQUIRE(res.contains("result"));
        REQUIRE(res.at("result").at("selected") == false);
        REQUIRE(manager.active_profile_slug() == std::optional<std::string>("systems-bench-1"));
    }

    // Seed progress into active store and drop stray sidecar/non-sqlite files in profiles dir
    REQUIRE(manager.active_store() != nullptr);
    seed_sample_progress(*manager.active_store());
    {
        std::ofstream(tmp.path() / "stray.sqlite.bak") << "not a profile";
        std::ofstream(tmp.path() / "fake.sqlite-wal") << "sidecar";
        std::ofstream(tmp.path() / "fake.sqlite-shm") << "sidecar";
    }

    // profile.list skips sidecars, reuses active_store_, and lists both valid profiles
    {
        const auto listed = call_rpc(router, "profile.list", nlohmann::json::object());
        REQUIRE(listed.contains("result"));
        REQUIRE(listed.at("result").at("active_profile_slug") == "systems-bench-1");
        const auto& profiles = listed.at("result").at("profiles");
        REQUIRE(profiles.size() == 2);
    }

    // profile.select missing profile returns -32001
    {
        const auto missing = call_rpc(router, "profile.select", {{"profile_slug", "does-not-exist"}});
        REQUIRE(missing.at("error").at("code") == silicon_mind::ipc::kProfileNotFound);
    }

    // Switch active profile to second_lab, then back to systems-bench-1
    {
        const auto sel2 = call_rpc(router, "profile.select", {{"profile_slug", "second_lab"}});
        REQUIRE(sel2.at("result").at("active_profile_slug") == "second_lab");

        const auto sel1 = call_rpc(router, "profile.select", {{"profile_slug", "systems-bench-1"}});
        REQUIRE(sel1.at("result").at("active_profile_slug") == "systems-bench-1");
        REQUIRE(sel1.at("result").at("profile").at("node_count") == 1);
        REQUIRE(sel1.at("result").at("profile").at("card_count") == 1);
        REQUIRE(sel1.at("result").at("profile").at("review_count") == 1);
    }

    // profile.export_json returns all 4 tables
    {
        const auto exported = call_rpc(router, "profile.export_json", nlohmann::json::object());
        REQUIRE(exported.contains("result"));
        const auto& data = exported.at("result");
        REQUIRE(data.at("export_format_version") == 1);
        REQUIRE(data.at("profile_meta").at("profile_slug") == "systems-bench-1");
        REQUIRE(data.at("profile_meta").at("preferences_json") == "{}");
        REQUIRE(data.at("node_progress").size() == 1);
        REQUIRE(data.at("fsrs_cards").size() == 1);
        REQUIRE(data.at("review_logs").size() == 1);
    }

    // profile.reset strictly rejects missing/wrong/non-string confirm_token
    const nlohmann::json invalid_reset_payloads = nlohmann::json::array({
        nlohmann::json::object(),
        nlohmann::json{{"confirm_token", ""}},
        nlohmann::json{{"confirm_token", "reset"}},
        nlohmann::json{{"confirm_token", " RESET "}},
        nlohmann::json{{"confirm_token", true}},
        nlohmann::json{{"confirm_token", 123}},
    });
    for (const auto& payload : invalid_reset_payloads) {
        const auto rej = call_rpc(router, "profile.reset", payload);
        REQUIRE(rej.contains("error"));
        REQUIRE(rej.at("error").at("code") == silicon_mind::ipc::kResetConfirmationRequired);
    }

    // Confirm nothing was wiped by rejected resets
    {
        const auto exported = call_rpc(router, "profile.export_json", nlohmann::json::object());
        REQUIRE(exported.at("result").at("node_progress").size() == 1);
        REQUIRE(exported.at("result").at("fsrs_cards").size() == 1);
        REQUIRE(exported.at("result").at("review_logs").size() == 1);
    }

    // Confirmed profile.reset with exact "RESET"
    {
        const auto ok = call_rpc(router, "profile.reset", {{"confirm_token", "RESET"}});
        REQUIRE(ok.contains("result"));
        REQUIRE(ok.at("result").at("reset") == true);
        REQUIRE(ok.at("result").at("profile_slug") == "systems-bench-1");
        REQUIRE(ok.at("result").at("cleared").at("node_progress") == 1);
        REQUIRE(ok.at("result").at("cleared").at("fsrs_cards") == 1);
        REQUIRE(ok.at("result").at("cleared").at("review_logs") == 1);
    }

    // Verify export reflects empty progress while keeping profile_meta intact
    {
        const auto exported = call_rpc(router, "profile.export_json", nlohmann::json::object());
        REQUIRE(exported.at("result").at("profile_meta").at("profile_slug") == "systems-bench-1");
        REQUIRE(exported.at("result").at("node_progress").empty());
        REQUIRE(exported.at("result").at("fsrs_cards").empty());
        REQUIRE(exported.at("result").at("review_logs").empty());
    }
}
