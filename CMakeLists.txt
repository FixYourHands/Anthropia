cmake_minimum_required(VERSION 3.20)

project(society_sim VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SOCIETY_SIM_BUILD_TESTS "Build sim_core unit tests" ON)
option(SOCIETY_SIM_BUILD_CLIENT "Build game_client (Phase 0 renderer)" OFF)

add_library(sim_strict_warnings INTERFACE)
if(MSVC)
    target_compile_options(sim_strict_warnings INTERFACE /W4 /WX /permissive-)
else()
    target_compile_options(sim_strict_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        -Wconversion
        -Wsign-conversion
    )
endif()

add_library(sim_core STATIC
    src/sim_core/agents/person_storage.cpp
    src/sim_core/sim_engine.cpp
    src/sim_core/world/chunk_grid.cpp
    src/sim_core/world/wildlife_storage.cpp
    src/sim_core/world/world_grid.cpp
)
target_include_directories(sim_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(sim_core PUBLIC cxx_std_20)
target_link_libraries(sim_core PRIVATE sim_strict_warnings)

add_executable(sim_cli
    src/sim_cli/main.cpp
)
target_link_libraries(sim_cli PRIVATE sim_core sim_strict_warnings)
if(MINGW)
    target_link_options(sim_cli PRIVATE -static)
endif()

if(SOCIETY_SIM_BUILD_TESTS)
    include(CTest)
    enable_testing()

    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL
        "Avoid network checks once dependencies are populated")
    include(FetchContent)
    FetchContent_Declare(
        doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(doctest)

    add_executable(sim_core_tests
        tests/test_chunk_grid.cpp
        tests/test_cognitive_tables.cpp
        tests/test_person_storage.cpp
        tests/test_sim_engine.cpp
        tests/test_slot_map.cpp
        tests/test_utility_ai.cpp
        tests/test_world_grid.cpp
    )
    target_link_libraries(sim_core_tests
        PRIVATE
            sim_core
            sim_strict_warnings
            doctest::doctest
    )
    if(MINGW)
        target_link_options(sim_core_tests PRIVATE -static)
    endif()
    add_test(NAME sim_core_tests COMMAND sim_core_tests)
endif()
