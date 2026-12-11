# Module Spec 02 — WebAssembly GitHub Pages Demo Target

**Goal:** Ship a zero-backend, offline-capable static WebAssembly showcase of the real Silicon Mind C++20 engine on GitHub Pages immediately after Phase 1 (Step 1.6) completes—with zero regressions to the native Windows/Linux desktop application.

**Definition of Done:** Push to `main` -> GitHub Actions compiles the pure C++20 engine via Emscripten (`emcmake cmake`) + builds `ui/` via Vite -> deploys to GitHub Pages -> visitor opens the static URL in any modern browser -> creates a local profile -> explores the Complexity Map -> solves seeded exercises with live Systems Lens playback -> FSRS-6 updates SQLite in IndexedDB (`IDBFS`) -> hard-refreshes the page offline and confirms all progress persists, while desktop-only C++ sandbox exercises gracefully display a **"Native Desktop Build Required"** badge with pre-recorded Systems Lens traces.

---

## Architectural Constraints

- **Identical JSON-RPC Core:** Both desktop (`core/main.cpp`) and web (`core/wasm_main.cpp`) route through `silicon_mind::ipc::IpcRouter` and `ui/src/ipc/bridge.ts`. No FSRS-6, graph, template, or storage logic is duplicated in TypeScript.
- **Single-Threaded Wasm Only:** No pthreads, no `SharedArrayBuffer`, and no `COOP`/`COEP` headers required—fully compatible with stock GitHub Pages.
- **Zero Impact on Native Desktop:** Native `silicon_mind` desktop builds, `webview/webview`, WAL-mode SQLite, and Catch2 unit test targets remain strictly unchanged.

---

## Step-by-Step Implementation Plan

### Step 2.1 — Portability Guards (`cmake/Dependencies.cmake`, `core/storage/profile_store.cpp`, `core/ipc/system_handlers.cpp`)
- **`cmake/Dependencies.cmake`:**
  - Guard `webview/webview` fetch with `if(NOT EMSCRIPTEN)` so Emscripten builds never pull native Win32/WebKitGTK dependencies.
  - Guard `Catch2` fetch with `if(SILICON_MIND_BUILD_TESTS AND NOT EMSCRIPTEN)`.
  - Configure SQLite thread-safety per target: `SQLITE_THREADSAFE=0` when `EMSCRIPTEN` is set (single-threaded Wasm), keeping `SQLITE_THREADSAFE=1` for native desktop builds.
- **`core/storage/profile_store.cpp`:**
  - In `ProfileStore::configure_pragmas()`, keep `PRAGMA foreign_keys = ON;` universally and guard journal mode:
    ```cpp
    #ifdef __EMSCRIPTEN__
        SqliteStmt(*db_, "PRAGMA journal_mode = DELETE;").execute();
    #else
        SqliteStmt(*db_, "PRAGMA journal_mode = WAL;").execute();
    #endif
    ```
    (`WAL` requires shared-memory `-shm` mapping unsupported by Emscripten `IDBFS`; `DELETE` preserves single-file `.sqlite` atomic persistence across `FS.syncfs()` flushes.)
- **`core/ipc/system_handlers.cpp`:**
  - Extend `system.ping` payload with runtime metadata so the UI can adapt cleanly without guessing:
    - `"runtime"`: `"wasm"` under `#ifdef __EMSCRIPTEN__`, otherwise `"desktop"`.
    - `"capabilities"`: `{ "cpp_sandbox": false }` on Wasm (`true` on desktop once `core/sandbox/` is wired).

### Step 2.2 — Emscripten C++20 Entry Point (`core/wasm_main.cpp`)
- Create `core/wasm_main.cpp` (compiled only when `EMSCRIPTEN` is true) instantiating the shared engine stack:
  - `silicon_mind::storage::ProfileManager` rooted at `/profiles` (backed by `IDBFS`).
  - `silicon_mind::graph::ComplexityGraph` loaded from preloaded `/content`.
  - `silicon_mind::templates::TemplateEngine` loaded from `/content` and cross-validated against `ComplexityGraph`.
  - `silicon_mind::ipc::IpcRouter` with `register_system_handlers`, `register_profile_handlers`, `register_graph_handlers`, and `register_exercise_handlers`.
  - Register a web-target `sandbox.compile_and_run` handler that throws `IpcError(kSandboxNotAvailable, "Native desktop build required for live C++20 sandbox execution.")` (`-32008`).
- Expose minimal Embind API (`#include <emscripten/bind.h>`):
  - `init_engine(std::string profiles_dir, std::string content_dir)` — initializes `ProfileManager`, `ComplexityGraph`, `TemplateEngine`, and `IpcRouter` **after** JS finishes mounting and hydrating `IDBFS`.
  - `dispatch_rpc(std::string raw_request)` — invokes `router.dispatch(raw_request)` and returns the JSON-RPC 2.0 response string synchronously.
- **`IDBFS` Mount & Sync Lifecycle (coordinated with `ui/src/ipc/bridge.ts`):**
  1. Instantiate Emscripten module.
  2. Create `/profiles` (`FS.mkdir('/profiles')` if absent) and mount `IDBFS` (`FS.mount(IDBFS, {}, '/profiles')`).
  3. Hydrate from IndexedDB (`FS.syncfs(true, callback)`).
  4. Call `module.init_engine('/profiles', '/content')`.
  5. After any mutating JSON-RPC method (`profile.create`, `profile.select`, `profile.reset`, `exercise.submit`), serialize a `FS.syncfs(false, callback)` flush back to IndexedDB so writes never overlap and survive page refresh.

### Step 2.3 — Emscripten CMake Target (`core/CMakeLists.txt`)
- Wrap the native desktop executable (`silicon_mind`, `app/local_asset_server.cpp`, `webview::core`, `CopyUiDist.cmake`) and native Catch2 tests inside `if(NOT EMSCRIPTEN)`.
- Add an `if(EMSCRIPTEN)` block building the Wasm showcase target:
  ```cmake
  if(EMSCRIPTEN)
      add_executable(silicon_mind_wasm
          wasm_main.cpp
      )
      target_include_directories(silicon_mind_wasm PRIVATE
          "${CMAKE_CURRENT_SOURCE_DIR}"
      )
      target_link_libraries(silicon_mind_wasm PRIVATE
          silicon_mind_ipc
          silicon_mind_warnings
      )
      set_target_properties(silicon_mind_wasm PROPERTIES
          OUTPUT_NAME "silicon_mind_wasm"
          SUFFIX ".js"
      )
      target_link_options(silicon_mind_wasm PRIVATE
          -lembind
          -lidbfs.js
          -sMODULARIZE=1
          -sEXPORT_ES6=1
          -sEXPORT_NAME=createSiliconMindModule
          -sENVIRONMENT=web
          -sALLOW_MEMORY_GROWTH=1
          -sNO_EXIT_RUNTIME=1
          "-sEXPORTED_RUNTIME_METHODS=['FS','IDBFS']"
          --preload-file "${CMAKE_SOURCE_DIR}/content@/content"
      )
  endif()
  ```
- Artifact staging:
  - Emscripten outputs `silicon_mind_wasm.js`, `silicon_mind_wasm.wasm`, and `silicon_mind_wasm.data`.
  - Copy staged outputs into `ui/public/wasm/` prior to `npm --prefix ui run build` (keep `ui/public/wasm/` git-ignored so generated Wasm binaries stay out of source control).
  - Note: For very small demos, `--embed-file` is an optional alternative to `--preload-file`, but `--preload-file` keeps JS parse times low and maps cleanly to static asset caching on GitHub Pages.

### Step 2.4 — Dual-Transport Bridge & Vite Base Path (`ui/src/ipc/bridge.ts`, `ui/vite.config.ts`)
- **Runtime Detection in `ui/src/ipc/bridge.ts`:**
  - Preserve `isNativeBridgeAvailable()` (`typeof window.silicon_mind_rpc === 'function'`).
  - Export `getRuntimeMode(): 'desktop' | 'wasm'` (returning `'desktop'` when the native WebView bridge is attached, `'wasm'` otherwise).
  - When native bridge is absent, lazily initialize a singleton Wasm transport:
    1. Dynamically import `${import.meta.env.BASE_URL}wasm/silicon_mind_wasm.js` (or bundled ES6 wrapper with `/* @vite-ignore */`) and invoke `createSiliconMindModule` with `locateFile` resolving `${import.meta.env.BASE_URL}wasm/` + `path`.
    2. Mount `IDBFS` on `/profiles`, await `FS.syncfs(true, ...)`, and call `module.init_engine('/profiles', '/content')`.
    3. Route `rpcCall(method, params)` through `module.dispatch_rpc(JSON.stringify(request))`, parsing the returned JSON-RPC response identically to the desktop transport.
    4. Chain a serialized `syncIdbfsToIndexedDb()` (`FS.syncfs(false, ...)`) queue after mutating RPC calls (`profile.create`, `profile.select`, `profile.reset`, `exercise.submit`).
- **Graceful Web Fallback in UI:**
  - When `getRuntimeMode() === 'wasm'` (or `system.ping` reports `capabilities.cpp_sandbox === false`) and a user opens a `cpp_code` problem or invokes `sandbox.compile_and_run` (receiving `-32008`), render an understated Silicon Studio v2 **"Native Desktop Build Required"** badge alongside pre-recorded/deterministic `SystemsLensSnapshot` playback rather than an unhandled error.
- **Vite Base Path (`ui/vite.config.ts`):**
  - Read optional `VITE_BASE_PATH` environment variable so GitHub Pages subpath hosting (`https://<user>.github.io/<repo>/`) and local desktop `LocalAssetServer` (`/`) both resolve assets and `wasm/*` files cleanly:
    ```ts
    export default defineConfig({
      base: process.env.VITE_BASE_PATH || './',
      plugins: [react()],
    })
    ```

### Step 2.5 — GitHub Actions Pages Pipeline (`.github/workflows/deploy-pages.yml`)
- Trigger on `push` to `main` and manual `workflow_dispatch`.
- Configure official GitHub Pages permissions (`contents: read`, `pages: write`, `id-token: write`) and concurrency group `"pages"`.
- **Build Job (`build` on `ubuntu-latest`):**
  1. `actions/checkout@v4`
  2. Run repository guardrails: `python3 scripts/validate_content.py` and `python3 scripts/check_design.py`.
  3. Install Emscripten toolchain (`mymindstorm/setup-emsdk@v14` pinned to a specific tested emsdk release).
  4. Configure and build the Wasm engine:
     ```bash
     emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DSILICON_MIND_BUILD_TESTS=OFF
     cmake --build build-wasm --target silicon_mind_wasm --parallel
     ```
  5. Stage `build-wasm/bin/silicon_mind_wasm.{js,wasm,data}` into `ui/public/wasm/`.
  6. Setup Node.js (`actions/setup-node@v4`), install UI dependencies (`npm --prefix ui ci`), typecheck (`npm --prefix ui run typecheck`), and build with repo base path:
     ```bash
     VITE_BASE_PATH="/${{ github.event.repository.name }}/" npm --prefix ui run build
     ```
  7. Upload `ui/dist` via `actions/upload-pages-artifact@v3`.
- **Deploy Job (`deploy`):**
  - Deploy artifact via `actions/deploy-pages@v4` to the `github-pages` environment.

---

## Verification Criteria

All five gates must pass before marking the WebAssembly GitHub Pages target complete:

1. **Desktop Build Unaffected:**
   - Native desktop CMake configure + `Debug` & `Release` builds succeed with 0 warnings / 0 errors.
   - All Catch2 unit test suites (`ctest`) and `silicon_mind --check-ping` pass unchanged.
2. **Wasm Build & Single-Threaded Hygiene:**
   - `emcmake cmake` + `silicon_mind_wasm` builds cleanly with 0 warnings / 0 errors.
   - Generated JS/Wasm contains no pthread/`SharedArrayBuffer` dependency and runs on a plain static HTTP server without `COOP`/`COEP` headers.
3. **Browser Boot & Subpath Loading:**
   - Serving `ui/dist/` under both root (`/`) and a simulated Pages subpath (`/silicon-mind/`) loads `silicon_mind_wasm.js`, `.wasm`, and `.data` with zero console errors; `system.ping` returns `status: "ok"` and `runtime: "wasm"`.
4. **Offline FSRS / Graph / Template Persistence Round-Trip:**
   - Create a local profile -> open the Complexity Map -> instantiate and submit a seeded exercise -> verify FSRS-6 card state updates and node illumination increases -> switch browser DevTools to **Offline** and hard-reload -> confirm profile, mastery glow, FSRS card state, and review logs persist intact from `IDBFS` (IndexedDB).
5. **Graceful Sandbox Fallback:**
   - Triggering `sandbox.compile_and_run` or viewing a `cpp_code` exercise on the web target returns `-32008` cleanly and displays the **"Native Desktop Build Required"** badge with pre-recorded Systems Lens trace playback.
