# Pure C++20 21-parameter FSRS-6 scheduler (zero GUI, WebView, JSON, or SQLite dependencies)
add_library(silicon_mind_fsrs STATIC
    fsrs/fsrs6_scheduler.cpp
)
target_include_directories(silicon_mind_fsrs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(silicon_mind_fsrs PRIVATE
    silicon_mind_warnings
)

# Pure C++20 Open-Access Complexity Hierarchy Graph Engine (zero GUI, WebView, SQLite, or storage dependencies)
add_library(silicon_mind_graph STATIC
    graph/content_loader.cpp
    graph/complexity_graph.cpp
)
target_include_directories(silicon_mind_graph PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(silicon_mind_graph
    PUBLIC
        nlohmann_json::nlohmann_json
    PRIVATE
        silicon_mind_warnings
)

# Pure C++20 Seeded Parameterized Template Engine (zero GUI, WebView, SQLite, storage, or FSRS dependencies)
add_library(silicon_mind_templates STATIC
    templates/expr_eval.cpp
    templates/template_loader.cpp
    templates/template_engine.cpp
)
target_include_directories(silicon_mind_templates PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(silicon_mind_templates
    PUBLIC
        nlohmann_json::nlohmann_json
    PRIVATE
        silicon_mind_warnings
)

# Pure C++20 SQLite profile storage library (zero webview or GUI dependencies)
add_library(silicon_mind_storage STATIC
    storage/profile_store.cpp
    storage/profile_manager.cpp
)
target_include_directories(silicon_mind_storage PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(silicon_mind_storage
    PUBLIC
        nlohmann_json::nlohmann_json
    PRIVATE
        SQLite::SQLite3
        silicon_mind_warnings
)

# Pure C++20 IPC library (zero webview or GUI dependencies)
add_library(silicon_mind_ipc STATIC
    ipc/ipc_router.cpp
    ipc/system_handlers.cpp
    ipc/profile_handlers.cpp
    ipc/graph_handlers.cpp
    ipc/exercise_handlers.cpp
)
target_include_directories(silicon_mind_ipc PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(silicon_mind_ipc
    PUBLIC
        nlohmann_json::nlohmann_json
        silicon_mind_storage
        silicon_mind_graph
        silicon_mind_templates
        silicon_mind_fsrs
    PRIVATE
        silicon_mind_warnings
)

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
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    target_compile_options(silicon_mind_wasm PRIVATE
        -fexceptions
    )
    target_link_options(silicon_mind_wasm PRIVATE
        -fexceptions
        -lembind
        -lidbfs.js
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createSiliconMindModule
        -sENVIRONMENT=web
        -sALLOW_MEMORY_GROWTH=1
        -sNO_EXIT_RUNTIME=1
        -sEXPORTED_RUNTIME_METHODS=FS,IDBFS
        "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/content@/content\""
    )
else()
    # Native desktop application shell
    if(WIN32)
        add_executable(silicon_mind WIN32
            main.cpp
            app/local_asset_server.cpp
        )
    else()
        add_executable(silicon_mind
            main.cpp
            app/local_asset_server.cpp
        )
    endif()

    target_include_directories(silicon_mind PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_compile_definitions(silicon_mind PRIVATE
        SILICON_MIND_REPO_ROOT="${CMAKE_SOURCE_DIR}"
        SILICON_MIND_REPO_UI_DIST="${CMAKE_SOURCE_DIR}/ui/dist"
        SILICON_MIND_REPO_PROFILES_DIR="${CMAKE_SOURCE_DIR}/data/profiles"
        SILICON_MIND_REPO_CONTENT_DIR="${CMAKE_SOURCE_DIR}/content"
    )
    target_link_libraries(silicon_mind PRIVATE
        silicon_mind_ipc
        webview::core
        silicon_mind_warnings
    )

    if(WIN32)
        target_link_libraries(silicon_mind PRIVATE ws2_32 shell32)
    endif()

    # Copy bundled ui/dist alongside the binary when it exists
    add_custom_command(TARGET silicon_mind POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:silicon_mind>/ui"
        COMMAND ${CMAKE_COMMAND}
            -DSRC_DIR="${CMAKE_SOURCE_DIR}/ui/dist"
            -DDST_DIR="$<TARGET_FILE_DIR:silicon_mind>/ui/dist"
            -P "${CMAKE_SOURCE_DIR}/cmake/CopyUiDist.cmake"
        COMMENT "Syncing ui/dist alongside silicon_mind binary (if built)"
    )

    # Always-run sync target so UI-only rebuilds refresh ui/dist next to silicon_mind.exe
    add_custom_target(silicon_mind_sync_ui ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:silicon_mind>/ui"
        COMMAND ${CMAKE_COMMAND}
            -DSRC_DIR="${CMAKE_SOURCE_DIR}/ui/dist"
            -DDST_DIR="$<TARGET_FILE_DIR:silicon_mind>/ui/dist"
            -P "${CMAKE_SOURCE_DIR}/cmake/CopyUiDist.cmake"
        DEPENDS silicon_mind
        COMMENT "Ensuring ui/dist is freshly synced alongside silicon_mind binary"
    )

    if(SILICON_MIND_BUILD_TESTS)
        add_executable(silicon_mind_ipc_tests
            tests/ipc_router_tests.cpp
        )
        target_link_libraries(silicon_mind_ipc_tests PRIVATE
            silicon_mind_ipc
            SQLite::SQLite3
            Catch2::Catch2WithMain
            silicon_mind_warnings
        )
        catch_discover_tests(silicon_mind_ipc_tests)

        add_executable(silicon_mind_storage_tests
            tests/profile_store_tests.cpp
        )
        target_link_libraries(silicon_mind_storage_tests PRIVATE
            silicon_mind_ipc
            silicon_mind_storage
            Catch2::Catch2WithMain
            silicon_mind_warnings
        )
        catch_discover_tests(silicon_mind_storage_tests)

        add_executable(silicon_mind_fsrs_tests
            tests/fsrs6_scheduler_tests.cpp
        )
        target_link_libraries(silicon_mind_fsrs_tests PRIVATE
            silicon_mind_fsrs
            Catch2::Catch2WithMain
            silicon_mind_warnings
        )
        catch_discover_tests(silicon_mind_fsrs_tests)

        add_executable(silicon_mind_graph_tests
            tests/graph_engine_tests.cpp
        )
        target_compile_definitions(silicon_mind_graph_tests PRIVATE
            SILICON_MIND_REPO_CONTENT_DIR="${CMAKE_SOURCE_DIR}/content"
        )
        target_link_libraries(silicon_mind_graph_tests PRIVATE
            silicon_mind_ipc
            silicon_mind_graph
            silicon_mind_storage
            silicon_mind_fsrs
            Catch2::Catch2WithMain
            silicon_mind_warnings
        )
        catch_discover_tests(silicon_mind_graph_tests)

        add_executable(silicon_mind_templates_tests
            tests/template_engine_tests.cpp
        )
        target_compile_definitions(silicon_mind_templates_tests PRIVATE
            SILICON_MIND_REPO_CONTENT_DIR="${CMAKE_SOURCE_DIR}/content"
        )
        target_link_libraries(silicon_mind_templates_tests PRIVATE
            silicon_mind_ipc
            silicon_mind_templates
            silicon_mind_graph
            silicon_mind_storage
            silicon_mind_fsrs
            Catch2::Catch2WithMain
            silicon_mind_warnings
        )
        catch_discover_tests(silicon_mind_templates_tests)
    endif()
endif()
