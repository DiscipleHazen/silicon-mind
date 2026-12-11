# Silicon Mind

An offline-first **C++20 hybrid desktop & WebAssembly** spaced-repetition and computer-systems learning studio. Every abstract concept across mathematics, computer science, hardware, and simulation maps directly to C++20 code, algorithmic complexity, and interactive hardware/memory execution in a docked **Systems Lens** panel.

**Live WebAssembly Showcase (GitHub Pages):** [https://DiscipleHazen.github.io/silicon-mind/](https://DiscipleHazen.github.io/silicon-mind/)

> The browser showcase compiles the exact same C++20 engine (FSRS-6 scheduler, open-access DAG graph, seeded parameterized template engine, and SQLite3 persisted in IndexedDB via Emscripten `IDBFS`) to single-threaded WebAssembly with zero backend servers. Desktop-only features such as isolated native C++20 sandbox compilation degrade gracefully with deterministic Systems Lens trace playback.

---

## Core Architecture

Silicon Mind enforces strict one-way decoupling across three layers and dual transports sharing a single **JSON-RPC 2.0** contract:

```text
+------------------------------------------------------------------------------+
|  LAYER 1: PRESENTATION UI (ui/ — Vite + React + TypeScript + Three.js/KaTeX) |
|  Complexity Atlas  |  Split-Screen Problem & Primer Stage  |  Systems Lens   |
+--------------------------------------+---------------------------------------+
                                       | ui/src/ipc/bridge.ts (JSON-RPC 2.0)
                  +--------------------+--------------------+
                  |                                         |
    Native Desktop (Primary)                   Static Web Showcase (Pages)
   webview/webview (Edge WebView2 /            Emscripten C++20 Wasm (Embind)
   WebKitGTK) + LocalAssetServer               + IDBFS IndexedDB Persistence
           core/main.cpp                              core/wasm_main.cpp
                  |                                         |
                  +--------------------+--------------------+
                                       v
+------------------------------------------------------------------------------+
|  LAYER 2: PURE C++20 ENGINES (core/ — Zero UI / OS Shell Dependencies)       |
|  FSRS-6 (21-param) | Open-Access DAG | Seeded Templates | SQLite3 | IpcRouter|
+--------------------------------------+---------------------------------------+
                                       | Schema-Validated Data Packs
+--------------------------------------v---------------------------------------+
|  LAYER 3: DATA & CONTENT (content/ — Draft 2020-12 JSON Schemas + Markdown)  |
+------------------------------------------------------------------------------+
```

### Highlights
- **21-Parameter FSRS-6 Scheduler (`core/fsrs/`):** Pure C++20 implementation (`w0..w20`) with trainable power-law forgetting curves, same-day short-term stability updates, and Catch2 reference test vectors.
- **Open-Access Non-Linear Complexity Atlas (`core/graph/`):** No hard locks—enter any tier immediately. Prerequisite mastery below 70% surfaces collapsible college-style **Review Primers** with direct prerequisite jump links while mastery illuminates nodes and cross-tier bridge filaments.
- **Deterministic Seeded Problem Engine (`core/templates/`):** Cross-platform `SplitMix64` PRNG + recursive-descent expression evaluator generating reproducible exercises with strict answer-key redaction and stateless grading.
- **High-Craft Systems Lens (`ui/src/components/visualizers/`):**
  - `bit_register_viewer`: 8/16/32/64-bit byte-lane register grid with `BigInt` hex/decimal readouts, ALU `CF`/`OF`/`ZF` flags, and animated overflow wraparound diffs.
  - `memory_stack_grid`: Volumetric 3D Three.js virtual memory & call-stack visualizer with 3-level semantic zoom (`VMEM` / `FRAME` / `BYTES`), Win64 / SysV AMD64 ABI inspection, and live theme reactivity.
- **Zero-PII Local Profiles (`core/storage/`):** Prepared-statement SQLite3 profiles (WAL mode natively; `DELETE` mode over `IDBFS` on Wasm) with JSON export and `RESET`-guarded progress wipes.

---

## Local Development & Build

### Prerequisites
- **C++20 Compiler & Build Tools:** Visual Studio 2022/2026 (MSVC x64) on Windows, or GCC 11+ / Clang 15+ + `libwebkit2gtk-4.1-dev` on Linux
- **CMake** 3.24+
- **Node.js** 20+ (22 LTS recommended)
- **Python** 3.10+ (`pip install jsonschema` for full Draft 2020-12 content validation)
- *(Optional, for local Wasm builds)* **Emscripten SDK** (`emsdk` 3.1.74+)

### 1. Build the Frontend UI
```bash
npm --prefix ui ci
npm --prefix ui run typecheck
npm --prefix ui run build
```

### 2. Build & Test Native Desktop App

**Windows (MSVC x64):**
```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure

# Headless Core + Graph + Template self-check
.\build\bin\Release\silicon_mind.exe --check-ping

# Launch desktop application
.\build\bin\Release\silicon_mind.exe
```

**Linux (GCC / Clang + WebKitGTK):**
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

./build/bin/silicon_mind --check-ping
./build/bin/silicon_mind
```

### 3. Build the WebAssembly Showcase Locally *(Optional)*
```bash
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DSILICON_MIND_BUILD_TESTS=OFF
cmake --build build-wasm --target silicon_mind_wasm --parallel

mkdir -p ui/public/wasm
cp build-wasm/bin/silicon_mind_wasm.{js,wasm,data} ui/public/wasm/
npm --prefix ui run build
npm --prefix ui run preview
```

### 4. Repository Validation Checks
```bash
python scripts/validate_content.py
python scripts/check_design.py
```

---

## Documentation
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Master 3-layer architecture, FSRS-6 spec, IPC contract, and Wasm target design
- [DESIGN.md](DESIGN.md) — Silicon Studio v2 visual craft standard and token rules
- [docs/DEV_LOG.md](docs/DEV_LOG.md) — Engineering milestone and verification log

## License
Released under the [MIT License](LICENSE).
