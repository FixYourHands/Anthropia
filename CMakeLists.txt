cmake_minimum_required(VERSION 3.20)

project(society_sim VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SOCIETY_SIM_BUILD_TESTS "Build sim_core unit tests" ON)
option(SOCIETY_SIM_BUILD_CLIENT "Build game_client (Phase 0 renderer)" OFF)
option(SOCIETY_SIM_CLANG_TIDY "Run clang-tidy (.clang-tidy, findings are errors) on project targets"
       OFF)

# Audit P4-J: lint while compiling. Applied per target, so FetchContent dependencies and the
# doctest-macro-heavy test sources are not linted.
if(SOCIETY_SIM_CLANG_TIDY)
    find_program(SOCIETY_SIM_CLANG_TIDY_EXE NAMES clang-tidy REQUIRED)
    set(SOCIETY_SIM_CLANG_TIDY_COMMAND ${SOCIETY_SIM_CLANG_TIDY_EXE})
    if(MINGW)
        # clang-tidy reads a g++ command line as MSVC unless told the target.
        list(APPEND SOCIETY_SIM_CLANG_TIDY_COMMAND --extra-arg=--target=x86_64-w64-windows-gnu)
    endif()
endif()
function(society_sim_lint target)
    if(SOCIETY_SIM_CLANG_TIDY)
        set_target_properties(${target} PROPERTIES
            CXX_CLANG_TIDY "${SOCIETY_SIM_CLANG_TIDY_COMMAND}"
        )
    endif()
endfunction()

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
    src/sim_core/knowledge/knowledge_registry.cpp
    src/sim_core/sim_engine.cpp
    src/sim_core/sim_engine_actions.cpp
    src/sim_core/sim_engine_agents.cpp
    src/sim_core/sim_engine_civic.cpp
    src/sim_core/sim_engine_diagnostics.cpp
    src/sim_core/sim_engine_settlement_work.cpp
    src/sim_core/social/band_storage.cpp
    src/sim_core/social/name_table.cpp
    src/sim_core/social/settlement_storage.cpp
    src/sim_core/social/social_graph.cpp
    src/sim_core/world/chunk_grid.cpp
    src/sim_core/world/wildlife_storage.cpp
    src/sim_core/world/world_grid.cpp
)
target_include_directories(sim_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(sim_core PUBLIC cxx_std_20)
# Cross-platform determinism (audit P2-L / P4-H): no FMA contraction or other value-changing
# float rewrites. PUBLIC because sim_core headers hold inline float math (trait_exp2).
if(MSVC)
    target_compile_options(sim_core PUBLIC /fp:precise)
else()
    target_compile_options(sim_core PUBLIC -ffp-contract=off)
endif()
target_link_libraries(sim_core PRIVATE sim_strict_warnings)
society_sim_lint(sim_core)

add_executable(sim_cli
    src/sim_cli/main.cpp
)
target_link_libraries(sim_cli PRIVATE sim_core sim_strict_warnings)
society_sim_lint(sim_cli)
if(MINGW)
    target_link_options(sim_cli PRIVATE -static)
endif()

if(SOCIETY_SIM_BUILD_TESTS OR SOCIETY_SIM_BUILD_CLIENT)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL
        "Avoid network checks once dependencies are populated")
    include(FetchContent)
    # Audit P4-L: dependencies that still declare cmake_minimum_required(VERSION < 3.5)
    # (doctest v2.4.11) are rejected by CMake 4.x without this. Earlier CMake ignores it.
    if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
        set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    endif()
endif()

if(SOCIETY_SIM_BUILD_TESTS)
    include(CTest)
    enable_testing()

    FetchContent_Declare(
        doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(doctest)

    add_executable(sim_core_tests
        tests/test_band_storage.cpp
        tests/test_calendar.cpp
        tests/test_chunk_grid.cpp
        tests/test_civic_scale.cpp
        tests/test_cognitive_tables.cpp
        tests/test_determinism.cpp
        tests/test_knowledge.cpp
        tests/test_name_table.cpp
        tests/test_person_storage.cpp
        tests/test_residency.cpp
        tests/test_rng_stream.cpp
        tests/test_settlement_storage.cpp
        tests/test_sim_engine.cpp
        tests/test_sim_random.cpp
        tests/test_slot_map.cpp
        tests/test_social_graph.cpp
        tests/test_scorer.cpp
        tests/test_storage_correctness.cpp
        tests/test_utility_ai.cpp
        tests/test_wildlife_storage.cpp
        tests/test_world_grid.cpp
        tests/test_world_scale.cpp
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

    # Regression gate (audit B0): fails on any invariant violation or state_hash drift.
    # Keep the golden in sync with GOLDEN_SOAK_BASIC in tests/test_determinism.cpp.
    # The same on every compiler and standard library since audit B14 (keyed sim_random draws).
    set(SOCIETY_SIM_SOAK_GOLDEN_HASH 5648673060361427332)
    # Audit B11 / P1-O: the client must enqueue SimCommands, not call SimEngine's *_mut().
    add_test(NAME client_no_direct_mutation
        COMMAND ${CMAKE_COMMAND} -DCLIENT_SRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}/src/game_client
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_client_mutation.cmake
    )
    add_test(NAME sim_cli_soak
        COMMAND sim_cli --seed 99 --pop 400 --prey 300 --predators 60 --ticks 2000
                --check-invariants --expect-hash ${SOCIETY_SIM_SOAK_GOLDEN_HASH}
    )
    # Audit B19 / P4-I: the other world configurations run clean through the CLI too.
    add_test(NAME sim_cli_wrap_zero_knowledge
        COMMAND sim_cli --seed 19 --pop 120 --prey 60 --predators 10 --ticks 400
                --world 160x96 --wrap --preset zero --check-invariants
    )
    # Bad arguments exit 2 without simulating. Arguments are '|'-separated.
    function(add_sim_cli_rejects_test case_name case_args)
        add_test(NAME sim_cli_rejects_${case_name}
            COMMAND ${CMAKE_COMMAND} -DSIM_CLI=$<TARGET_FILE:sim_cli> -DARGS=${case_args}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli_rejects.cmake
        )
    endfunction()
    add_sim_cli_rejects_test(seed_not_a_number "--seed|abc")
    add_sim_cli_rejects_test(negative_pop "--pop|-1")
    add_sim_cli_rejects_test(trailing_junk "--ticks|10x")
    add_sim_cli_rejects_test(missing_value "--ticks")
    add_sim_cli_rejects_test(unknown_flag "--frobnicate|1")
    add_sim_cli_rejects_test(unknown_preset "--preset|expert")
    add_sim_cli_rejects_test(world_too_small "--world|16x64")
    add_sim_cli_rejects_test(world_malformed "--world|64by64")
    add_sim_cli_rejects_test(expect_hash_overflow "--expect-hash|18446744073709551616")
endif()

if(SOCIETY_SIM_BUILD_CLIENT)
    set(BUILD_EXAMPLES OFF CACHE BOOL "Build raylib examples" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "Build third-party tests" FORCE)

    FetchContent_Declare(
        raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE
    )
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.7
        GIT_SHALLOW TRUE
    )
    FetchContent_Declare(
        rlimgui
        GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
        GIT_TAG Raylib_5_5
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(raylib imgui rlimgui)

    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    )
    target_include_directories(imgui
        SYSTEM PUBLIC
            ${imgui_SOURCE_DIR}
    )

    add_library(rlimgui STATIC
        ${rlimgui_SOURCE_DIR}/rlImGui.cpp
    )
    target_include_directories(rlimgui
        SYSTEM PUBLIC
            ${rlimgui_SOURCE_DIR}
    )
    target_compile_definitions(rlimgui PUBLIC NO_FONT_AWESOME)
    target_link_libraries(rlimgui PUBLIC raylib imgui)

    # Audit P2-O: the backend boundary is enforced by the build. game_client_core sees only
    # sim_core and Dear ImGui, so a <raylib.h> include there fails to compile; Raylib and
    # rlImGui are private to client_backend_raylib.
    add_library(game_client_core STATIC
        src/game_client/app/observer_app.cpp
        src/game_client/render/chunk_baker.cpp
        src/game_client/render/civic_overlay.cpp
        src/game_client/render/iso_camera.cpp
        src/game_client/render/iso_picking.cpp
        src/game_client/render/scene_pass.cpp
        src/game_client/render/sprites.cpp
        src/game_client/render/terrain_cache.cpp
        src/game_client/render/terrain_pass.cpp
        src/game_client/render/visual_tracker.cpp
        src/game_client/render/world_renderer.cpp
        src/game_client/ui/director_toolbar.cpp
        src/game_client/ui/inspector_panel.cpp
        src/game_client/ui/inspector_widgets.cpp
        src/game_client/ui/minimap_panel.cpp
        src/game_client/ui/person_inspector.cpp
        src/game_client/ui/person_inspector_tabs.cpp
        src/game_client/ui/settlement_inspector.cpp
        src/game_client/ui/ui_theme.cpp
    )
    target_include_directories(game_client_core
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(game_client_core
        PUBLIC
            sim_core
            imgui
        PRIVATE
            sim_strict_warnings
    )
    society_sim_lint(game_client_core)

    add_library(client_backend_raylib STATIC
        src/game_client/render/raylib_render_backend.cpp
    )
    target_link_libraries(client_backend_raylib
        PUBLIC
            game_client_core
        PRIVATE
            sim_strict_warnings
            raylib
            rlimgui
    )
    society_sim_lint(client_backend_raylib)

    add_executable(game_client
        src/game_client/main.cpp
    )
    target_link_libraries(game_client
        PRIVATE
            game_client_core
            client_backend_raylib
            sim_strict_warnings
    )
    society_sim_lint(game_client)
    if(MINGW)
        target_link_options(game_client PRIVATE -static)
    endif()

    # Renderer tests against a mock IRenderBackend: no Raylib, no window (audit B9, P4-N).
    if(SOCIETY_SIM_BUILD_TESTS)
        add_executable(client_render_tests
            tests/client/test_backend_slot_pool.cpp
            tests/client/test_client_main.cpp
            tests/client/test_client_ui.cpp
            tests/client/test_iso_camera.cpp
            tests/client/test_lod_policy.cpp
            tests/client/test_picking.cpp
            tests/client/test_scene_draw_counts.cpp
            tests/client/test_visual_tracker.cpp
            tests/client/test_world_renderer.cpp
        )
        target_include_directories(client_render_tests
            PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/client
        )
        target_link_libraries(client_render_tests
            PRIVATE
                game_client_core
                sim_strict_warnings
                doctest::doctest
        )
        if(MINGW)
            target_link_options(client_render_tests PRIVATE -static)
        endif()
        add_test(NAME client_render_tests COMMAND client_render_tests)

        # Audit P2-O: compile-fail check. A file built with game_client_core's usage
        # requirements that includes <raylib.h> must not compile.
        add_library(client_core_raylib_probe OBJECT EXCLUDE_FROM_ALL
            tests/client/raylib_include_probe.cpp
        )
        target_link_libraries(client_core_raylib_probe PRIVATE game_client_core)
        add_test(NAME client_core_rejects_raylib
            COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
                    --target client_core_raylib_probe --config $<CONFIG>
        )
        # Pass only on the missing-header error, not on any unrelated build failure.
        set_tests_properties(client_core_rejects_raylib PROPERTIES
            PASS_REGULAR_EXPRESSION "raylib\\.h"
        )
    endif()
endif()
