---
trigger: glob
globs: "**/core/**, **/CMakeLists.txt"
---
# C++20 Core Engine Rules

- Target **C++20** (`CMAKE_CXX_STANDARD 20`, warnings elevated: `-Wall -Wextra` / `/W4`).
- Prefer RAII, `std::unique_ptr`, `std::optional`, and value semantics; avoid raw owning `new`/`delete`.
- Keep each subsystem under `core/` (`graph`, `fsrs`, `templates`, `sandbox`, `storage`, `ai_bridge`, `ipc`) independently unit-testable with zero dependency on `webview` or GUI headers.
- **Wasm / Emscripten Portability:** Pure engine targets (`core/fsrs`, `core/graph`, `core/templates`, `core/storage`, `core/ipc`) must remain strictly portable ISO C++20 with zero Win32 (`<windows.h>`, Winsock), `webview`, or native child-process dependencies so the planned Emscripten WebAssembly target (`docs/modules/02_wasm_pages_spec.md`) compiles cleanly. Confine OS/shell/process code to `core/main.cpp`, `core/app/`, and `core/sandbox/`.
- **Sandbox Security:** `core/sandbox/` must invoke the local compiler (`g++`/`clang++`) and run user binaries inside a separate child process with enforced wall-clock timeout (default 2500 ms), bounded stdout/stderr capture, and temporary scratch directory cleanup.
- **Deterministic Seeds:** `core/templates/` must use an explicit PRNG seed (e.g., `std::mt19937_64`) passed per exercise instance so problems are 100% reproducible for debugging, replay, and grading.
- **SQLite Hygiene:** Use prepared statements exclusively (never string-interpolated SQL) and enable `PRAGMA foreign_keys = ON;` and `PRAGMA journal_mode = WAL;` (switching to a non-WAL journal mode such as `DELETE` under `#ifdef __EMSCRIPTEN__` for `IDBFS` compatibility).
