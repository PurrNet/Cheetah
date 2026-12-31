cmake_minimum_required(VERSION 3.25)
# Static libraries listed once more only for linkers that need it: Apple's
# warns about a repeated one, as a program that links the engine and the
# platform layer would get otherwise. CMake 3.29 and later.
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

# Always build with clang, however CMake is invoked (presets, IDE profiles, plain `cmake -B`).
# On Linux, a purr with clang inside is one for other machines: built for the oldest glibc purr supports.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(CMAKE_HOST_LINUX AND PURR_EMBED_LLVM)
        set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/linux-toolchain.cmake")
    else()
        set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/clang-toolchain.cmake")
    endif()
endif()

project(Purr LANGUAGES C)

# AppleClang is Apple's build of clang.
if(NOT CMAKE_C_COMPILER_ID MATCHES "^(Apple)?Clang$" OR NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    message(FATAL_ERROR "Purr builds with clang only. "
                        "Found ${CMAKE_C_COMPILER_ID} (${CMAKE_C_COMPILER_FRONTEND_VARIANT} frontend).")
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Web builds: WebAssembly through clang and wasi-libc (cmake/wasi-toolchain.cmake).
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    set(PURR_WEB ON)
    set(CMAKE_EXECUTABLE_SUFFIX .wasm) # CMake's WASI platform leaves it empty
    # Threads, which older clang doesn't take from the target's name. Only when
    # compiling: older clang warns that -pthread does nothing for a link. And
    # WebAssembly's SIMD, whose operations give the same results on every
    # machine (relaxed SIMD's don't, and stays off for determinism).
    add_compile_options(-pthread -msimd128)
else()
    set(PURR_WEB OFF)
endif()
# Android builds: through clang with Android's NDK (cmake/android-toolchain.cmake).
# Games are shared libraries the app loads, which link the engine's static
# libraries, so everything is position-independent.
if(CMAKE_C_COMPILER_TARGET MATCHES "android")
    set(PURR_ANDROID ON)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
else()
    set(PURR_ANDROID OFF)
endif()
# Linux: the installed platform library goes into the shared library an editor loads (`purr unity`'s embed, Godot's
# extension), which ld refuses from the PIE objects clang makes by default there; Windows' and Apple's code is
# position-independent anyway.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
# iOS builds: through Xcode's clang (cmake/ios-toolchain.cmake). A game there runs inside another program's window,
# Unity's (purr/embed.h), so this builds the engine, the platform layer with no window of its own and the tests
# that need none, which run in the simulator.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(PURR_IOS ON)
else()
    set(PURR_IOS OFF)
endif()

include(cmake/Sanitizers.cmake)
include(cmake/ThreadTests.cmake) # The label `threads` (purr_threads_test), which the tsan preset runs
include(cmake/PurrFlags.cmake)
include(cmake/Purr.cmake)
include(cmake/WebTest.cmake)
find_program(PURR_NODE NAMES node) # Tests that run Node: web builds need it anyway

option(PURR_PLATFORM "Build the platform layer and what's built on it." ON)
option(PURR_VISUALIZERS "Build every native game as purr's debug builds are, with its natvis and LLDB views (purr_add_game VISUALIZERS)" OFF)
option(PURR_TOOLS_ONLY "Build only purrc, as web builds do for their host (cmake/HostPurrc.cmake)" OFF)
# Folders outside this repo built as part of it, after the engine's own games:
# a list of paths, each with a CMakeLists.txt that uses purr_add_game and the
# engine's targets as the games here do.
set(PURR_EXTERNAL_DIRS "" CACHE STRING "Folders outside this repo built with it (games and their tests)")

# What the purr command says it is. Release builds get the version
# semantic-release picked (.github/workflows/release.yml, -DPURR_VERSION);
# anything else is a development build. purrc has it too, for
# `#if PURR_0_3_OR_NEWER`, so web and Android builds' host purrc gets the same
# (cmake/HostPurrc.cmake).
# A development build is the newest version released from this checkout's
# history, with -dev: a release marks the commit it was built from with the tag
# purr-v<version>. VERSION is the floor for a checkout with
# no tags. Releases commit nothing back to the branch, so VERSION stays 0.0.0
# here.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PURR_BASE_VERSION LIMIT_COUNT 1)
# purr and every registered frontend's packages/addons are released together as one version
# (frontends/registry.json), so a tree where any registered version file disagrees with VERSION
# is refused here.
set(purr_frontends_registry_file "${CMAKE_CURRENT_SOURCE_DIR}/frontends/registry.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${purr_frontends_registry_file}")
file(READ "${purr_frontends_registry_file}" purr_frontends_registry)
string(JSON purr_frontend_count LENGTH "${purr_frontends_registry}" frontends)
if(purr_frontend_count GREATER 0)
    math(EXPR purr_frontend_last "${purr_frontend_count} - 1")
    foreach(purr_fe_idx RANGE 0 ${purr_frontend_last})
        string(JSON purr_vf_count ERROR_VARIABLE purr_vf_err LENGTH "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles)
        if(NOT purr_vf_err AND purr_vf_count GREATER 0)
            math(EXPR purr_vf_last "${purr_vf_count} - 1")
            foreach(purr_vf_idx RANGE 0 ${purr_vf_last})
                string(JSON purr_vf_path GET "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles ${purr_vf_idx} path)
                string(JSON purr_vf_fmt GET "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles ${purr_vf_idx} format)
                string(JSON purr_vf_label ERROR_VARIABLE purr_vf_label_err GET "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles ${purr_vf_idx} label)
                if(purr_vf_label_err)
                    set(purr_vf_label "${purr_vf_path}")
                endif()
                set(purr_vf_full "${CMAKE_CURRENT_SOURCE_DIR}/${purr_vf_path}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${purr_vf_full}")
                if(purr_vf_fmt STREQUAL "json-version")
                    file(READ "${purr_vf_full}" purr_vf_content)
                    string(JSON purr_vf_key ERROR_VARIABLE purr_vf_key_err GET "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles ${purr_vf_idx} key)
                    if(purr_vf_key_err)
                        set(purr_vf_key version)
                    endif()
                    string(JSON purr_vf_version GET "${purr_vf_content}" "${purr_vf_key}")
                elseif(purr_vf_fmt STREQUAL "json-dep")
                    string(JSON purr_vf_dep GET "${purr_frontends_registry}" frontends ${purr_fe_idx} versionFiles ${purr_vf_idx} dependency)
                    file(READ "${purr_vf_full}" purr_vf_content)
                    string(JSON purr_vf_version GET "${purr_vf_content}" dependencies "${purr_vf_dep}")
                elseif(purr_vf_fmt STREQUAL "ini-version")
                    file(STRINGS "${purr_vf_full}" purr_vf_version REGEX "^version *=")
                    string(REGEX REPLACE "^version *= *\"([^\"]*)\".*$" "\\1" purr_vf_version "${purr_vf_version}")
                else()
                    message(FATAL_ERROR "frontends/registry.json: unsupported versionFiles format '${purr_vf_fmt}' for ${purr_vf_path}")
                endif()
                if(NOT purr_vf_version STREQUAL PURR_BASE_VERSION)
                    message(FATAL_ERROR "VERSION says ${PURR_BASE_VERSION} and ${purr_vf_path} says "
                                        "${purr_vf_version}: purr and ${purr_vf_label} are one version, so write the same number in both")
                endif()
            endforeach()
        endif()
    endforeach()
endif()
find_package(Git QUIET)
# A development version worked out by an earlier configure is worked out again,
# so a tree follows VERSION and the tags; one given with -DPURR_VERSION stays.
if(DEFINED CACHE{PURR_VERSION} AND "$CACHE{PURR_VERSION}" MATCHES "-dev$")
    unset(PURR_VERSION CACHE)
endif()
if(GIT_FOUND AND NOT DEFINED CACHE{PURR_VERSION})
    execute_process(COMMAND "${GIT_EXECUTABLE}" describe --tags --abbrev=0 --match "purr-v[0-9]*"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE purr_tag
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE purr_tag_result)
    if(purr_tag_result EQUAL 0 AND purr_tag MATCHES "^purr-v([0-9]+\\.[0-9]+\\.[0-9]+)")
        if(CMAKE_MATCH_1 VERSION_GREATER PURR_BASE_VERSION)
            set(PURR_BASE_VERSION "${CMAKE_MATCH_1}")
        endif()
    endif()
endif()
set(PURR_VERSION "${PURR_BASE_VERSION}-dev" CACHE STRING "purr's version")

# purr_add_game runs purrc: this build's, or in web and Android builds a native
# one, since a WebAssembly or Android purrc can't run during the build. Nor can
# a Windows one on another system (the Windows package, built on Linux).
if(PURR_WEB OR PURR_ANDROID OR CMAKE_CROSSCOMPILING)
    include(cmake/HostPurrc.cmake)
else()
    set(PURRC_COMMAND purrc)
    set(PURRC_DEPENDS purrc)
    set(PURRC_PATH "$<TARGET_FILE:purrc>")
endif()

if(PURR_TOOLS_ONLY)
    # Asset baking uses the same CPU pose implementation as a running game.
    # The engine library has no platform/window dependency.
    add_subdirectory(engine)
    add_subdirectory(compiler)
    return()
endif()

# The package (see cmake/package.cmake) is everything installed as the `purr`
# component: purr and purrls, the engine's headers and sources, and the
# prebuilt platform layer.
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/package/VERSION" CONTENT "${PURR_VERSION}\n")
install(FILES "${CMAKE_BINARY_DIR}/package/VERSION" DESTINATION . COMPONENT purr)
# Purr's own license, beside those of what it redistributes (licenses/<name>/).
install(FILES LICENSE DESTINATION licenses/purr COMPONENT purr)
# The packages that come with purr (packages/, a folder each) are sources too,
# beside the engine's in the package: purr compiles one with the games that
# list it by its name, and with no other. They install as they are, but for
# what purr makes in a game's folder (an example's, in a package). OPTIONAL:
# there's no folder until there's a package.
install(DIRECTORY packages/ DESTINATION src/packages COMPONENT purr OPTIONAL
    PATTERN ".purr" EXCLUDE PATTERN "build" EXCLUDE
    # This repo's own: how it builds the packages' tests, and the tests
    PATTERN "CMakeLists.txt" EXCLUDE PATTERN "test" EXCLUDE)

add_subdirectory(engine)

enable_testing()
if(PURR_IOS)
    # A test starts in the simulator, from its own folder (cmake/run_ios.sh, tests/ios/ios_run.c)
    add_executable(purr_ios_run tests/ios/ios_run.c)
    set(CMAKE_CROSSCOMPILING_EMULATOR sh "${CMAKE_CURRENT_SOURCE_DIR}/cmake/run_ios.sh" "${CMAKE_BINARY_DIR}/bin/purr_ios_run")
endif()
add_subdirectory(tests)
add_subdirectory(compiler)

# The relay (relay/), on Node's own test runner, wherever there's Node.
if(PURR_NODE)
    add_test(NAME relay COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/relay/relay.test.mjs"
        "${CMAKE_CURRENT_SOURCE_DIR}/relay/lobbies.test.mjs")
    # The Android wrapper's file transfers, with adb mocked and no device.
    add_test(NAME purr_android_runner COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/cmake/run_android.test.mjs")
    # The C# front end's analyzer that dev.purrnet.cheetah ships is the one its sources build (no .NET needed to check)
    add_test(NAME purr_csharp_analyzer_fresh COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/compiler/csharp/Analyzer/build.mjs" --check)
    # Frontend registry, parity/conformance metadata, and tooling
    add_test(NAME purr_targets_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/targets.mjs" --check)
    add_test(NAME purr_fetch_words_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_words.mjs" --check)
    add_test(NAME purr_frontends_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/frontends.mjs" --check)
    add_test(NAME purr_frontends_conformance_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/conformance.mjs" --check)
    add_test(NAME purr_frontends_tools COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tools/frontends.test.mjs")
    # Each engine's connection to purr/embed.h is the one written from it
    add_test(NAME purr_embed_api COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_api.test.mjs")
    # The web's physics are what Box3D's and Box2D's packages hold
    add_test(NAME purr_web_physics COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tools/web_physics.test.mjs")
    # Each engine's icons are the ones drawn in tools/icons
    add_test(NAME purr_icons_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/icons/render.mjs" --check)
    # The developer pages (docs/README.md): their form, every engine's tab, and each engine's pages written from them
    add_test(NAME purr_docs_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/docs.mjs" --check)
    # ...and their TypeScript examples lowered with no problem; it skips until web/'s packages are built
    add_test(NAME purr_docs_web COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/docs.mjs" --check-web)
    set_tests_properties(purr_docs_web PROPERTIES LABELS "docs;web" SKIP_REGULAR_EXPRESSION "SKIPPED:")
    # What the test harnesses run programs with, and the server every engine's fetch of purr is held to
    add_test(NAME purr_test_program COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_program.test.mjs"
        "${CMAKE_CURRENT_SOURCE_DIR}/unreal/tests/program.test.mjs")
    add_test(NAME purr_fetch_conformance COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_conformance.test.mjs")
    # How a run on real projects is sorted and held to its baseline; the run itself is tests/real_projects/linux.sh
    add_test(NAME purr_real_projects_compare COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tests/real_projects/real_projects.test.mjs")
    add_test(NAME purr_conformance_c05_smoke COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/c05/run_c05.mjs")
endif()

if(PURR_PLATFORM)
    add_subdirectory(platform)
endif()
if(PURR_IOS)
    # Games with a window of their own and the examples aren't iOS's: what's built is what a game inside another
    # program is made of, with the packages whose C such a game compiles, and `purr_cpu_tests` is the tests of it
    # (cmake/cpu_tests.cmake)
    add_subdirectory(packages)
    add_subdirectory(godot/extension)
    include(cmake/cpu_tests.cmake)
    return()
endif()
if(PURR_PLATFORM)
    if(NOT PURR_WEB AND NOT PURR_ANDROID)
        purr_add_game(purr_server_smoke SERVER NAME game SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_build.purr")
        if(PURR_NODE)
            purr_add_game(purr_server_dev SERVER DEV NAME game SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_build.purr")
            add_test(NAME purr_server_console COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_console.mjs"
                "$<TARGET_FILE:purr_server_dev>" "$<TARGET_FILE:purr_server_smoke>")
        endif()
        add_test(NAME purr_server_smoke COMMAND purr_server_smoke --anonymous --udp-only --frames 2 --tick-rate 20)
        if(PURR_NODE)
            add_test(NAME purr_server_local COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_local.mjs"
                "$<TARGET_FILE:purr_server_smoke>")
            purr_add_game(purr_server_pack_client NAME game
                SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_build.purr"
                HOST "${PROJECT_SOURCE_DIR}/platform/tests/server_pack_client.c")
            target_link_libraries(purr_server_pack_client PRIVATE purr_platform)
            add_test(NAME purr_server_pack COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_pack.mjs"
                "$<TARGET_FILE:purr_server_smoke>" "$<TARGET_FILE:purr_server_pack_client>")
            # Limits past server_pack.mjs's own (60 s), which ends as soon as its client has seen what it checks
            set_tests_properties(purr_server_pack PROPERTIES TIMEOUT 75)
            add_test(NAME purr_server_room COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_pack.mjs"
                "$<TARGET_FILE:purr_server_smoke>" "$<TARGET_FILE:purr_server_pack_client>" room)
            set_tests_properties(purr_server_room PROPERTIES TIMEOUT 75)
            # ...and one that asks the program beside it who the player is
            add_test(NAME purr_server_auth COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_auth.mjs"
                "$<TARGET_FILE:purr_server_smoke>" "$<TARGET_FILE:purr_server_pack_client>")
            set_tests_properties(purr_server_auth PROPERTIES TIMEOUT 200)
            # A sharded world on a dedicated server, and a player walking across its border
            purr_add_game(purr_server_shards SERVER NAME game SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players.purr"
                "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players_walk.purr")
            purr_add_game(purr_server_shards_client NAME game
                SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players.purr"
                "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players_walk.purr"
                HOST "${PROJECT_SOURCE_DIR}/platform/tests/server_shards_client.c")
            target_link_libraries(purr_server_shards_client PRIVATE purr_platform)
            add_test(NAME purr_server_shards COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_pack.mjs"
                "$<TARGET_FILE:purr_server_shards>" "$<TARGET_FILE:purr_server_shards_client>" shards)
            add_test(NAME purr_server_shards_room COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_pack.mjs"
                "$<TARGET_FILE:purr_server_shards>" "$<TARGET_FILE:purr_server_shards_client>" shards-room)
            # ...and the same server killed outright, going on from its journal
            # Then verified, sealed as it stops, and taken up by the game's next build (the same layout, another rule)
            purr_add_game(purr_server_shards_next SERVER NAME game SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players.purr"
                "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/shards_players_walk_next.purr")
            add_test(NAME purr_server_shards_journal COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_journal.mjs"
                "$<TARGET_FILE:purr_server_shards>" "$<TARGET_FILE:purr_server_shards_next>")
            # A sharded world whose match uses the store: kept in the journal's folder, there after a stop and a crash
            purr_add_game(purr_server_shards_store SERVER NAME game
                SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/storage_await_shards.purr")
            add_test(NAME purr_server_shards_store COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/platform/tests/server_store.mjs"
                "$<TARGET_FILE:purr_server_shards_store>")
            set_tests_properties(purr_server_shards_store PROPERTIES TIMEOUT 130 RUN_SERIAL TRUE)
            set_tests_properties(purr_server_shards purr_server_shards_room PROPERTIES TIMEOUT 75)
            # Do not overlap disk-synchronous recovery with installers and
            # other server/process tests on shared CI runners.
            # The crash run (until it has kept some of the world), two 60-second recoveries, the short refused and
            # verifying starts, the next build's run, and cleanup.
            set_tests_properties(purr_server_shards_journal PROPERTIES TIMEOUT 200 RUN_SERIAL TRUE)
        endif()
        purr_add_game(purr_server_entry SERVER NAME game SOURCES
            "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_menu.purr"
            "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_entry.c")
        add_test(NAME purr_server_entry COMMAND purr_server_entry --anonymous --udp-only --frames 2 --port 7778)
        purr_add_game(purr_server_visual SERVER NAME game SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/server_visual.purr")
        add_test(NAME purr_server_visual COMMAND purr_server_visual --anonymous --udp-only --frames 2 --port 7779)
        set_tests_properties(purr_server_smoke purr_server_entry purr_server_visual PROPERTIES TIMEOUT 30)
        # A dedicated server runs its match on the platform's pool
        foreach(test purr_server_smoke purr_server_entry purr_server_visual)
            purr_threads_test(${test})
        endforeach()
        if(PURR_NODE)
            purr_threads_test(purr_server_pack purr_server_smoke purr_server_pack_client)
            purr_threads_test(purr_server_room purr_server_smoke purr_server_pack_client)
            purr_threads_test(purr_server_shards purr_server_shards purr_server_shards_client)
            purr_threads_test(purr_server_shards_room purr_server_shards purr_server_shards_client)
            purr_threads_test(purr_server_shards_journal purr_server_shards purr_server_shards_next)
            purr_threads_test(purr_server_shards_store purr_server_shards_store)
        endif()
        target_sources(purrc_e2e_hosting PRIVATE "${PROJECT_SOURCE_DIR}/platform/tests/hosting.c")
        target_link_libraries(purrc_e2e_hosting PRIVATE purr_platform)
    endif()
endif()

add_subdirectory(packages) # The packages that come with purr, and their tests

if(PURR_PLATFORM AND NOT PURR_WEB)
    include(cmake/cpu_tests.cmake) # The ones another CPU runs before a release, as a target of their own
endif()

add_subdirectory(examples/network) # A game on a network of its own, and its test
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT CMAKE_CROSSCOMPILING)
    add_subdirectory(godot/extension) # Godot's extension and addon (godot/addons/purr)
    add_subdirectory(godot/tests) # The addon's tests in a real Godot, where the configure names one (PURR_GODOT)
    add_subdirectory(tests/same_answers) # What simulated code means, held to the language it's written in, for every front end
    add_subdirectory(tests/engine_against_match) # What a scene does in the match, held to the engine it's made in
    add_subdirectory(unreal/native) # What Unreal's plugin (unreal/Purr) loads to run a match, and its test
    if(PURR_PLATFORM)
        # Native embed conformance host for Godot 4 .NET (C#) lowered games (C01-C04, C07-C09, C11)
        add_executable(purr_godot_csharp_embed_host tests/conformance/godot-csharp/embed_host.c)
        target_link_libraries(purr_godot_csharp_embed_host PRIVATE purr_flags purr_platform)
        if(PURR_NODE AND PURR_DOTNET)
            add_test(NAME purr_godot_csharp_conformance
                COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tests/conformance/godot-csharp/run_godot_csharp.mjs"
                    --host "$<TARGET_FILE:purr_godot_csharp_embed_host>"
                    --purr-cs "${CMAKE_BINARY_DIR}/compiler/tests/csharp/purr-cs.dll"
                    --purrc "$<TARGET_FILE:purrc>")
            set_tests_properties(purr_godot_csharp_conformance PROPERTIES
                FIXTURES_REQUIRED purr_csharp
                LABELS "godot;godot-csharp;csharp;conformance"
                TIMEOUT 300
                SKIP_REGULAR_EXPRESSION "SKIPPED:")
        endif()
    endif()
elseif(PURR_ANDROID OR PURR_LINUX_SYSROOT)
    add_subdirectory(godot/extension) # Android's GDExtension (libpurr_godot.android.<abi>.so), and Linux's from another system
endif()
add_subdirectory(unity/tests) # The Unity package's tests: its post-processor outside Unity, and in real editors where the configure names some
# Each external folder builds under external/<its folder's name> in this tree.
foreach(dir IN LISTS PURR_EXTERNAL_DIRS)
    cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE external)
    string(REGEX REPLACE "(.)/+$" "\\1" external "${external}")
    if(NOT EXISTS "${external}/CMakeLists.txt")
        message(FATAL_ERROR "PURR_EXTERNAL_DIRS names ${external}, which has no CMakeLists.txt")
    endif()
    cmake_path(GET external FILENAME name)
    add_subdirectory("${external}" "external/${name}")
endforeach()
