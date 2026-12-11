# Silicon Mind — Master Architecture Specification (Phase 0)

**Project Name:** Silicon Mind
**Platform:** Offline-First Hybrid Desktop Application (Windows & Linux)
**Core Stack:** C++20 + CMake + SQLite3 + `webview/webview` (Edge WebView2 / WebKitGTK) + Vite / React / TypeScript
**Scheduling Engine:** FSRS-6 (21-Parameter DSR Memory Model)
**Design Philosophy:** Every abstract concept in mathematics, computer science, physics, graphics, and philosophy maps explicitly to C++20 code, algorithmic complexity, and hardware/memory behavior on a permanent right-hand **Systems Lens** panel.

---

## 1. High-Level System Architecture

Silicon Mind enforces strict one-way boundaries across three decoupled layers:

```text
+---------------------------------------------------------------------------------+
|                         LAYER 1: PRESENTATION UI (ui/)                          |
|  [ Complexity Map (WebGL) ]   [ Problem & Primer Stage ]   [ Systems Lens (R) ] |
|   Orbit/Glow/Bridge Filter     Monaco C++ / KaTeX / 9 Modes   6 Visual Engines  |
|                          [ Web Audio Engine ]  [ AI Tutor Drawer ]              |
+----------------------------------------+----------------------------------------+
                                         | Typed JSON-RPC IPC (webview bindings)
+----------------------------------------v----------------------------------------+
|                         LAYER 2: CORE C++20 ENGINES (core/)                     |
|  [ Graph & Mastery DAG ]   [ FSRS-6 Scheduler ]   [ Seeded Template Engine ]    |
|  [ C++ Sandbox & Tracer ]  [ SQLite Profile DB ]  [ Optional AI Context Bridge ]|
+----------------------------------------+----------------------------------------+
                                         | Read-Only Content / Read-Write State
+----------------------------------------v----------------------------------------+
|                      LAYER 3: DATA & CONTENT (content/ + data/)                 |
|  [ JSON Schemas ]  [ graph_edges.json ]  [ 22 Subject Packs ]  [ *.sqlite ]     |
+---------------------------------------------------------------------------------+
```

### Why Hybrid Desktop?
- **C++20 Core (`core/`):** Provides authentic systems and desktop C++ engineering—managing the DAG graph, FSRS-6 math, SQLite persistence, deterministic problem generation, and local native C++ compilation/tracing—with zero server hosting costs.
- **Embedded WebView (`ui/`):** Delivers fluid 60fps WebGL/Canvas/SVG visualizations, KaTeX math typesetting, Monaco IDE editing, and rapid iteration without native UI layout bottlenecks.
- **Zero-Recompile Content (`content/`):** All curriculum nodes, readings, review primers, problem templates, and graph edges live in schema-validated JSON/Markdown packs.

---

## 2. Learning & Navigation Philosophy

### 2.1 Open-Access Non-Linear Exploration
- **No Hard Locks:** Users can click into and study **any node in any tier** immediately.
- **Progressive Map Illumination:** The Complexity Map starts as a dim, navigable 3D/2.5D constellation. As you build mastery on nodes in any tier, those nodes illuminate, tier rings brighten, and connecting prerequisite/bridge filaments light up across the graph.
- **Atomic Granularity:** Every node targets a single sharp concept (5-15 minutes of study, 3-6 parameterized templates) rather than bloated chapters.

### 2.2 College-Style Built-In Review Primers
When opening a higher-tier node—especially if its recommended prerequisite nodes have mastery below 70%—Silicon Mind displays a collapsible **Review Primer** panel before or alongside the core concept:
- **Concept Recap:** 2-4 crisp bullets refreshing the exact prerequisite ideas needed right now.
- **Interactive Micro-Warmup:** 1-2 quick review prompts drawn from linked prerequisite concepts.
- **One-Click Deep Links:** Direct jump links to any referenced prerequisite node if the learner wants full mastery before returning.

---

## 3. The 6-Tier Complexity Hierarchy (22 Subjects)

Every subject track also includes dedicated **Fundamental Theorem** capstone nodes (`is_fundamental_theorem: true`).

| Tier | Layer Name | Color Accent | Included Subjects | Primary Systems Lens Mapping |
| :--- | :--- | :--- | :--- | :--- |
| **0** | Formal Foundations | `#A78BFA` (Violet) | First-Order Logic, Philosophy & Epistemology, Philosophy of Computation | Boolean branching, short-circuit evaluation, formal proofs, computability limits |
| **1** | Mathematical Bedrock | `#38BDF8` (Cyan) | Algebra for CS & Physics, Discrete Mathematics, Linear Algebra, Calculus, Probability Theory | Array indexing, combinatorics, SIMD matrix layout, discrete integration loops |
| **2** | Silicon & Hardware | `#34D399` (Emerald) | Digital Logic & Boolean Algebra, Computer Systems, Numerical Analysis & IEEE 754 | Logic gates -> ALU, registers, stack/heap memory, cache lines, `float`/`double` bit drift |
| **3** | Execution & Machines | `#FBBF24` (Amber) | Operating Systems, Automata/Formal Languages & Compilers, Concurrency & Parallel Systems | Virtual memory pages, syscalls, AST -> x86-64 assembly, mutexes, MESI cache coherence |
| **4** | Theory & Information | `#F472B6` (Rose) | CS Theory & Algorithms, Computational Mathematics, Statistics, Information Theory, Kolmogorov Complexity | Big-O op counters, entropy bit-packing, Huffman trees, minimal C++ generator byte size |
| **5** | Simulation & Worlds | `#FB923C` (Orange) | Physics, Computer Graphics, Graphics Engines | Verlet/RK4 frame loops, MVP matrix pipelines, GPU buffers, frame-time profiling |

---

## 4. Spaced Repetition Engine: FSRS-6 Specification

`core/fsrs/` implements **FSRS-6** with 21 parameters (`w[0]` through `w[20]`):

- **Card Memory State:**
  - `D` (Difficulty): clamped to `[1.0, 10.0]`
  - `S` (Stability): interval in days at which Retrievability decays from 100% to 90%
  - `R` (Retrievability): probability of recall at elapsed days `t`, computed via the FSRS-6 power-law forgetting curve
- **Grades (`G`):** `1` = Again, `2` = Hard, `3` = Good, `4` = Easy
- **Default Target Retention:** `0.90` (user-configurable between `0.70` and `0.97`)
- **Default FSRS-6 Weights (`w[0..20]`):**
  `[0.212, 1.2931, 2.3065, 8.2956, 6.4133, 0.8334, 3.0194, 0.001, 1.8722, 0.1666, 0.796, 1.4835, 0.0614, 0.2629, 1.6483, 0.6014, 1.8729, 0.5425, 0.0912, 0.0658, 0.1542]`
- **Same-Day Short-Term Stability Formula:**
  `S'(S, G) = S * exp(w[17] * (G - 3 + w[18])) * S^(-w[19])`

### Dynamic Session Length Builder
Sessions budget by **estimated cognitive seconds** (`estimated_seconds` on each template):
- **Quick Review (5 min / 300s):** 100% due FSRS-6 reviews sorted by lowest retrievability; prioritizes fast modes (`mcq`, `parsons`, `bug_hunt`, `memory_trace`).
- **Standard Study (15 min / 900s):** 55% due reviews, 30% active-track / chosen-node exercises (with prerequisite warmup if needed), 15% cross-subject Intersection Challenges.
- **Deep Dive (30-45 min / 1800-2700s):** Adds full `cpp_code` sandbox challenges, multi-step proofs, and deep Systems Lens walkthroughs.
- **Intersection Mode:** Filters strictly for bridge templates connecting 2+ subject tags.

---

## 5. Interactive Question Modes (9 Supported Types)

1. `cpp_code` — Write/complete C++20 code compiled & verified in the isolated sandbox.
2. `math_input` — Symbolic or numeric math entry with equivalence/tolerance checking.
3. `mcq` — Concept checks with distractor-specific feedback.
4. `visual_interact` — Manipulate nodes, bits, vectors, or cells directly on a canvas.
5. `parsons` — Reorder scrambled C++ lines or formal proof steps.
6. `memory_trace` — Predict stack frame values, pointer addresses, or heap state at line `N`.
7. `bug_hunt` — Click the exact line causing UB, overflow, memory leak, or O(n^2) blowup.
8. `bottleneck_match` — Compare two C++ implementations and predict cache/branch/Big-O winner, verified live in the Systems Lens.
9. `param_tune` — Tune live sliders (step size, FOV, hash load factor, threshold) until the visualization satisfies an invariant.

---

## 6. Universal Systems Lens & Visual Craft Standard

The right-hand **Systems Lens Panel** renders 6 reusable, data-driven visualizers from a single `SystemsLensSnapshot` contract (`content/schema/systems_lens.schema.json`):

1. **`memory_stack_grid`** — Animated call stack frames, heap allocation blocks, pointer arrows, byte offsets, hex addresses, and changed-cell highlights.
2. **`bit_register_viewer`** — Interactive 8/16/32/64-bit grids (signed/unsigned/IEEE 754 sign-exponent-mantissa breakdown), overflow flags, and bitwise mask overlays.
3. **`cpu_pipeline_asm`** — Synchronized C++ <-> x86-64/ARM assembly mapping, register file diffing, branch prediction hits/misses, and L1/L2 cache hit visualization.
4. **`big_o_plotter`** — Live operation-counter curves comparing theoretical bounds against measured instruction steps.
5. **`graph_tree_canvas`** — Animated traversals, Huffman/AST/DAG trees, state machines, and recursion call trees with step-by-step highlight paths.
6. **`math_vector_plane`** — 2D/3D coordinate grids for linear transformations, eigenvectors, probability distributions, calculus trajectories, and projection matrices.

---

## 7. Local Profiles, Persistence & Optional AI Tutor

### Local SQLite Profiles (Zero PII)
- Stored in `data/profiles/<profile_slug>.sqlite` (no emails, passwords, or remote accounts).
- Tables: `profile_meta`, `node_progress`, `fsrs_cards`, `review_logs`.
- Safety Controls: Export full JSON backup anytime; Reset Progress requires typing `RESET` in a two-step modal.

### Optional AI Tutor Drawer (`core/ai_bridge/`)
- Completely optional; Silicon Mind works 100% offline without it.
- Supports **Bring Your Own Gemini API Key** (stored locally) or a **Local OpenAI-compatible endpoint** (e.g., Ollama).
- Automatically packages hidden structured context: active `node_id`, instantiated problem prompt, current user C++ code, compiler/test stderr, and current `SystemsLensSnapshot` JSON.

---

## 8. Typed IPC Contract (`core/ipc/`)

| IPC Method | Direction | Purpose |
| :--- | :--- | :--- |
| `profile.list` / `profile.create` / `profile.select` | UI -> Core | Manage local zero-PII `.sqlite` profiles |
| `profile.export_json` / `profile.reset` | UI -> Core | Backup or confirmed wipe (`confirm_token: "RESET"`) |
| `graph.get_map_state` | UI -> Core | Returns all tiers, subjects, nodes, bridge edges, mastery %, glow values |
| `node.get_detail` | UI -> Core | Loads full node metadata, markdown reading, `review_primer`, C++ reference, prerequisite mastery |
| `session.build` | UI -> Core | Generates time-budgeted queue (5/15/30/45 min or Intersection/Node-Focused mode) |
| `exercise.instantiate` | UI -> Core | Renders a parameterized template with an explicit RNG seed + initial `SystemsLensSnapshot` |
| `exercise.submit` | UI -> Core | Grades response, updates FSRS-6 state & node mastery in SQLite, returns feedback + updated map glow + audio cue |
| `sandbox.compile_and_run` | UI -> Core | Compiles & executes user C++20 code in isolated child process, returns test results + step-by-step `SystemsLensSnapshot[]` |
| `tutor.ask` | UI -> Core | Sends Socratic prompt + active problem/code/Systems Lens context to Gemini API or local endpoint |

---

## 9. WebAssembly Showcase Target (GitHub Pages)

To make Silicon Mind immediately tryable in any browser with zero backend servers, the project defines a secondary **Static WebAssembly Showcase Target** (scheduled immediately after Phase 1 completes; see `docs/modules/02_wasm_pages_spec.md`).

### 9.1 Dual-Transport Architecture
Both delivery targets execute the exact same C++20 engine (`silicon_mind_fsrs`, `silicon_mind_graph`, `silicon_mind_templates`, `silicon_mind_storage`, `silicon_mind_ipc`) and share the identical JSON-RPC 2.0 contract:

```text
                       ui/ (React + TypeScript + Systems Lens)
                                         |
                                 ui/src/ipc/bridge.ts
                           +-------------+-------------+
                           |                           |
         Native Desktop (Primary)             Static Web Demo (GitHub Pages)
      window.silicon_mind_rpc (webview)     Emscripten C++20 Wasm (Embind)
             core/main.cpp                         core/wasm_main.cpp
                           |                           |
                           +-------------+-------------+
                                         v
                         core/ipc/IpcRouter (JSON-RPC 2.0)
                   [ Graph | FSRS-6 | Templates | SQLite Storage ]
```

- **Zero Duplicated Logic:** TypeScript (`ui/`) never re-implements FSRS-6, graph traversal, template grading, or SQLite queries for the web demo; `ui/src/ipc/bridge.ts` transparently selects native WebView IPC when `window.silicon_mind_rpc` is present and falls back to the Emscripten ES6 module loader in standard browsers.

### 9.2 Single-Threaded Wasm & Stock GitHub Pages Compatibility
- Compiled as **single-threaded WebAssembly** (no Emscripten pthreads / `SharedArrayBuffer`, and `SQLITE_THREADSAFE=0` under `EMSCRIPTEN`).
- Requires **no `COOP`/`COEP` HTTP response headers**, ensuring compatibility with stock GitHub Pages and any plain static file host.

### 9.3 Browser Persistence (`IDBFS`) & Packaged Content
- **SQLite Profiles in IndexedDB:** Emscripten mounts `/profiles` on `IDBFS` (IndexedDB-backed virtual filesystem), hydrating persisted `.sqlite` profiles before engine initialization and flushing back to IndexedDB after mutating RPC calls.
- **Non-WAL Journal Mode on Wasm:** Because SQLite WAL requires shared-memory `-shm` mapping unsupported on `IDBFS`, `ProfileStore` switches to a non-WAL journal mode (`PRAGMA journal_mode = DELETE;`) under `#ifdef __EMSCRIPTEN__` while keeping `PRAGMA foreign_keys = ON;` and identical schema/prepared-statement invariants.
- **Packaged Curriculum Assets:** Read-only `content/` JSON/Markdown packs are preloaded/embedded into the Emscripten virtual filesystem (`/content`) at build time so `ContentLoader` and `TemplateLoader` run unchanged.

### 9.4 Graceful Web Fallback for Desktop-Only Features
- Features that depend on local native toolchains or isolated OS child processes—specifically `sandbox.compile_and_run` (live C++20 compilation/tracing for `cpp_code` exercises)—are unavailable in static browser builds and return structured JSON-RPC error `-32008` (`kSandboxNotAvailable`).
- On the web target, the UI surfaces a **"Native Desktop Build Required"** badge on sandboxed C++ exercises and falls back to deterministic, pre-recorded `SystemsLensSnapshot` step-through traces so learners can still inspect stack/bit/register execution interactively.
