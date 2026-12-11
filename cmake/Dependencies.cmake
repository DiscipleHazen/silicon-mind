include(FetchContent)

# Avoid noisy DOWNLOAD_EXTRACT_TIMESTAMP warnings in CMake 3.24+
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# 1. nlohmann/json (header-only JSON-RPC & content serialization)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# 2. SQLite3 official C amalgamation (ready for Step 1.2 ProfileStore)
FetchContent_Declare(
    sqlite3_amalgamation
    URL https://sqlite.org/2026/sqlite-amalgamation-3550000.zip
)
FetchContent_MakeAvailable(sqlite3_amalgamation)

add_library(sqlite3 STATIC
    "${sqlite3_amalgamation_SOURCE_DIR}/sqlite3.c"
)
target_include_directories(sqlite3 PUBLIC
    "${sqlite3_amalgamation_SOURCE_DIR}"
)
if(EMSCRIPTEN)
    target_compile_definitions(sqlite3 PUBLIC
        SQLITE_THREADSAFE=0
        SQLITE_OMIT_LOAD_EXTENSION
        SQLITE_ENABLE_FTS5
        SQLITE_ENABLE_JSON1
    )
else()
    target_compile_definitions(sqlite3 PUBLIC
        SQLITE_THREADSAFE=1
        SQLITE_ENABLE_FTS5
        SQLITE_ENABLE_JSON1
    )
endif()
if(MSVC)
    target_compile_options(sqlite3 PRIVATE /W0)
else()
    target_compile_options(sqlite3 PRIVATE -w)
endif()
add_library(SQLite::SQLite3 ALIAS sqlite3)

# 3. webview/webview (native Edge WebView2 on Windows, WebKitGTK on Linux)
if(NOT EMSCRIPTEN)
    set(WEBVIEW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WEBVIEW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WEBVIEW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(WEBVIEW_ENABLE_PACKAGING OFF CACHE BOOL "" FORCE)
    set(WEBVIEW_MSWEBVIEW2_BUILTIN_IMPL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        webview
        GIT_REPOSITORY https://github.com/webview/webview.git
        GIT_TAG        0.12.0
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(webview)
endif()

# 4. Catch2 v3 (C++20 unit testing)
if(SILICON_MIND_BUILD_TESTS AND NOT EMSCRIPTEN)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    include(Catch)
endif()
