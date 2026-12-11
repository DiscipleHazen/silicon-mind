# Silicon Mind — Engineering & AI Work Log

> **Protocol:** Append a new entry at the bottom of this file after every verified milestone. Never rewrite past entries. Before starting a new session, read the last 3 entries.

### Entry Template
```markdown
## Entry #XXX — YYYY-MM-DD — [Short Title]
- **Phase / Step:** Phase X, Step X.Y
- **Files Touched:** `path/a`, `path/b`
- **Summary:** Concise bullet list of what was built or changed.
- **Key Decisions:** Any architecture or tradeoff choices made.
- **Verification:** Exact commands run + PASS/FAIL output.
- **Next Immediate Step:** Exact next task and target files.
```

---

## Entry #001 — 2026-12-10 — Phase 0 Bootstrap & Contracts Locked
- **Phase / Step:** Phase 0 (Architecture, Schemas & Agent Rules)
- **Files Touched:**
  - `AGENTS.md`
  - `.agents/rules/silicon-mind-core.md`, `.agents/rules/cpp-engine.md`, `.agents/rules/ui-and-visualizers.md`
  - `.agents/skills/add-node/SKILL.md`, `.agents/skills/log-work/SKILL.md`
  - `docs/ARCHITECTURE.md`, `docs/DEV_LOG.md`, `docs/modules/01_vertical_slice_spec.md`
  - `content/schema/node.schema.json`, `content/schema/template.schema.json`, `content/schema/systems_lens.schema.json`
  - `content/graph_edges.json`
  - `content/subjects/discrete_math/nodes/permutations_intro.json`
  - `content/subjects/discrete_math/templates/tpl_perm_overflow_hunt_02.json`
  - `scripts/validate_content.py`
- **Summary:**
  - Locked app name (**Silicon Mind**) and **Hybrid Desktop Stack** (C++20 + CMake + SQLite3 + `webview/webview` + Vite/React/TS).
  - Defined the 6-tier, 22-subject Complexity Hierarchy with **open-access non-linear exploration**, **atomic node granularity**, and **college-style Review Primers**.
  - Authored Draft 2020-12 JSON Schemas for Curriculum Nodes, Parameterized Problem Templates (9 modes), and the Universal Systems Lens (6 visualizers).
  - Configured Antigravity `.agents/rules/` and `.agents/skills/` plus automated Python content validation.
- **Key Decisions:**
  - Adopted FSRS-6 (21 parameters) over FSRS-5/SM-2.
  - Chose soft prerequisite scaffolding + Review Primers over hard node locking so learners can explore any tier freely while the map progressively illuminates.
- **Verification:** `python scripts/validate_content.py` -> PASS (schemas, starter graph, sample node, and sample template validated).
- **Next Immediate Step:** Begin **Phase 1, Step 1.1** (`docs/modules/01_vertical_slice_spec.md`): initialize root `CMakeLists.txt`, `core/` C++20 library targets, and minimal `webview` window serving `ui/`.

---

## Entry #002 — 2026-12-10 — Phase 1, Step 1.1 Build Scaffold, Native WebView & system.ping IPC
- **Phase / Step:** Phase 1, Step 1.1 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `CMakeLists.txt`, `cmake/Dependencies.cmake`, `cmake/CopyUiDist.cmake`
  - `core/CMakeLists.txt`, `core/main.cpp`
  - `core/ipc/ipc_router.hpp`, `core/ipc/ipc_router.cpp`, `core/ipc/system_handlers.hpp`, `core/ipc/system_handlers.cpp`
  - `core/app/local_asset_server.hpp`, `core/app/local_asset_server.cpp`
  - `core/tests/ipc_router_tests.cpp`
  - `ui/` (Vite React-TS scaffold + `ui/package.json`, `ui/index.html`, `ui/src/ipc/types.ts`, `ui/src/ipc/bridge.ts`, `ui/src/index.css`, `ui/src/App.tsx`)
  - `docs/DEV_LOG.md`
- **Summary:**
  - Initialized root C++20 CMake build targeting **Visual Studio 18 2026 (MSVC 19.52 x64)** with `FetchContent` for `nlohmann_json` (`v3.12.0`), official `sqlite3` amalgamation (`3.55.0`), `webview/webview` (`0.12.0` with built-in WebView2 loader), and `Catch2` (`v3.16.1`).
  - Built decoupled pure C++20 library `silicon_mind_ipc` (zero GUI/WebView dependencies) implementing JSON-RPC 2.0 routing (`IpcRouter`) and `system.ping` (`status: "ok"`, `engine: "silicon-mind-core"`, `cpp_standard: 202002`).
  - Built native `WIN32` desktop shell `silicon_mind.exe` (`1440x900`, title `"Silicon Mind"`) binding `window.silicon_mind_rpc`, serving Vite HMR in Debug (`http://localhost:5173`) and bundled `ui/dist/` over a RAII loopback HTTP server (`LocalAssetServer`, `127.0.0.1:0`, `WinsockGuard`, `closesocket()`, `Connection: close`) in Release/`--dist` mode, plus headless `--check-ping` self-test support.
  - Scaffolded Vite + React + TypeScript `ui/` styled in the Silicon Mind dark-lab theme with typed JSON-RPC bridge (`ui/src/ipc/bridge.ts`) and live `"Connected to Silicon Mind C++20 Core"` status badge + latency/payload inspector.
- **Key Decisions:**
  - Served bundled `ui/dist/` via a minimal RAII loopback server (`LocalAssetServer`) with per-connection worker threads and `Connection: close` to avoid WebView2 `file://` ES-module CORS blocks and `NavigateToString` 2 MB caps in future steps (Monaco/KaTeX).
  - Kept `WIN32_LEAN_AND_MEAN` scoped exclusively to `local_asset_server.cpp` so `webview.h` COM/Windows headers compile cleanly under MSVC `/W4 /permissive- /Zc:__cplusplus /utf-8`.
  - Set `CMAKE_POLICY_VERSION_MINIMUM 3.5` for CMake 4.4.4 compatibility with fetched third-party dependencies.
- **Verification:**
  - `npm --prefix ui run typecheck` -> PASS
  - `npm --prefix ui run build` -> PASS (`ui/dist/` built in 155ms)
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS (`MSWebView2`, `nlohmann_json`, `sqlite3`, `Catch2` resolved)
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (3/3 tests passed)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (3/3 tests passed)
  - `build\bin\Debug\silicon_mind.exe --check-ping` & `build\bin\Release\silicon_mind.exe --check-ping` -> PASS (exit code `0`, `ui/dist/index.html` synced beside both binaries)
  - `python scripts/validate_content.py` -> PASS (5 graph nodes, 1 node file, 1 template)
  - Live desktop GUI window test on local desktop pending user manual launch.
- **Next Immediate Step:** User verifies live desktop window (`build\bin\Release\silicon_mind.exe`), then proceed to **Phase 1, Step 1.2** (`core/storage/` SQLite Local Profile Manager + `profile.*` IPC handlers).

---

## Entry #003 — 2026-12-10 — Step 1.1 UI Restyle to Silicon Studio v2 & Settings Drawer Stub
- **Phase / Step:** Phase 1, Step 1.1 (Design System Alignment — Silicon Studio v2)
- **Files Touched:**
  - `ui/index.html`
  - `ui/src/main.tsx`
  - `ui/src/App.tsx`
  - `ui/src/index.css`
  - `ui/src/components/SettingsDrawer.tsx`
  - `docs/DEV_LOG.md`
- **Summary:**
  - Imported `ui/src/styles/tokens.css` as the sole color/surface/radius token source in `ui/src/main.tsx` and set default `data-theme="silicon-studio"` and `data-textures="on"` attributes on `<html>` in `ui/index.html`.
  - Resolved all 54 `scripts/check_design.py` violations across `ui/src/App.tsx` and `ui/src/index.css` (removed all raw hex/`rgba()` values, `backdrop-filter: blur`, neon `box-shadow`, and `>4px` floating card radii).
  - Refactored the Step 1.1 screen into a full-bleed docked Silicon Studio v2 matte-graphite workstation (`.sm-toolbar`, `.sm-workstation-canvas`, `.sm-splitter`, `1px` hairlines, compact `26px` controls) with an understated live `system.ping` Core status indicator (zero `SYNC ms`, `MAPPED`, or `MSVC` clutter).
  - Implemented a working right-docked Settings (`⚙`) drawer stub (`ui/src/components/SettingsDrawer.tsx`) switching all 4 `data-theme` presets (`silicon-studio`, `oscilloscope-amber`, `monochrome-lab`, `high-contrast`) and toggling `data-textures` (`on`/`off`) live on `document.documentElement`.
- **Key Decisions:**
  - Scoped each theme preview swatch in `SettingsDrawer.tsx` with its own `data-theme={preset.id}` attribute so live swatch colors resolve directly from `tokens.css` with zero hardcoded hex literals.
  - Kept Settings state ephemeral in React for Step 1.1 (`data-theme` / `data-textures` live preview only), deferring SQLite profile persistence strictly to Step 1.2 per `AGENTS.md`.
  - Used `cmake --build build --config Release --target silicon_mind --clean-first` followed by `cmake --build build --config Release --parallel` so `CopyUiDist.cmake` synced the refreshed `ui/dist/` assets alongside `build/bin/Release/silicon_mind.exe`.
- **Verification:**
  - `python scripts/check_design.py` -> PASS (`7 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`, 0 violations)
  - `python scripts/validate_content.py` -> PASS (`5 graph nodes, 1 node file(s), 1 template(s)`)
  - `npm --prefix ui run typecheck` -> PASS (`tsc -b --noEmit`, 0 errors)
  - `npm --prefix ui run build` -> PASS (`ui/dist/` built in 121ms: `index-DIO0tqgp.css`, `index-CM1UkIzj.js`)
  - `cmake --build build --config Release --target silicon_mind --clean-first` -> PASS (0 warnings, 0 errors, `ui/dist` synced)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors, `silicon_mind.exe` & `silicon_mind_ipc_tests.exe`)
  - `.\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (exit code `0`)
- **Next Immediate Step:** User launches `build\bin\Release\silicon_mind.exe` to visually verify the Silicon Studio v2 restyle and live Settings (`⚙`) theme/texture switching, then proceed to **Phase 1, Step 1.2** (`core/storage/` SQLite Local Profile Manager + `profile.*` IPC handlers).

---

## Entry #004 — 2026-12-10 — Phase 1, Step 1.2 SQLite Local Profile Manager & profile.* IPC Handlers
- **Phase / Step:** Phase 1, Step 1.2 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `core/storage/sqlite_raii.hpp` (new)
  - `core/storage/profile_types.hpp` (new)
  - `core/storage/profile_store.hpp`, `core/storage/profile_store.cpp` (new)
  - `core/storage/profile_manager.hpp`, `core/storage/profile_manager.cpp` (new)
  - `core/ipc/ipc_router.hpp`, `core/ipc/ipc_router.cpp` (modified)
  - `core/ipc/profile_handlers.hpp`, `core/ipc/profile_handlers.cpp` (new)
  - `core/CMakeLists.txt`, `core/main.cpp` (modified)
  - `core/tests/profile_store_tests.cpp` (new)
  - `docs/DEV_LOG.md`
- **Summary:**
  - Built pure C++20 static library `silicon_mind_storage` (zero GUI/WebView/Windows dependencies) implementing RAII SQLite wrappers (`SqliteDb`, `SqliteStmt`, `SqliteTransaction`), value structs/JSON serializers (`profile_types.hpp`), single-DB `ProfileStore`, and directory-scoped `ProfileManager` for zero-PII local `.sqlite` profiles under `data/profiles/`.
  - Enforced 100% prepared statements (`sqlite3_prepare_v2` + `SQLITE_TRANSIENT` text binding, zero `sqlite3_exec`), UTF-8 `u8string()` path conversion for `sqlite3_open_v2()` on Windows, `PRAGMA foreign_keys = ON;`, and `PRAGMA journal_mode = WAL;`.
  - Created schema tables `profile_meta` (including `preferences_json TEXT NOT NULL DEFAULT '{}'` for forward-compatible Settings persistence), `node_progress`, `fsrs_cards`, and `review_logs` with cascading foreign keys and indexes.
  - Added structured `IpcError` codes (`-32602`, `-32001..-32004`) to `IpcRouter` and implemented + registered `profile.list`, `profile.create`, `profile.select`, `profile.export_json`, and `profile.reset` (strictly rejecting reset unless `confirm_token == "RESET"` in both the IPC handler and `ProfileStore`).
  - Wired `ProfileManager` and `register_profile_handlers()` into `core/main.cpp` with `SILICON_MIND_PROFILES_DIR` -> workspace `data/profiles/` -> `<exe_dir>/data/profiles/` resolution.
  - Added Catch2 test executable `silicon_mind_storage_tests` covering WAL/FK pragmas, foreign-key constraint enforcement, `create -> write -> reopen -> export -> rejected reset -> confirmed reset`, UTF-8 Unicode paths, SQL injection resilience, sidecar `.sqlite-wal`/`.sqlite-shm` filtering + `active_store_` reuse, and end-to-end `profile.*` JSON-RPC IPC calls.
- **Key Decisions:**
  - Forward-declared `SqliteDb` behind `std::unique_ptr<SqliteDb>` in `profile_store.hpp` so `sqlite3.h` stays strictly private to `silicon_mind_storage` and never leaks into `core/ipc/` or `core/main.cpp`.
  - Confirmed `profile.reset` atomically deletes `review_logs`, `fsrs_cards`, and `node_progress` in child-to-parent order inside `BEGIN IMMEDIATE` while keeping `profile_meta` intact and updating `updated_at_ms`.
  - Enforced exact `.sqlite` extension matching in `ProfileManager::list_profiles()` to ignore `-wal`/`-shm` sidecars and reused `active_store_` when summarizing/exporting/resetting the active profile.
- **Verification:**
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (9/9 tests passed, 0.24s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (9/9 tests passed, 0.22s)
  - `.\build\bin\Debug\silicon_mind.exe --check-ping` & `.\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (exit code `0`)
  - `python scripts/validate_content.py` -> PASS (`5 graph nodes, 1 node file(s), 1 template(s)`)
  - `python scripts/check_design.py` -> PASS (`7 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`)
  - Storage hygiene check (`core/storage/` grep for `webview|windows.h|sqlite3_exec` & `Test-Path data\profiles`) -> PASS (0 matches, no stray profile files created)
- **Next Immediate Step:** Begin **Phase 1, Step 1.3** (`core/fsrs/` pure C++20 21-parameter FSRS-6 scheduler + Catch2 reference test vectors).

---

## Entry #005 — 2026-12-10 — Phase 1, Step 1.3 Pure C++20 21-Parameter FSRS-6 Scheduler & Catch2 Suite
- **Phase / Step:** Phase 1, Step 1.3 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `core/fsrs/fsrs_types.hpp` (new)
  - `core/fsrs/fsrs6_scheduler.hpp` (new)
  - `core/fsrs/fsrs6_scheduler.cpp` (new)
  - `core/tests/fsrs6_scheduler_tests.cpp` (new)
  - `core/CMakeLists.txt` (modified)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Built pure C++20 static library `silicon_mind_fsrs` (standard library only: zero GUI, WebView, Windows, JSON, or SQLite dependencies) implementing the complete 21-parameter FSRS-6 model (`w[0..20]`) in `silicon_mind::fsrs::Fsrs6Scheduler`.
  - Implemented trainable power-law forgetting curve decay (`w[20]`, `decay = -w[20]`, `factor = 0.9^(-1/w[20]) - 1`), initial stability/difficulty (`w[0..5]`), linear-damped difficulty updates with mean reversion (`w[6..7]`), long-term recall stability (`w[8..10]`, `w[15..16]`), post-lapse stability with FSRS-6 upper cap `S / exp(w[17] * w[18])` (`w[11..14]`, `w[17..18]`), and same-day short-term stability (`w[17..19]` with `max(s_inc, 1.0)` floor for Good/Easy).
  - Implemented `init_card`, `next_state`, `retrievability`, `next_interval` (continuous `double` days with retention clamped to `[0.70, 0.97]`, default `0.90`), `next_interval_rounded_days` (`std::lround` clamped to `[1, floor(max_interval_days_)]`), atomic `review` (populating pre-review retrievability on same-day reviews as well as long-term reviews), and `preview_grades`.
  - Added Catch2 executable `silicon_mind_fsrs_tests` verifying reference FSRS-6 test vectors within `1e-4`, `Again < Hard < Good < Easy` monotonicity across new/long-term/same-day regimes, `w[20]` forgetting curve properties, retention scaling/clamping, 200-step lapse/Easy stress stability, `+Inf` intermediate overflow clamping, and invalid/non-finite argument rejection.
- **Key Decisions:**
  - Passed unclamped `D0_raw(4)` into difficulty mean reversion before clamping final `D'` to `[1.0, 10.0]` for exact parity with official `fsrs-rs` and `py-fsrs` FSRS-6 reference implementations.
  - Returned continuous `double` days from `next_interval(...)` (plus a separate `next_interval_rounded_days(...)` helper) so exact inverse symmetry `R(I(S, r), S) == r`, `I(S, 0.90) == S`, and strict sub-day monotonicity hold cleanly and align with `ReviewLogRecord::scheduled_days`.
  - Clamped intermediate `+Inf` stability overflows to `kMaxStability` (while rejecting `NaN` with `std::invalid_argument`) and short-circuited `next_recall_stability` when `1 - R <= 0` to eliminate `Inf * 0 == NaN` edge cases.
- **Verification:**
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (16/16 tests passed, 0.28s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (16/16 tests passed, 0.28s)
  - `Select-String -Path core\fsrs\* -Pattern "webview|windows\.h|sqlite3|nlohmann|storage/"` -> PASS (0 matches)
  - `python scripts/validate_content.py` -> PASS (`5 graph nodes, 1 node file(s), 1 template(s)`)
  - `python scripts/check_design.py` -> PASS (`7 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`)
- **Next Immediate Step:** Begin **Phase 1, Step 1.4** (`core/graph/` Content Loader & Open-Access Graph Engine loading `content/graph_edges.json` and the 5 vertical-slice nodes).

---

## Entry #006 — 2026-12-10 — Phase 1, Step 1.4 Open-Access Complexity Hierarchy Graph Engine & Graph/Node IPC
- **Phase / Step:** Phase 1, Step 1.4 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `core/graph/graph_types.hpp` (new)
  - `core/graph/content_loader.hpp`, `core/graph/content_loader.cpp` (new)
  - `core/graph/complexity_graph.hpp`, `core/graph/complexity_graph.cpp` (new)
  - `core/storage/profile_manager.hpp`, `core/storage/profile_manager.cpp` (modified)
  - `core/ipc/ipc_router.hpp` (modified)
  - `core/ipc/graph_handlers.hpp`, `core/ipc/graph_handlers.cpp` (new)
  - `core/CMakeLists.txt`, `core/main.cpp` (modified)
  - `core/tests/graph_engine_tests.cpp` (new)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Built pure C++20 static library `silicon_mind_graph` (zero GUI, WebView, Windows, SQLite, storage, or FSRS dependencies; `nlohmann_json` only) implementing `ContentLoader` and `ComplexityGraph`.
  - Loaded and validated `content/graph_edges.json` plus `content/subjects/*/nodes/*.json`, catching prerequisite cycles (Kahn's deterministic topological sort + 3-color DFS cycle path trace), self-loops, dangling prerequisite/bridge/`linked_review_nodes` references, path-traversal attempts, unregistered orphan node files, tier/subject mismatches, duplicate entries, and malformed JSON.
  - Enforced Silicon Mind's open-access non-linear learning invariant (`enterable: true`, `locked: false` unconditionally across all tiers regardless of mastery) while evaluating prerequisite mastery against `0.70` to surface `review_primer_recommended` and `missing_prerequisites`, alongside per-tier/per-subject illumination, edge & bridge-edge status (`dim` / `partial` / `illuminated`), and deterministic due/recommended node selection.
  - Added mutex-protected `ProfileManager::active_profile_progress()` in `core/storage/` and wired `graph.get_map_state` and `node.get_detail` at the IPC boundary (`core/ipc/graph_handlers.cpp`), computing live FSRS-6 retrievability strictly for reviewed cards (`reps > 0`, `stability > 0.0`, `last_review_at_ms` present) and returning valid zero-mastery open-access payloads when no profile is selected yet (`active_profile_slug: null`).
  - Wired `resolve_content_dir()`, `ComplexityGraph::load_from_directory()`, and `register_graph_handlers()` into `core/main.cpp` (including read-only `graph.get_map_state` verification in `--check-ping` with zero disk side effects) and added Catch2 suite `silicon_mind_graph_tests` (6 test cases covering real `content/`, full 5-node temp fixtures, validation/cycles, open-access/threshold, illumination/due sorting, and end-to-end SQLite+FSRS-6 IPC).
- **Key Decisions:**
  - Kept `content/` untouched in Step 1.4 (Option A): `ContentLoader` loads full node JSONs when present (`discrete_math.permutations_intro`) and synthesizes open-access manifest-backed entries (`has_full_content: false`) for `planned_phase_1` nodes; full multi-node loading is verified via temp fixtures while remaining node JSONs + templates stay scoped to Step 1.5/1.6.
  - Preserved non-empty `relation` strings when deduplicating edges across `graph_edges.json` and individual node JSON files (filling empty manifest relations from node files without ever overwriting non-empty relations with empty strings).
  - Enforced strict weak ordering in due-node urgency sorting so reviewed overdue cards with measured `min_retrievability` always rank ahead of unreviewed due cards (`std::nullopt`), with deterministic `next_due_at_ms` -> `due_card_count` -> `has_full_content` -> `tier` -> topological-rank tie-breaking.
- **Verification:**
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (22/22 tests passed, 0.42s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (22/22 tests passed, 0.43s)
  - `.\build\bin\Debug\silicon_mind.exe --check-ping` & `.\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (exit code `0`)
  - `Test-Path data\profiles` -> `False` (zero stray files/directories created)
  - `Select-String -Path core\graph\* -Pattern "webview|windows\.h|sqlite3|storage/|fsrs/"` -> PASS (0 matches)
  - `python scripts/validate_content.py` -> PASS (`5 graph nodes, 1 node file(s), 1 template(s)`)
  - `python scripts/check_design.py` -> PASS (`7 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`)
- **Next Immediate Step:** Begin **Phase 1, Step 1.5** (`core/templates/` Seeded Parameterized Template Engine + `exercise.instantiate` / `exercise.submit` IPC handlers).

---

## Entry #007 — 2026-12-11 — Phase 1, Step 1.5 Seeded Parameterized Template Engine & Exercise IPC
- **Phase / Step:** Phase 1, Step 1.5 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `core/templates/template_types.hpp` (new)
  - `core/templates/deterministic_rng.hpp` (new)
  - `core/templates/expr_eval.hpp`, `core/templates/expr_eval.cpp` (new)
  - `core/templates/template_loader.hpp`, `core/templates/template_loader.cpp` (new)
  - `core/templates/template_engine.hpp`, `core/templates/template_engine.cpp` (new)
  - `core/storage/profile_store.hpp`, `core/storage/profile_store.cpp` (modified)
  - `core/storage/profile_manager.hpp`, `core/storage/profile_manager.cpp` (modified)
  - `core/ipc/ipc_router.hpp` (modified)
  - `core/ipc/exercise_handlers.hpp`, `core/ipc/exercise_handlers.cpp` (new)
  - `core/CMakeLists.txt`, `core/main.cpp` (modified)
  - `core/tests/template_engine_tests.cpp` (new)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Built pure C++20 static library `silicon_mind_templates` (`nlohmann_json` only; zero GUI, WebView, Windows, SQLite, storage, or FSRS dependencies) with cross-platform `SplitMix64` PRNG + unbiased rejection-sampled integer ranges (`DeterministicRng`), recursive-descent arithmetic/combinatorial expression evaluator (`expr_eval`), schema/path/reference-validating `TemplateLoader`, and stateless deterministic `TemplateEngine`.
  - Implemented strict allow-listed per-mode answer-key redaction on `instantiate(template_id, seed)` (stripping all ground-truth payload keys, `reveal_steps`, and `solution_explanation_md`) and stateless re-instantiated grading across `bug_hunt`, `mcq`, `math_input`, `parsons`, `memory_trace`, `bottleneck_match`, `param_tune`, `visual_interact`, plus structured `SandboxRequired` (`-32008`) handoff for `cpp_code`.
  - Added single-transaction `BEGIN IMMEDIATE` `ProfileStore::commit_review(...)` (100% prepared statements updating `node_progress`, `fsrs_cards`, `review_logs`, and `profile_meta.updated_at_ms` in FK order) and mutex-protected `ProfileManager::commit_active_review(...)`.
  - Implemented and registered `exercise.instantiate` and `exercise.submit` IPC handlers with strict non-negative integer `uint64_t` seed validation (auto-generating JS-safe 53-bit seeds when omitted), forced `grade = 1` (`Again`) on incorrect submissions and default `grade = 3` (`Good`) when correct and omitted, live FSRS-6 review updates, re-evaluated `updated_map_glow`, `SystemsLensSnapshot` reveal payloads, and `audio_cue`.
  - Wired template loading (cross-validated against `ComplexityGraph`) and `register_exercise_handlers()` into `core/main.cpp`, extended `--check-ping` with a read-only seeded `exercise.instantiate` check against `tpl_perm_overflow_hunt_02` (zero disk side effects), and added Catch2 suite `silicon_mind_templates_tests`.
- **Key Decisions:**
  - Used `SplitMix64` + modulo rejection sampling + exact 53-bit uniform doubles instead of `std::uniform_int_distribution` / `std::uniform_real_distribution` so `(template_id, seed)` produces bit-identical output across MSVC, GCC, and Clang.
  - Computed `fact`/`perm`/`comb` in IEEE-754 `double` range (up to `170!`) with combined absolute + relative numeric tolerance so large intermediate values used in 64-bit overflow templates (`21!`, `25!`, `perm(25, 21)`) evaluate cleanly while overflowing expressions (`> 170!`) still fail safely.
  - Auto-generated omitted seeds in `[1, 2^53 - 1]` for lossless JavaScript/JSON round-tripping while accepting full `uint64_t` seeds consistently on both `instantiate` and `submit` and rejecting negative/float/boolean/string inputs with `-32602`.
- **Verification:**
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (27/27 tests passed, 0.85s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (27/27 tests passed, 0.56s)
  - `.\build\bin\Debug\silicon_mind.exe --check-ping` & `.\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (exit code `0`)
  - `Test-Path data\profiles` -> `False` (zero stray files/directories created)
  - `Select-String -Path core\templates\* -Pattern "webview|windows\.h|sqlite3|storage/|fsrs/"` -> PASS (0 matches)
  - `python scripts/validate_content.py` -> PASS (`5 graph nodes, 1 node file(s), 1 template(s)`)
  - `python scripts/check_design.py` -> PASS (`7 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`)
- **Next Immediate Step:** Begin **Phase 1, Step 1.6** (`ui/` Split-Screen Workspace, 5-node Complexity Map, Review Primer & interactive `bug_hunt`/`mcq` widgets, and first high-craft Systems Lens visualizers `bit_register_viewer` & `memory_stack_grid`).

---

## Entry #008 — 2026-12-11 — Documented Planned WebAssembly GitHub Pages Demo Target
- **Phase / Step:** Phase 1 Documentation Checkpoint (pre-Step 1.6; post-Phase 1 Wasm Showcase Spec)
- **Files Touched:**
  - `docs/ARCHITECTURE.md` (added Section 9: WebAssembly Showcase Target)
  - `docs/modules/02_wasm_pages_spec.md` (new)
  - `.agents/rules/cpp-engine.md` (added Wasm / Emscripten portability rule & `#ifdef __EMSCRIPTEN__` journal-mode note)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Added **Section 9: WebAssembly Showcase Target (GitHub Pages)** to `docs/ARCHITECTURE.md` defining the dual-transport architecture (`webview` + `window.silicon_mind_rpc` vs Emscripten C++20 Wasm via Embind through shared `IpcRouter` & `ui/src/ipc/bridge.ts`), single-threaded Wasm (no `SharedArrayBuffer`/`COOP`/`COEP`), `IDBFS`-backed SQLite persistence with `#ifdef __EMSCRIPTEN__` non-WAL journal mode + preloaded `content/`, and graceful `"Native Desktop Build Required"` web fallback for `sandbox.compile_and_run`.
  - Authored `docs/modules/02_wasm_pages_spec.md` covering `core/wasm_main.cpp`, `if(EMSCRIPTEN)` CMake target & link flags, `ui/src/ipc/bridge.ts` runtime detection & Vite `base` path handling, `.github/workflows/deploy-pages.yml`, and the 5-gate verification suite.
  - Added a portability rule in `.agents/rules/cpp-engine.md` keeping `core/fsrs`, `core/graph`, `core/templates`, `core/storage`, and `core/ipc` free of Win32/WebView/native-process dependencies.
- **Key Decisions:**
  - Kept the WebAssembly target strictly single-threaded (`SQLITE_THREADSAFE=0`, no pthreads) and used `PRAGMA journal_mode = DELETE;` under `#ifdef __EMSCRIPTEN__` so stock GitHub Pages hosts the showcase cleanly with persistent IndexedDB (`IDBFS`) SQLite profiles.
  - Left `core/` and `ui/` untouched so Phase 1, Step 1.6 proceeds cleanly first.
- **Verification:** Read-back verification of `docs/ARCHITECTURE.md`, `docs/modules/02_wasm_pages_spec.md`, and `.agents/rules/cpp-engine.md` -> PASS (documentation and rule files only; zero `core/`, `ui/`, or `content/` files modified).
- **Next Immediate Step:** Begin **Phase 1, Step 1.6** (`ui/` Split-Screen Workspace, 5-node Complexity Map, Review Primer & interactive `bug_hunt`/`mcq` widgets, and first high-craft Systems Lens visualizers `bit_register_viewer` & `memory_stack_grid`), then implement `docs/modules/02_wasm_pages_spec.md` immediately after Phase 1 completes.

---

## Entry #009 — 2026-12-11 — Phase 1, Step 1.6 Split-Screen Workspace, 5-Node Complexity Map & High-Craft Systems Lens Visualizers
- **Phase / Step:** Phase 1, Step 1.6 (`docs/modules/01_vertical_slice_spec.md`)
- **Files Touched:**
  - `content/graph_edges.json` (modified — promoted all 5 vertical-slice starter nodes to `"status": "ready"`)
  - `content/subjects/discrete_math/nodes/multiplication_rule.json`, `content/subjects/discrete_math/templates/tpl_mult_rule_mcq_01.json` (new)
  - `content/subjects/digital_logic/nodes/bitwise_basics.json`, `content/subjects/digital_logic/templates/tpl_bitwise_mask_mcq_01.json` (new)
  - `content/subjects/computer_systems/nodes/stack_frames.json`, `content/subjects/computer_systems/templates/tpl_stack_frame_layout_mcq_01.json`, `content/subjects/computer_systems/templates/tpl_stack_dangling_bug_02.json` (new)
  - `content/subjects/cs_theory_algorithms/nodes/backtracking_complexity.json`, `content/subjects/cs_theory_algorithms/templates/tpl_backtrack_stack_mcq_01.json` (new)
  - `core/tests/graph_engine_tests.cpp`, `core/tests/template_engine_tests.cpp` (modified — updated real-`content/` assertions for 5 ready nodes & 6 templates)
  - `core/CMakeLists.txt` (modified — added always-run `silicon_mind_sync_ui` target invoking `cmake/CopyUiDist.cmake`)
  - `ui/package.json`, `ui/package-lock.json`, `ui/vite.config.ts` (modified — added `katex`, `three`, `@types/katex`, `@types/three` and vendor chunk splitting)
  - `ui/src/ipc/types.ts`, `ui/src/ipc/bridge.ts` (modified — full typed JSON-RPC 2.0 contracts for `profile.*`, `graph.*`, `node.*`, `exercise.*`)
  - `ui/src/styles/themeTokens.ts` (new — runtime CSS custom-property reader with zero raw hex/`rgba()` literals)
  - `ui/src/audio/soundEngine.ts` (new — offline Web Audio API synthesizer for `correct_chime`, `mastery_chime`, `incorrect_thud`, `step_tick`)
  - `ui/src/components/MathMarkdown.tsx` (new — safe KaTeX `throwOnError: false, trust: false` math + React-escaped markdown renderer)
  - `ui/src/components/ProfileBar.tsx` (new — local SQLite profile selector & inline profile creator)
  - `ui/src/components/ComplexityMap.tsx` (new — interactive 5-node Complexity Hierarchy map with tier bands, prerequisite lines, dashed cross-tier bridges, open-access entry, and live mastery illumination)
  - `ui/src/components/ReviewPrimerPanel.tsx` (new — collapsible Review Primer banner & full tab with clickable prerequisite/bridge deep links)
  - `ui/src/components/ExerciseWidget.tsx` (new — interactive `bug_hunt` clickable C++20 lines synced to Systems Lens + `mcq` options, progressive hint ladder, inline no-profile guard, FSRS-6 telemetry & KaTeX explanations)
  - `ui/src/components/visualizers/BitRegisterViewer.tsx` (new — 8/16/32/64-bit byte-lane register grid with `BigInt` hex/decimal readouts, ALU `CF`/`OF`/`ZF` flags, clickable bit weights, and animated changed-bit diff & overflow wraparound highlights)
  - `ui/src/components/visualizers/MemoryStackGrid.tsx` (new — volumetric 3D extruded-blade Three.js viewport with 3-level semantic zoom `1 VMEM` / `2 FRAME` / `3 BYTES`, encapsulated `CanvasTexture` decals, `ResizeObserver`, strict WebGL disposal, live theme reactivity, Win64 ABI shadow space toggle, and non-WebGL fallback)
  - `ui/src/components/SystemsLensPanel.tsx` (new — right-column docked Systems Lens panel with step scrubber, `⤢` expand toggle, horizontal draggable splitter, and bidirectional `VMEM`/`FRAME`/`REGS`/`BIG-O` Hardware Inspector)
  - `ui/src/components/WorkspaceView.tsx` (new — widescreen docked split-screen workspace with `DRILLS`/`LESSON`/`REVIEW PRIMER` tabs, `A-`/`A+` code scaling, draggable vertical splitter, and `⤢` expand toggles)
  - `ui/src/components/SettingsDrawer.tsx`, `ui/src/App.tsx`, `ui/src/index.css` (modified — full Atlas ↔ Workspace routing, auto-restore of last-opened local profile, live SFX/ABI/code-scale controls, `profile.export_json` download, and `RESET`-guarded `profile.reset`)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Completed the full **Phase 1 Thin Vertical Slice** end-to-end across all 5 starter curriculum nodes (`multiplication_rule`, `permutations_intro`, `bitwise_basics`, `stack_frames`, `backtracking_complexity`) and 6 parameterized problem templates covering both `bug_hunt` and `mcq` modes and both `bit_register_viewer` and `memory_stack_grid` visualizers.
  - Built the Silicon Studio v2 **5-Node Complexity Map** main menu with local SQLite profile management (`ProfileBar`), tier color stratification, directed prerequisite arrows, dashed cross-tier bridge filaments, open-access entry (`enterable: true`, `locked: false`), soft Review Primer indicators, and live mastery glow.
  - Built the docked **Split-Screen Workspace** with collapsible Review Primer toggle, offline KaTeX math rendering, interactive `bug_hunt` (synced C++20 line highlight) & `mcq` widgets, inline no-profile creation guard before `exercise.submit`, procedural Web Audio chimes, and the right-hand **Systems Lens Panel** featuring `bit_register_viewer` (animated 64-bit overflow wraparound) and volumetric 3D Three.js `memory_stack_grid` (`1 VMEM` / `2 FRAME` / `3 BYTES` semantic zoom + bidirectional Hardware Inspector).
  - Verified `LocalAssetServer` serves Vite-bundled KaTeX `.woff2`/`.woff`/`.ttf` fonts in binary mode (`std::ios::binary`) with proper MIME types and added an always-run `silicon_mind_sync_ui` CMake target so `ui/dist/` stays synchronized beside `Debug` and `Release` binaries.
- **Key Decisions:**
  - Authored the 4 remaining starter vertical-slice nodes and 5 parameterized templates so every node on the 5-node map is live with full Review Primers, both `bug_hunt` and `mcq` modes, and both `bit_register_viewer` and `memory_stack_grid` visualizers.
  - Enforced strict Three.js WebGL disposal (`textures`, `materials`, `geometries`, `renderer.dispose()`), `ResizeObserver` viewport resizing, and runtime CSS-token reading (`themeTokens.ts` with zero raw hex/`rgba()` literals) so theme switching updates 3D hardware blades live while maintaining 0 `check_design.py` violations.
  - Added Vite vendor chunk splitting (`three-vendor`, `katex-vendor`) in `ui/vite.config.ts` to keep `npm --prefix ui run build` at 0 warnings and 0 errors.
  - Auto-selected the most recently opened local SQLite profile on app launch when profiles exist and guarded `exercise.submit` inline when none exist so learners never encounter raw `-32004` errors and persisted progress restores seamlessly across relaunches.
- **Verification:**
  - `npm --prefix ui run typecheck` -> PASS (`tsc -b --noEmit`, 0 errors)
  - `npm --prefix ui run build` -> PASS (`vite build`, 0 warnings, 0 errors, 185ms; KaTeX `.woff2`/`.woff`/`.ttf` + `three-vendor` + `katex-vendor` bundled)
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced, 19 KaTeX `.woff2` fonts verified in `build/bin/Release/ui/dist/assets/`)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (27/27 tests passed, 0.62s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (27/27 tests passed, 0.54s)
  - `Start-Process .\build\bin\Debug\silicon_mind.exe --check-ping` & `Start-Process .\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (`Debug=0 Release=0`)
  - `Test-Path data\profiles` -> `False` (zero stray profile files created)
  - `Select-String -Path core\fsrs\*,core\graph\*,core\templates\*,core\storage\*,core\ipc\* -Pattern "webview|windows\.h|sqlite3_exec"` -> PASS (0 leaks)
  - `python scripts/validate_content.py` -> PASS (`full jsonschema Draft 2020-12: 5 graph nodes, 5 node file(s), 6 template(s)`)
  - `python scripts/check_design.py` -> PASS (`18 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`, 0 violations)
- **Next Immediate Step:** User launches `build\bin\Release\silicon_mind.exe` to visually verify the Phase 1 vertical slice end-to-end (create local profile -> open `discrete_math.permutations_intro` & `computer_systems.stack_frames` -> solve drill -> hear chime & watch 64-bit overflow / 3D stack frame animation -> return to map -> confirm node illuminates -> relaunch app and confirm SQLite persistence), then proceed to the **WebAssembly GitHub Pages Showcase Target** (`docs/modules/02_wasm_pages_spec.md`) or **Phase 2**.

---

## Entry #010 — 2026-12-11 — WebAssembly GitHub Pages Showcase Target (Steps 2.1–2.5)
- **Phase / Step:** WebAssembly Showcase Target, Steps 2.1–2.5 (`docs/modules/02_wasm_pages_spec.md`)
- **Files Touched:**
  - `CMakeLists.txt`, `cmake/Dependencies.cmake` (modified)
  - `core/storage/profile_store.cpp` (modified)
  - `core/ipc/system_handlers.cpp`, `core/tests/ipc_router_tests.cpp` (modified)
  - `core/wasm_main.cpp` (new)
  - `core/CMakeLists.txt` (modified)
  - `.gitignore` (modified)
  - `ui/vite.config.ts` (modified)
  - `ui/src/ipc/types.ts`, `ui/src/ipc/bridge.ts` (modified)
  - `ui/src/App.tsx`, `ui/src/components/WorkspaceView.tsx`, `ui/src/components/ExerciseWidget.tsx`, `ui/src/index.css` (modified)
  - `.github/workflows/deploy-pages.yml` (new)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Added Emscripten portability guards in `CMakeLists.txt` and `cmake/Dependencies.cmake`: enabled C++ exceptions (`-fexceptions` on compile & link options under `if(EMSCRIPTEN)`), configured single-threaded SQLite without dynamic loader dependencies (`SQLITE_THREADSAFE=0`, `SQLITE_OMIT_LOAD_EXTENSION`), and gated `webview/webview`, `Catch2`, and `CTest` behind `if(NOT EMSCRIPTEN)`.
  - Switched `ProfileStore::configure_pragmas()` to `PRAGMA journal_mode = DELETE;` under `#ifdef __EMSCRIPTEN__` (preserving `WAL` natively and `PRAGMA foreign_keys = ON;` universally) and extended `system.ping` with `"runtime"` (`"wasm"` / `"desktop"`) and `"capabilities": { "cpp_sandbox": false }`.
  - Implemented `core/wasm_main.cpp` with a persistent `WasmEngineContext` struct (ensuring `IpcRouter` destroys before referenced engine instances), Embind `init_engine` & `dispatch_rpc`, and a `-32008` (`kSandboxNotAvailable`) handler for `sandbox.compile_and_run`; added the `silicon_mind_wasm` target in `core/CMakeLists.txt` outputting `silicon_mind_wasm.{js,wasm,data}` into `${CMAKE_BINARY_DIR}/bin` with `--preload-file content@/content`, `-lidbfs.js`, and ES6 modularization.
  - Upgraded `ui/src/ipc/bridge.ts` to dual-transport routing: native `window.silicon_mind_rpc` on desktop, lazy Emscripten Wasm module loader (`/* @vite-ignore */`, `new URL(..., window.location.href)` against `import.meta.env.BASE_URL`, `locateFile` routing `.wasm`/`.data` under `wasm/`), guarded `/profiles` creation + `IDBFS` mount + `FS.syncfs(true)` hydration prior to `init_engine`, and serialized `FS.syncfs(false)` flushes after mutating RPC calls.
  - Updated `ui/vite.config.ts` (`base: process.env.VITE_BASE_PATH || './'`), `ui/src/App.tsx` (automatic Wasm Core boot in browsers), and `ExerciseWidget.tsx`/`WorkspaceView.tsx`/`index.css` (Silicon Studio v2 `"Native Desktop Build Required"` badge & deterministic Systems Lens trace fallback on `cpp_code` / `-32008`), plus `.github/workflows/deploy-pages.yml` pinned to Emscripten `3.1.74` with `ui/package-lock.json` verified tracked in git.
- **Key Decisions:**
  - Enabled `-fexceptions` on `silicon_mind_warnings` (`INTERFACE` compile & link options) and `silicon_mind_wasm` under `EMSCRIPTEN` so `IpcError`, `StorageError`, `TemplateError`, and standard exceptions propagate identically in Wasm without altering native MSVC flags.
  - Added `SQLITE_OMIT_LOAD_EXTENSION` alongside `SQLITE_THREADSAFE=0` under `EMSCRIPTEN` to guarantee SQLite links cleanly with zero `pthread` or `dl` dependencies in single-threaded Wasm.
  - Used `SHELL:--preload-file "${CMAKE_SOURCE_DIR}/content@/content"` and `-sEXPORTED_RUNTIME_METHODS=FS,IDBFS` in `core/CMakeLists.txt` for clean cross-generator CMake quoting, and set `RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"` explicitly so CI staging from `build-wasm/bin/` is deterministic.
- **Verification:**
  - `git ls-files ui/package-lock.json` -> PASS (`ui/package-lock.json` tracked)
  - `python scripts/validate_content.py` -> PASS (`full jsonschema Draft 2020-12: 5 graph nodes, 5 node file(s), 6 template(s)`)
  - `python scripts/check_design.py` -> PASS (`18 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`, 0 violations)
  - `npm --prefix ui run typecheck` -> PASS (`tsc -b --noEmit`, 0 errors)
  - `npm --prefix ui run build` (both `VITE_BASE_PATH='/silicon-mind/'` and default `./`) -> PASS (0 warnings, 0 errors; verified `/silicon-mind/assets/...` and `./assets/...` in `ui/dist/index.html`)
  - `cmake -S . -B build -G "Visual Studio 18 2026" -A x64` -> PASS
  - `cmake --build build --config Debug --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced)
  - `ctest --test-dir build -C Debug --output-on-failure` -> PASS (27/27 tests passed, 0.57s)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (27/27 tests passed, 0.54s)
  - `.\build\bin\Debug\silicon_mind.exe --check-ping` & `.\build\bin\Release\silicon_mind.exe --check-ping` -> PASS (`Debug=0 Release=0`)
  - `Test-Path data\profiles` -> `False` (zero stray profile files created)
  - `Select-String -Path core\fsrs\*,core\graph\*,core\templates\*,core\storage\*,core\ipc\* -Pattern "webview|windows\.h|sqlite3_exec"` -> PASS (0 leaks)
  - `where.exe emcc emcmake` -> not installed locally on this Windows workstation; Emscripten Wasm compilation, single-threaded hygiene check, and GitHub Pages deployment are configured to execute in GitHub Actions (`.github/workflows/deploy-pages.yml`).
- **Next Immediate Step:** Commit & push to `main` (with GitHub Pages source set to **GitHub Actions** in repository settings) to execute `.github/workflows/deploy-pages.yml` and verify the live static Wasm showcase + offline `IDBFS` persistence in a browser, then begin **Phase 2**.

---

## Entry #011 — 2026-12-11 — Atlas UI & 3D Bare-Metal Visual Overhaul
- **Phase / Step:** Post-Wasm Live Browser Visual Polish (Atlas 3D Overhaul & Top-Bar Cleanup)
- **Files Touched:**
  - `DESIGN.md` (modified)
  - `scripts/check_design.py` (modified)
  - `ui/src/styles/tokens.css`, `ui/src/styles/themeTokens.ts` (modified)
  - `ui/src/audio/soundEngine.ts` (modified)
  - `ui/src/components/AtlasScene3D.tsx` (new)
  - `ui/src/components/ComplexityMap.tsx` (modified)
  - `ui/src/components/ProfileBar.tsx` (modified)
  - `ui/src/App.tsx` (modified)
  - `ui/src/index.css` (modified)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Updated `DESIGN.md`, `scripts/check_design.py`, `tokens.css`, and `themeTokens.ts` to the tactile bare-metal hardware standard: chunky chamfered radii (`8px` controls / `10px` panels / `12px` cards, linter ceiling raised to `12px`), soft grounded elevation shadows (`--shadow-tactile-*`), studio 3-point lighting & brass/copper/anodized metal tokens across all 4 theme presets, and confident readable typography (`21px` title, `19px–20px` headers, `15px–16px` body at `1.5` line-height, `14px–15px` controls, strict `13px` minimum floor everywhere).
  - Replaced the flat 2D SVG Atlas tree with a full-bleed Three.js WebGL 3D Complexity Atlas (`ui/src/components/AtlasScene3D.tsx`) featuring `OrbitControls`, `RoundedBoxGeometry` beveled anodized tier platforms with etched PCB `CanvasTexture` decks & brass standoff bus columns, chunky chamfered silicon chip modules with brass perimeter I/O pins and glowing emissive dies, curved `TubeGeometry` (`CatmullRomCurve3`) conduits with scrolling dashed bridge filaments & traveling energy pulses, procedural studio softbox reflections (`RoomEnvironment` + `PMREMGenerator`), `dt`-clamped (`<= 0.05s`) Hooke spring hover/click physics, DPI cap (`<= 2`), `pointer-events: none` collision-avoiding 3D-projected HTML labels (hidden when `z > 1` and clipped inside the viewport), tight automatic camera framing + smooth `Reset View`, `ResizeObserver` reactivity, strict GPU disposal on unmount, and a clean 2D fallback if WebGL fails.
  - Upgraded `ui/src/audio/soundEngine.ts` with gesture-safe `AudioContext` unlocking, throttled tier-pitched Pixar-style hover chimes (`playHoverChime`), and tactile mechanical click/enter feedback (`playNodeClick`).
  - Collapsed the 3 stacked header bars into one spacious, responsive `58px` top bar in `App.tsx` + `ProfileBar.tsx` (`variant="popover"`), removing the `SM` badge, `LOCAL SQLITE PROFILE`, `FSRS-6 DUE`, `COMPLEXITY ATLAS // OPEN-ACCESS VERTICAL SLICE`, and `ALL 5 STARTER NODES (NON-LINEAR)` clutter, and replacing the wide connection banner with an understated connection LED with hover tooltip alongside a clean `Profile` popover, `Mastery X% · Y/Z`, `SFX`, and `Settings`.
  - Upgraded the right-hand Atlas Inspector in `ComplexityMap.tsx` with a draggable vertical splitter (`380px` default, `300px–560px` range), collapse/expand toggle, overflow-proof 2×2 stat cards, wrapping-safe `"Open Lesson →"` CTA button, and bidirectional hover/selection sync with the 3D chips. Kept `core/` C++20 engines completely untouched.
- **Key Decisions:**
  - Used `RoomEnvironment` + `THREE.PMREMGenerator` (`scene.environmentIntensity = 0.78`) alongside 3-point studio directional lights so anodized metallic platforms and brass pins gleam naturally instead of appearing flat/dark, while disposing `roomEnvironment`, `pmremGenerator`, and `envRT` cleanly on unmount.
  - Kept all `CanvasTexture` PCB/die/dash helpers strictly token-driven via `themeTokens.ts` (zero inline hex/`rgba()` literals) so all 4 theme presets propagate live into the 3D Atlas while keeping `check_design.py` at 0 violations.
  - Updated projected HTML labels via direct DOM element refs in `requestAnimationFrame` with a 2-pass screen-space overlap repulsion pass for smooth 60fps framing without React re-renders.
- **Verification:**
  - `npm --prefix ui run typecheck` -> PASS (`tsc -b --noEmit`, 0 errors)
  - `npm --prefix ui run build` -> PASS (`vite build`, 0 warnings, 0 errors, 185ms; `three-vendor` 602.08 kB, `index.css` 49.49 kB)
  - `python scripts/validate_content.py` -> PASS (`full jsonschema Draft 2020-12: 5 graph nodes, 5 node file(s), 6 template(s)`)
  - `python scripts/check_design.py` -> PASS (`19 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`, 0 violations)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced beside `build/bin/Release/silicon_mind.exe`)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (27/27 tests passed, 0.56s)
  - Font-size floor audit on `ui/src/index.css` -> PASS (`0` rules below `13px`) and `git status --short` -> PASS (`0` files modified under `core/`).
- **Next Immediate Step:** Visually verify the overhauled 3D Complexity Atlas in a browser (`npm --prefix ui run dev`) or native desktop build (`build\bin\Release\silicon_mind.exe`), confirm theme switching, orbit/hover chimes, Profile popover, and splitter resizing, then deploy/push to GitHub Pages or begin **Phase 2**.

---

## Entry #012 — 2026-12-11 — Workspace (Lesson / Practice / Systems Lens) Tactile Overhaul & KaTeX Template Fixes
- **Phase / Step:** Post-Wasm Live Browser Visual Polish (Workspace Flow, Hardware Bit Register & Template Hydration Fixes)
- **Files Touched:**
  - `content/subjects/discrete_math/templates/tpl_mult_rule_mcq_01.json` (modified)
  - `content/subjects/digital_logic/templates/tpl_bitwise_mask_mcq_01.json` (modified)
  - `ui/src/App.tsx`, `ui/src/components/ProfileBar.tsx` (modified)
  - `ui/src/components/WorkspaceView.tsx`, `ui/src/components/ExerciseWidget.tsx` (modified)
  - `ui/src/components/visualizers/BitRegisterViewer.tsx`, `ui/src/components/SystemsLensPanel.tsx` (modified)
  - `ui/src/index.css` (modified)
  - `docs/DEV_LOG.md` (modified)
- **Summary:**
  - Reordered Workspace tabs in `WorkspaceView.tsx` to **`Lesson` -> `Practice` -> `Review Primer`**, opening on **`Lesson`** by default whenever entering a node, adding a chunky **`Start Practice →`** CTA button at the bottom of `Lesson`, and showing the collapsible Review Primer banner only when `review_primer_recommended` is true.
  - Upgraded the Workspace top bar (`App.tsx`, `ProfileBar.tsx`) with chunky `◀ Atlas`, legible node title, mastery pill, controlled top-bar **`Profile`** popover (available in both Atlas and Workspace), `SFX`, and `Settings`, and added automatic default **`Explorer`** profile creation/selection on first UI launch when zero profiles exist (keeping `--check-ping` / CTest side-effect-free).
  - Rebuilt `ExerciseWidget.tsx` into a full-height flex layout (`min-height: 0` scrollable center body + pinned `.exercise-footer-dock` bottom action bar) eliminating bottom dead space, replacing the noisy `SEED #... ~45s` banner with a clean **`↻ New Variation`** tooltip button, removing inline `LOCAL SQLITE PROFILE` prompts in favor of a single-line Profile popover fallback button, and turning MCQ options (`A/B/C/D`) & `bug_hunt` lines into chunky keycap/hardware module cards (`16.5px` text, `18.5px` prompt) with Web Audio hover chimes and click feedback.
  - Upgraded `BitRegisterViewer.tsx` into a studio-lit bare-metal hardware flip-flop switch deck (`52px`-tall beveled bit modules with illuminated top LED bars, `13px` indices, `19px` bold bit values, hover/click audio inspection of `2^i` weights), illuminated `CF`/`OF`/`ZF` status lamps, split primary/secondary recessed hardware LED readouts (`21px` primary value + `13px` secondary note so `HEX`/`DECIMAL` never crowd), and `margin: auto 0` centering inside a `min-height: 0; overflow-y: auto` scroll container so 16-bit registers stay centered while 8-lane 64-bit registers scroll smoothly.
  - Updated `SystemsLensPanel.tsx` to auto-select the matching bottom Inspector tab (`REGS` for `bit_register_viewer`, `FRAME`/`VMEM` for `memory_stack_grid`) strictly when the active `contextKey` or visualizer type changes—preserving manually chosen tabs (like `BIG-O`) during timeline step scrubbing—alongside chunky segmented Inspector tabs and `38px` transport controls.
  - Fixed triple-brace LaTeX hydration (`2^{{{total_bits}}}` -> `2^{ {{total_bits}} }`) in `tpl_mult_rule_mcq_01.json` and `tpl_bitwise_mask_mcq_01.json` so `TemplateEngine` hydrates numeric exponents cleanly for KaTeX with zero `core/` changes, and clarified `R_BASE`/`R_WIDE` register snapshots (`0x001F` -> `31 (2^5 = 32 states: 0..31)` and `0x01FF` -> `511 (2^9 = 512 states: 0..511)`).
- **Key Decisions:**
  - Spaced outer LaTeX braces (`2^{ {{param}} }`) inside template JSON instead of altering `core/templates/expr_eval.cpp` so all C++20 engines stayed 100% untouched while fixing KaTeX subscript rendering cleanly.
  - Used `margin: auto 0` on `.bit-viewer` inside a `min-height: 0; overflow-y: auto` flex container (rather than `justify-content: center`) to center 16-bit registers cleanly without ever clipping top lanes of 64-bit registers.
  - Tracked `(contextKey, visualizer)` refs in `SystemsLensPanel.tsx` so auto-selecting `REGS` vs `FRAME` never overrides a learner's manual tab choice while scrubbing steps inside the same exercise.
- **Verification:**
  - `npm --prefix ui run typecheck` -> PASS (`tsc -b --noEmit`, 0 errors)
  - `npm --prefix ui run build` -> PASS (`vite build`, 0 warnings, 0 errors, 189ms; `index.css` 54.76 kB)
  - `python scripts/validate_content.py` -> PASS (`full jsonschema Draft 2020-12: 5 graph nodes, 5 node file(s), 6 template(s)`)
  - `python scripts/check_design.py` -> PASS (`19 UI source file(s) conform to DESIGN.md & ui/src/styles/tokens.css`, 0 violations)
  - `cmake --build build --config Release --parallel` -> PASS (0 warnings, 0 errors, `ui/dist` synced beside `build/bin/Release/silicon_mind.exe`)
  - `ctest --test-dir build -C Release --output-on-failure` -> PASS (27/27 tests passed, 0.56s)
  - `git status --short` -> PASS (`0` files modified under `core/`) & font-size audit on `ui/src/index.css` -> PASS (`0` rules below `13px`).
- **Next Immediate Step:** Visually verify the end-to-end Atlas -> Lesson -> Practice -> Systems Lens flow in browser/desktop (`build\bin\Release\silicon_mind.exe` or `npm --prefix ui run dev`), confirm clean KaTeX exponents, flip-flop bit switches, and Explorer profile persistence, then commit & push to deploy to GitHub Pages or start **Phase 2**.
