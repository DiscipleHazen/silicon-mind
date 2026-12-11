# Module Spec 01 — Phase 1 Thin Vertical Slice

**Goal:** Prove the entire Silicon Mind loop end-to-end before scaling to 22 subjects or all 6 visualizers.
**Definition of Done:** Launch desktop app -> pick/create a local profile -> click any of the 5 starter nodes on the graph -> optionally skim its Review Primer -> solve 1 parameterized problem while watching the right-hand Systems Lens animate -> FSRS-6 updates in SQLite -> node illuminates on the map -> restart app and confirm state persists.

---

## Step-by-Step Build & Test Checklist

### Step 1.1 — Repository & Build Scaffold
- Create root `CMakeLists.txt` (C++20, FetchContent for `nlohmann_json`, `sqlite3`, `webview/webview`, `Catch2` or `GoogleTest`).
- Create `ui/` with `npm create vite@latest ui -- --template react-ts`.
- Create minimal `core/main.cpp` opening a native WebView window (`1440x900`, title `"Silicon Mind"`) that loads `ui` dev server in Debug or bundled `ui/dist/` in Release.
- Bind one ping IPC call (`system.ping` -> `{ "status": "ok", "engine": "silicon-mind-core" }`).
- **Test:** Launch desktop binary; UI displays live `"Connected to Silicon Mind C++20 Core"` badge.

### Step 1.2 — SQLite Local Profile Manager (`core/storage/`)
- Implement `ProfileStore` using prepared statements (`WAL` mode, foreign keys on).
- Create tables: `profile_meta`, `node_progress`, `fsrs_cards`, `review_logs`.
- Expose IPC: `profile.list`, `profile.create`, `profile.select`, `profile.export_json`, `profile.reset` (requires `confirm_token == "RESET"`).
- **Test:** Unit tests verify create -> write -> reopen -> export -> rejected reset without token -> confirmed reset.

### Step 1.3 — FSRS-6 Scheduler (`core/fsrs/`)
- Implement pure C++20 `Fsrs6Scheduler` using the 21 default weights in `docs/ARCHITECTURE.md`.
- Implement `init_card(grade)`, `next_state(card, elapsed_days, grade)`, `retrievability(card, elapsed_days)`, and `next_interval(stability, desired_retention)`.
- **Test:** Unit tests verify `D` stays within `[1.0, 10.0]`, stability increases monotonically on `Good`/`Easy`, decreases on `Again`, and matches reference FSRS-6 test vectors within `1e-4`.

### Step 1.4 — Content Loader & Open-Access Graph Engine (`core/graph/`)
- Load `content/graph_edges.json` and the 5 vertical-slice nodes:
  1. `digital_logic.bitwise_basics` (Tier 2)
  2. `discrete_math.multiplication_rule` (Tier 1)
  3. `discrete_math.permutations_intro` (Tier 1)
  4. `computer_systems.stack_frames` (Tier 2)
  5. `cs_theory_algorithms.backtracking_complexity` (Tier 4)
- Compute node glow (`0.0` to `1.0`) from SQLite mastery and determine whether to highlight the `review_primer` banner (triggered if any prerequisite has mastery below `0.70`, while still allowing immediate entry).
- **Test:** Unit test confirms all 5 nodes are directly enterable regardless of mastery, and bridge edges resolve cleanly.

### Step 1.5 — Seeded Parameterized Template Engine (`core/templates/`)
- Implement deterministic RNG parameter expansion (`{{var}}` substitution + expression evaluation for answer verification) for `mcq`, `math_input`, and `bug_hunt`.
- Emit initial and solution `SystemsLensSnapshot` JSON payloads matching `content/schema/systems_lens.schema.json`.
- **Test:** Same `(template_id, seed)` produces identical prompt & expected answer across runs; different seeds produce distinct valid instances.

### Step 1.6 — Split-Screen Workspace + First High-Craft Visualizers (`ui/`)
- Build dark-lab split view:
  - Main menu: interactive 5-node graph showing tier colors, prerequisite lines, dashed bridge lines, and mastery glow.
  - Workspace Left: Review Primer toggle + KaTeX prompt + interactive answer widget (`bug_hunt` clickable C++ lines + `mcq`).
  - Workspace Right: **Systems Lens Panel** implementing `bit_register_viewer` and `memory_stack_grid` with step scrubbing, synced C++ line highlight, and animated changed-cell glow.
- **Test:** Complete a question on `discrete_math.permutations_intro` -> chime plays -> Systems Lens animates 64-bit overflow -> return to map -> node illuminates -> close and relaunch app -> progress persists.
