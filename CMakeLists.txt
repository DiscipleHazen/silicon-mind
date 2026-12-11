cmake_minimum_required(VERSION 3.24)

# Allow fetched third-party CMakeLists targeting older CMake versions under CMake 4.x
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Minimum policy version for dependencies")

project(silicon_mind VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

option(SILICON_MIND_BUILD_TESTS "Build C++20 unit tests with Catch2" ON)

add_library(silicon_mind_warnings INTERFACE)
if(MSVC)
    target_compile_options(silicon_mind_warnings INTERFACE
        /W4
        /permissive-
        /Zc:__cplusplus
        /utf-8
        /EHsc
    )
    target_compile_definitions(silicon_mind_warnings INTERFACE
        NOMINMAX
    )
else()
    target_compile_options(silicon_mind_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

if(EMSCRIPTEN)
    target_compile_options(silicon_mind_warnings INTERFACE -fexceptions)
    target_link_options(silicon_mind_warnings INTERFACE -fexceptions)
endif()

include(cmake/Dependencies.cmake)

if(SILICON_MIND_BUILD_TESTS AND NOT EMSCRIPTEN)
    include(CTest)
    enable_testing()
endif()

add_subdirectory(core)
