# Silicon Mind — Project Constitution

Silicon Mind is a hybrid C++20 desktop spaced-repetition and computer-systems learning application. Every abstract concept across mathematics, computer science, physics, graphics, and philosophy maps explicitly to C++20 code, time/space complexity, and hardware/memory execution on a dedicated right-hand Systems Lens panel.

## Non-Negotiable Architectural Rules
1. **Strict 3-Layer Decoupling:**
   - `core/` (C++20 + CMake): Pure backend engines (DAG graph, FSRS-6 scheduler, parameterized template engine, isolated C++ compiler/tracer sandbox, SQLite profile storage, optional AI tutor context bridge). Never import UI or browser logic into `core/`.
   - `ui/` (Vite + React + TypeScript + WebGL/Canvas/SVG inside native WebView): Presentation layer, Complexity Map main menu, Problem Stage, right-hand Systems Lens visualizers, Monaco editor, KaTeX math, Web Audio engine. Never compute FSRS math or mutate SQLite directly from `ui/`.
   - `content/` (Data-driven JSON + Markdown): Curriculum nodes, parameterized templates, readings, and graph edges. Adding subjects or problems must NEVER require recompiling `core/`.
2. **Typed JSON-RPC IPC Only:** All communication between `ui/` and `core/` passes through `core/ipc/` using documented JSON contracts.
3. **Open-Access Non-Linear Learning + Built-In Review:** Users can explore and practice ANY node in ANY tier at any time. Prerequisite edges are visual scaffolding and review anchors—never hard locks. Higher-tier nodes provide a built-in `review_primer` (concise recap + quick diagnostic warmup + clickable prerequisite links).
4. **High Granularity:** Keep every node atomic (one focused concept per node) so FSRS-6 tracks retention cleanly and cross-subject intersections stay razor-sharp.
5. **Visualization Craft Standard:** Never ship bare-bones placeholder tables or unstyled boxes for the Systems Lens or Complexity Map. Visualizers must be smooth, interactive, step-scrubbable, synchronized to C++ source lines, and visually cohesive under the Silicon Mind dark-lab theme.
6. **Sandbox Isolation:** User C++ code MUST compile and execute in an isolated child process with strict CPU timeout (2-3s) and memory caps—never in-process.
7. **Living Documentation Protocol:**
   - Before editing code, read `docs/ARCHITECTURE.md` and the last 3 entries of `docs/DEV_LOG.md`.
   - After completing and verifying any task, append a concise entry to `docs/DEV_LOG.md`.
   - After modifying any file in `content/`, run `python scripts/validate_content.py`.
