cmake_minimum_required(VERSION 3.24)

project(atlas-db
    VERSION 0.1.0
    DESCRIPTION "A small append-only key-value database in C++"
    LANGUAGES CXX
)

option(ATLASDB_BUILD_TESTS "Build Atlas DB tests" ON)
option(ATLASDB_BUILD_BENCHMARKS "Build Atlas DB benchmark" ON)

add_library(atlasdb_core
    src/database.cpp
)

target_compile_features(atlasdb_core PUBLIC cxx_std_17)

target_include_directories(atlasdb_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

if(MSVC)
    target_compile_options(atlasdb_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(atlasdb_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(atlasdb
    src/main.cpp
)
target_link_libraries(atlasdb PRIVATE atlasdb_core)

if(ATLASDB_BUILD_BENCHMARKS)
    add_executable(atlasdb_bench
        bench/bench.cpp
    )
    target_link_libraries(atlasdb_bench PRIVATE atlasdb_core)
endif()

include(CTest)

if(BUILD_TESTING AND ATLASDB_BUILD_TESTS)
    include(FetchContent)

    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE
    )

    FetchContent_MakeAvailable(Catch2)

    add_executable(atlasdb_tests
        tests/database_tests.cpp
    )
    target_link_libraries(atlasdb_tests
        PRIVATE
            atlasdb_core
            Catch2::Catch2WithMain
    )

    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    include(Catch)
    catch_discover_tests(atlasdb_tests)

    add_test(
        NAME atlasdb_cli_smoke
        COMMAND ${CMAKE_COMMAND}
            "-DATLASDB_CLI=$<TARGET_FILE:atlasdb>"
            "-DTEST_WORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/cli-smoke"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.cmake"
    )
endif()

