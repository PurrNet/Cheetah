# Box3D's hull, which purr builds as the match will to say which of a scene's has no inside or keeps fewer corners than its
# mesh has (hulls.c): the package's own sources, with the flags it's built with
set(box3d_sources "${PROJECT_SOURCE_DIR}/packages/box3d/box3d/src")
add_library(purr_cli_hull STATIC "${box3d_sources}/hull.c" "${box3d_sources}/core.c" "${box3d_sources}/math_functions.c"
    "${box3d_sources}/distance.c")
target_link_libraries(purr_cli_hull PRIVATE purr_flags)
target_compile_options(purr_cli_hull PRIVATE -w)
if(PURR_SANITIZE)
    target_compile_options(purr_cli_hull PRIVATE -fno-sanitize=nonnull-attribute)
endif()

# purr: the command users run to build and run games. It runs purrc's
# front end in-process and calls clang.
add_executable(purr_cli main.c help.c android.c build.c built_of.c edits.c fetch.c files.c hulls.c libraries.c line.c packages_cmd.c port.c port_web.c register.c
    runtimes.c serve.c server_check.c stage.c sys.c toolchain.c unity_assets.c unity_code.c unity_mapping.c unity_reads.c unity_yaml.c inflate.c unzip.c
    ../unreal/command.c ../unreal/lex.c ../unreal/lower.c ../unreal/names.c ../unreal/parse.c ../unreal/shared.c ../unreal/sums.c
    "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/json.c" "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/packages.c" "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/unity_names.c"
    "${PROJECT_SOURCE_DIR}/engine/src/tweaks.c" # Writes a page's tweaks into their .tweaks files (purr run --web)
    "${PROJECT_SOURCE_DIR}/engine/src/sha256.c" # What a kept generate is made of (build.c), and names in the game's C#
    "${PROJECT_SOURCE_DIR}/platform/src/beside.c" # The check beside a server, started as the server does (server_check.c)
    "${PROJECT_SOURCE_DIR}/platform/src/rtc/crypto.c") # A zip's CRC (unzip.c), and SHA-1 for the checksum of Google's NDK (android.c)
target_include_directories(purr_cli PRIVATE . ../lsp "${PROJECT_SOURCE_DIR}/platform/src/rtc")
target_link_libraries(purr_cli PRIVATE purrc_core purr_cli_hull)
purr_deep_stack(purr_cli)
# The engine library is already the `purr` target; the program is still called purr.
set_target_properties(purr_cli PROPERTIES OUTPUT_NAME purr)
target_compile_definitions(purr_cli PRIVATE "PURR_VERSION=\"${PURR_VERSION}\"")
if(WIN32)
    # Preserve Unicode in argv and Win32 paths before the CLI starts, including its own install folder. MinGW's linker,
    # which links the released purr, takes a manifest as a resource alone
    if(MINGW)
        enable_language(RC)
        target_sources(purr_cli PRIVATE purr.rc)
        set_source_files_properties(purr.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/purr.manifest")
    else()
        target_sources(purr_cli PRIVATE purr.manifest)
    endif()
    target_link_libraries(purr_cli PRIVATE ws2_32) # Web serving
else()
    find_package(Threads REQUIRED)
    target_link_libraries(purr_cli PRIVATE Threads::Threads ${CMAKE_DL_LIBS}) # Reads the terminal while a game runs; loads Unity builds' schemas
endif()
install(TARGETS purr_cli RUNTIME DESTINATION bin COMPONENT purr)
if(PURR_NODE)
    # The Linux build of a runtime a server's check runs on (runtimes.c), from a folder: no network
    add_test(NAME purr_cli_runtimes COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/runtimes_test.mjs" "$<TARGET_FILE:purr_cli>")
    set_tests_properties(purr_cli_runtimes PROPERTIES TIMEOUT 600 LABELS "cli;godot;unity;web")
    # The check beside a server, tried where it's built (server_check.c)
    add_test(NAME purr_cli_server_check COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_check_test.mjs" "$<TARGET_FILE:purr_cli>")
    set_tests_properties(purr_cli_server_check PROPERTIES TIMEOUT 120 LABELS "cli;godot;unity;unreal;web")
endif()

# Which platform libraries are for, what purr.packages and git's lists of
# branches and tags say, without the network, zips, the path of a file that
# isn't there yet, and what purr unity reads of a Unity project and writes
# for it.
add_executable(purr_cli_tests tests/libraries_test.c tests/packages_test.c
    tests/unzip_test.c tests/sys_test.c tests/unity_assets_test.c tests/unity_code_test.c tests/unity_own_physics_test.c
    tests/unity_own_physics2d_test.c tests/unity_hints_test.c tests/unity_meshes_test.c tests/unity_part_hears_test.c tests/unity_hides_test.c
    tests/unity_animators_test.c tests/unity_models_test.c tests/unity_scene_scale_test.c tests/unity_kept_test.c tests/folder_look_test.c
    tests/baked_shapes_test.c tests/unity_moved_test.c tests/unity_navmeshes_test.c tests/unity_plain_test.c tests/unity_tilemaps_test.c tests/unity_animated_test.c
    tests/unity_packaged_test.c
    libraries.c fetch.c hulls.c line.c sys.c unity_assets.c unity_code.c unity_mapping.c unity_reads.c unity_yaml.c inflate.c unzip.c "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/json.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/packages.c" "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/unity_names.c" "${PROJECT_SOURCE_DIR}/tests/test_main.c"
    "${PROJECT_SOURCE_DIR}/platform/src/rtc/crypto.c") # A zip's CRC (unzip.c)
target_include_directories(purr_cli_tests PRIVATE . ../lsp "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/platform/src/rtc")
# A Unity project's Assets, as Unity wrote them, for purr unity --assets
target_compile_definitions(purr_cli_tests PRIVATE "PURR_UNITY_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_project/Assets\""
    "PURR_UNITY_COMPONENTS_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_components/Assets\""
    "PURR_UNITY_IDENTITIES_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_identities\""
    "PURR_UNITY_SAMPLE_PACKAGE=\"${PROJECT_SOURCE_DIR}/unity/Sample/Packages/dev.purrnet.cheetah.generated\""
    "PURR_UNITY_SAMPLE_RECORDS=\"${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package\""
    "PURR_UNITY_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_unsaved_test\""
    "PURR_UNITY_PHYSICS_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_physics/Assets\""
    "PURR_UNITY_OWN_PHYSICS_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_own_physics\""
    "PURR_UNITY_OWN_PHYSICS_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_own_physics_test\""
    "PURR_UNITY_OWN_PHYSICS2D_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_own_physics2d\""
    "PURR_UNITY_OWN_PHYSICS2D_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_own_physics2d_test\""
    "PURR_UNITY_PART_HEARS_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_part_hears_test\""
    "PURR_UNITY_MOVED_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_moved\""
    "PURR_UNITY_SIZES_FIXTURE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_sizes\""
    "PURR_E2E_TESTS=\"${PROJECT_SOURCE_DIR}/compiler/tests/e2e\""
    "PURR_UNITY_MOVED_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_moved_test\""
    "PURR_UNITY_HIDES_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_hides_test\""
    "PURR_UNITY_ANIMATED_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/unity_animated_test\""
    "PURR_BOX3D_PACKAGE=\"${PROJECT_SOURCE_DIR}/packages/box3d\""
    "PURR_BOX2D_PACKAGE=\"${PROJECT_SOURCE_DIR}/packages/box2d\""
    "PURR_UNITY_RULES_PACKAGE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_rules\""
    "PURR_UNITY_RULES_PHYSICS=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_rules_physics\""
    "PURR_UNITY_NAMES=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_names\""
    "PURR_UNITY_SAMPLE_OUTLINE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_sample/outline.json\""
    "PURR_CSHARP_TESTS=\"${PROJECT_SOURCE_DIR}/compiler/csharp/tests\"") # The C# tests' facts and Purr (unity_input.inc)
target_link_libraries(purr_cli_tests PRIVATE purr purrc_core purr_cli_hull)
if(NOT WIN32)
    target_link_libraries(purr_cli_tests PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()
add_test(NAME purr_cli_tests COMMAND purr_cli_tests)

# Repeatable native benchmark for purr unity's asset scan on large projects.
add_executable(purr_cli_unity_assets_bench EXCLUDE_FROM_ALL tests/unity_assets_bench.c
    hulls.c sys.c unity_assets.c unity_mapping.c unity_reads.c unity_yaml.c
    "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/json.c" "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/packages.c")
target_include_directories(purr_cli_unity_assets_bench PRIVATE . ../src ../lsp)
target_compile_definitions(purr_cli_unity_assets_bench PRIVATE "PURR_BOX3D_PACKAGE=\"${PROJECT_SOURCE_DIR}/packages/box3d\"")
target_link_libraries(purr_cli_unity_assets_bench PRIVATE purrc_core purr_cli_hull)
if(WIN32)
    target_link_libraries(purr_cli_unity_assets_bench PRIVATE psapi)
else()
    target_link_libraries(purr_cli_unity_assets_bench PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()

# The command must finish when its game does, with the game's exit code.
# Exercise main's real dispatch with runs supplied by a fixture, so what it
# passes on and returns is checked without building a game.
add_executable(purr_cli_run_exit_tests tests/run_exit_test.c help.c sys.c)
target_include_directories(purr_cli_run_exit_tests PRIVATE . ../src ../lsp)
target_link_libraries(purr_cli_run_exit_tests PRIVATE purrc_core)
if(NOT WIN32)
    target_link_libraries(purr_cli_run_exit_tests PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()
add_test(NAME purr_cli_run_exit COMMAND purr_cli_run_exit_tests)

add_executable(purr_cli_terminal_exit_tests tests/terminal_exit_test.c sys.c)
target_include_directories(purr_cli_terminal_exit_tests PRIVATE . ../src)
target_link_libraries(purr_cli_terminal_exit_tests PRIVATE purrc_core)
if(NOT WIN32)
    target_link_libraries(purr_cli_terminal_exit_tests PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()
add_test(NAME purr_cli_terminal_exit COMMAND purr_cli_terminal_exit_tests)
set_tests_properties(purr_cli_terminal_exit PROPERTIES TIMEOUT 10)

# Apple SDK discovery must follow the selected linker even when a newer
# standalone Command Line Tools package is installed. Stub discovery only.
add_executable(purr_cli_toolchain_tests tests/toolchain_test.c sys.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_cli_toolchain_tests PRIVATE . ../src "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_cli_toolchain_tests PRIVATE purr purrc_core)
if(NOT WIN32)
    target_link_libraries(purr_cli_toolchain_tests PRIVATE Threads::Threads)
endif()
add_test(NAME purr_cli_toolchain COMMAND purr_cli_toolchain_tests)

# A download tool can report success without writing its output. Fetching
# must reject that result before it tries to unpack a nonexistent archive.
add_executable(purr_cli_fetch_tests tests/fetch_download_test.c sys.c ../src/say.c)
target_include_directories(purr_cli_fetch_tests PRIVATE . ../src ../lsp "${PROJECT_SOURCE_DIR}/engine/include")
target_link_libraries(purr_cli_fetch_tests PRIVATE purr_flags)
if(NOT WIN32)
    target_link_libraries(purr_cli_fetch_tests PRIVATE Threads::Threads)
endif()
add_test(NAME purr_cli_fetch COMMAND purr_cli_fetch_tests)

# Help must be available without a project, installation or side effects.
add_test(NAME purr_cli_help
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/help_test.cmake")

# Content an engine's editor authored, as the Purr it stands for
add_test(NAME purr_cli_bake
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DPURRC=$<TARGET_FILE:purrc>"
            "-DCASES=${CMAKE_CURRENT_SOURCE_DIR}/tests/bake" "-DPACKAGES=${PROJECT_SOURCE_DIR}/packages"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bake_test.cmake")

# Games with packages: in folders, and from git through a folder that stands
# in for git hosts.
add_test(NAME purr_cli_packages
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/packages_test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/packages_test.cmake")

# Edits shared with everyone in a match, through every machine's `purr edits`: the match, and what stands in for purr,
# are the bench's
if(PURR_NODE)
    add_executable(purr_cli_edits_bench tests/edits_bench.c built_of.c files.c sys.c)
    target_include_directories(purr_cli_edits_bench PRIVATE . "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_cli_edits_bench PRIVATE purr purrc_core)
    if(NOT WIN32)
        target_link_libraries(purr_cli_edits_bench PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    endif()
    foreach(engine unity godot unreal web)
        add_test(NAME purr_cli_edits_${engine} COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/edits_test.mjs"
            "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_edits_bench>" "${CMAKE_CURRENT_BINARY_DIR}/edits test ${engine}" "${engine}:")
        set_tests_properties(purr_cli_edits_${engine} PROPERTIES TIMEOUT 600 LABELS "cli;${engine}")
    endforeach()
endif()

if(PURR_NODE AND NOT PURR_EMBED_LLVM)
    add_executable(purr_cli_build_compiler tests/build_compiler.c sys.c)
    target_include_directories(purr_cli_build_compiler PRIVATE . ../src "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_cli_build_compiler PRIVATE purr_flags)
    if(WIN32)
        # The fake host must never create a console when the tested CLI has none.
        if(NOT MINGW)
            target_link_options(purr_cli_build_compiler PRIVATE "LINKER:/subsystem:windows,/entry:mainCRTStartup")
        else()
            target_link_options(purr_cli_build_compiler PRIVATE -Wl,--subsystem,windows,-e,mainCRTStartup)
        endif()
    else()
        target_link_libraries(purr_cli_build_compiler PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    endif()
    add_test(NAME purr_cli_build_overlap COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/build_overlap_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/build overlap test"
        "$<TARGET_FILE:purr_cli_unity_schema_library>" "${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package/schema.json")
    add_test(NAME purr_cli_shipped_engine COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/shipped_engine_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/shipped engine test")
    add_test(NAME purr_cli_build_report COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/build_report_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/build report test")
    add_test(NAME purr_cli_generation COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/generation_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/generation test")
    # What purr says with --messages json: every message, a compiler's too, and the end of the command; what it leaves
    # in --staged's folder
    add_test(NAME purr_cli_messages COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/messages_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "$<TARGET_FILE:purr_cli_unity_schema_library>"
        "${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package/schema.json" "${CMAKE_CURRENT_BINARY_DIR}/messages test")
    set_tests_properties(purr_cli_messages PROPERTIES TIMEOUT 180)
    # purr unity's host and games say which purr built them, and its host is built again when the installation changes
    add_test(NAME purr_cli_unity_made_by COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_made_by_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/unity made by test")
    set_tests_properties(purr_cli_unity_made_by PROPERTIES TIMEOUT 180)
    # Every answer purrnet.dev gives a registration, from a server of the test's own on this machine, and where the token
    # purr is given goes (register.c)
    add_test(NAME purr_cli_register COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/register_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/register test")
    set_tests_properties(purr_cli_register PROPERTIES TIMEOUT 600 LABELS "cli;godot;unity;unreal;web")
    # purr unity's schema.json and the player's game's schema name the Unity project's simulated classes: the build's
    # own path, with a library the controlled compiler links in the game's place, which gives a schema as a game's does
    add_library(purr_cli_unity_schema_library SHARED tests/unity_schema_library.c sys.c)
    target_include_directories(purr_cli_unity_schema_library PRIVATE . ../src "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_cli_unity_schema_library PRIVATE purr_flags)
    if(NOT WIN32)
        target_link_libraries(purr_cli_unity_schema_library PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    endif()
    add_test(NAME purr_cli_unity_schema COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_schema_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "$<TARGET_FILE:purr_cli_unity_schema_library>"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_identities/project"
        "${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package/schema.json"
        "${CMAKE_CURRENT_BINARY_DIR}/unity schema test")
    set_tests_properties(purr_cli_unity_schema PROPERTIES TIMEOUT 180)
    # purr unity with nothing changed writes nothing and says so, builds again for each thing a build is made
    # of, leaves which purr built the game beside it and takes away the libraries before the newest
    add_test(NAME purr_cli_unity_once COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_once_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "$<TARGET_FILE:purr_cli_unity_schema_library>"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_identities/project"
        "${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package/schema.json"
        "${CMAKE_CURRENT_BINARY_DIR}/unity once test")
    set_tests_properties(purr_cli_unity_once PROPERTIES TIMEOUT 1800) # 25 to 600 s seen, alone to loaded
    # An editor's build, Unity's, the other engines' and a page's, leaves what its compile read for `purr edits`
    add_test(NAME purr_cli_built_of COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/built_of_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "$<TARGET_FILE:purr_cli_unity_schema_library>"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_identities/project"
        "${PROJECT_SOURCE_DIR}/unity/Sample/Library/Purr/package/schema.json"
        "${CMAKE_CURRENT_BINARY_DIR}/built of test")
    set_tests_properties(purr_cli_built_of PROPERTIES TIMEOUT 300 LABELS "cli;godot;unity;unreal;web")
    # What a project shares in .purr, as each language is told of it, refused in the same words, and copied for a match
    add_test(NAME purr_cli_shared COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/shared_test.mjs"
        "$<TARGET_FILE:purr_cli>" "${CMAKE_CURRENT_BINARY_DIR}/shared test")
    set_tests_properties(purr_cli_shared PROPERTIES TIMEOUT 300)
    # purr unity --android's link line for each of Android's CPUs, with a folder standing for the NDK
    add_test(NAME purr_cli_unity_android COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_android_test.mjs"
        "$<TARGET_FILE:purr_cli>" "$<TARGET_FILE:purr_cli_build_compiler>" "${CMAKE_CURRENT_BINARY_DIR}/unity android test"
        "${PROJECT_SOURCE_DIR}/platform/include/purr/embed.h")
    set_tests_properties(purr_cli_unity_android PROPERTIES TIMEOUT 180)
endif()

# The embed's functions the command keeps in the library it builds for Unity, and those a page calls of the page
# program (build.c; Purr.jslib, purr_web_simulation.gd, @purrnet/cheetah), against what purr/embed.h declares.
add_test(NAME purr_cli_embed_exports
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${PROJECT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/embed_exports_test.cmake")

if(PURR_NODE)
    add_test(NAME purr_unity_entity_wire COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_entity_wire_test.mjs")
    # Assets: the pack purrc writes, and URLs fetched once and kept with their ETag, against a server on this machine
    add_test(NAME purr_cli_assets
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets_test.mjs" --purrc "$<TARGET_FILE:purrc>"
                --work "${CMAKE_CURRENT_BINARY_DIR}/assets_test")
    # A game another program runs, as a development build (Unity's editor) and as a release (a player)
    add_test(NAME purrc_dev_embed COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_embed_test.mjs" "$<TARGET_FILE:purrc>")
    # A state field more in a Unity project's C# leaves the hash its generated C# is written by
    add_test(NAME purrc_csharp_state_types COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/csharp_state_types_test.mjs" "$<TARGET_FILE:purrc>")
    # A world of hundreds of archetypes: no struct with more members than one debug record of a .pdb holds
    add_test(NAME purrc_wide_world COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/wide_world_test.mjs" "$<TARGET_FILE:purrc>")
endif()

# A Unity project's game with the physics packages, as their unity.json bakes it, checked against them.
add_test(NAME purr_cli_unity_physics
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_physics_test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_physics_test.cmake")

# A Unity project with Unity's own Rigidbody and colliders and no purr.packages: Box3D in its build by itself, and the
# bake of its objects and settings compiling with the package as it is
add_test(NAME purr_cli_unity_own_physics
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_own_physics_build"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_own_physics_test.cmake")

# A Unity project with a PurrAnimator: the Animator package in its build by itself, and the bake of the fighter (its
# controller and clips as the editor exported them, its clip's event sent as the game's, root motion, a trigger on a
# bone) compiling with the packages as they are.
add_test(NAME purr_cli_unity_animators
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_animators_build"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_animators_test.cmake")

# ...and with Unity's own Rigidbody2D and 2D colliders: Box2D in its build by itself, and the bake of the 2D fixture
# compiling with the package as it is.
add_test(NAME purr_cli_unity_own_physics2d
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_own_physics2d_build"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_own_physics2d_test.cmake")

# A Unity project whose game is its simulated classes: what the bake writes of them compiles against their Purr.
add_test(NAME purr_cli_unity_identities
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_identities_test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_identities_test.cmake")

# A script saved after Unity's last compile is said, since what plays is that compile's.
add_test(NAME purr_cli_unity_saved_since
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_saved_since_test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_saved_since_test.cmake")

# The same project from its C#: lowered by the real lowering, baked, compiled; and the facts the fixture keeps are what
# the lowering writes. Where there is a dotnet, as purr_csharp_build is, whose build of purr-cs this one's shares its
# intermediate files with: one at a time.
find_program(PURR_DOTNET NAMES dotnet)
if(PURR_DOTNET)
    add_test(NAME purr_cli_unity_csharp
        COMMAND "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_csharp_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_csharp_test.cmake")
    set_tests_properties(purr_cli_unity_csharp PROPERTIES RESOURCE_LOCK purr_csharp_build TIMEOUT 600)
    # ...and a game whose C# sets the match's time scale, with the physics packages (tests/unity_time_scale_test.cmake)
    add_test(NAME purr_cli_unity_time_scale
        COMMAND "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_time_scale_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_time_scale_test.cmake")
    set_tests_properties(purr_cli_unity_time_scale PROPERTIES RESOURCE_LOCK purr_csharp_build TIMEOUT 600)
    # ...and one whose C# sets an object's layer, with no physics and with both (tests/unity_layer_steps_test.cmake)
    add_test(NAME purr_cli_unity_layer_steps
        COMMAND "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_layer_steps_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_layer_steps_test.cmake")
    set_tests_properties(purr_cli_unity_layer_steps PROPERTIES RESOURCE_LOCK purr_csharp_build TIMEOUT 600)
endif()

# The C# purr unity writes of a game's types compiles, with no Unity and no installation of purr
# (tests/unity_data_test.cmake): of a game with each kind of field beside another, and of the navigation package's with links,
# whose lists and values that may not be there are many
if(PURR_DOTNET AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT CMAKE_CROSSCOMPILING)
    set(navigation "${PROJECT_SOURCE_DIR}/packages/navigation")
    purr_add_game(purr_cli_unity_data_shapes EMBED SOURCES tests/unity_data/shapes.purr NAME game HOST tests/unity_data/schema.c)
    purr_add_game(purr_cli_unity_data_links EMBED SOURCES "${navigation}/test/link.purr" "${navigation}/test/levels.purrbake"
        "${navigation}/test/ledge.purrbake" NAME game
        PACKAGES Navigation "${navigation}/navigation.purr" "${navigation}/walker.purr" "${navigation}/avoidance.purr"
        "${navigation}/agent.purr" "${navigation}/follower.purr" "${navigation}/cut.purr" "${navigation}/obstacle.purr"
        "${navigation}/link.purr" Geometry "${PROJECT_SOURCE_DIR}/packages/geometry/geometry.purr"
        HOST tests/unity_data/schema.c)
    add_executable(purr_cli_unity_data_write tests/unity_data/write.c libraries.c fetch.c hulls.c line.c sys.c unity_assets.c unity_code.c
        unity_mapping.c unity_reads.c unity_yaml.c inflate.c unzip.c "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/json.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/packages.c" "${CMAKE_CURRENT_SOURCE_DIR}/../lsp/unity_names.c"
        "${PROJECT_SOURCE_DIR}/platform/src/rtc/crypto.c")
    target_include_directories(purr_cli_unity_data_write PRIVATE . ../lsp "${PROJECT_SOURCE_DIR}/platform/src/rtc")
    target_link_libraries(purr_cli_unity_data_write PRIVATE purr purrc_core purr_cli_hull)
    if(NOT WIN32)
        target_link_libraries(purr_cli_unity_data_write PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    endif()
    foreach(game shapes links)
        add_test(NAME purr_cli_unity_data_${game}
            COMMAND "${CMAKE_COMMAND}" "-DGAME=$<TARGET_FILE:purr_cli_unity_data_${game}>"
                    "-DSOURCES=${CMAKE_CURRENT_BINARY_DIR}/purr/purr_cli_unity_data_${game}.sources" "-DPURRC=$<TARGET_FILE:purrc>"
                    "-DWRITE=$<TARGET_FILE:purr_cli_unity_data_write>" "-DDOTNET=${PURR_DOTNET}"
                    "-DPURR_CS=${PROJECT_BINARY_DIR}/compiler/tests/csharp/purr-cs.dll" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_data_${game}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_data_test.cmake")
        set_tests_properties(purr_cli_unity_data_${game} PROPERTIES FIXTURES_REQUIRED purr_csharp TIMEOUT 600 LABELS "cli;unity")
    endforeach()
endif()

# purr port against a project as Unity's compile leaves it (Library/Bee or Library/MSBuild), with no Unity: the porter
# built from its sources (compiler/csharp/PortTool) where the package ships it, run on this machine's .NET with its SDK's Roslyn
# standing in for Unity's, the project referencing the stand-ins purr_csharp_build makes (its fixture). Nothing of a
# platform's in it, so the browser's and Android's builds don't run it again.
if(PURR_DOTNET AND PURR_NODE AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME purr_cli_port
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/port_test.mjs" "$<TARGET_FILE:purr_cli>" "${PURR_DOTNET}"
                "${PROJECT_SOURCE_DIR}/compiler/csharp" "${PROJECT_BINARY_DIR}/compiler/tests/csharp" "${CMAKE_CURRENT_BINARY_DIR}/port test")
    set_tests_properties(purr_cli_port PROPERTIES FIXTURES_REQUIRED purr_csharp TIMEOUT 300)
endif()

# An Unreal project's simulated C++ made Purr (compiler/unreal), with no Unreal
if(PURR_NODE AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT CMAKE_CROSSCOMPILING)
    set(purr_unreal_installed "")
    if(PURR_TEST_INSTALLATION)
        set(purr_unreal_installed "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}")
    endif()
    add_test(NAME purr_unreal_lower COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../unreal/tests/run.mjs"
        --purr "$<TARGET_FILE:purr_cli>" --purrc "$<TARGET_FILE:purrc>" --installed "${purr_unreal_installed}"
        --work "${CMAKE_CURRENT_BINARY_DIR}/unreal lower")
    set_tests_properties(purr_unreal_lower PROPERTIES TIMEOUT 300 LABELS "unreal;cli")
    if(PURR_TEST_INSTALLATION)
        # Also builds and runs each game with an expected log, serially. Each child still has its 180 s limit.
        set_tests_properties(purr_unreal_lower PROPERTIES TIMEOUT 2700)
    endif()
    # ...and no line of it is lost without a word: purr with its Unreal lowerer broken on purpose, a way at a time
    # (compiler/unreal/lost_lines), says which lines the match would be without. All but that one file is purr's own
    set(broken_lower "${CMAKE_CURRENT_BINARY_DIR}/unreal_lost_lines/lower.c")
    file(GLOB lower_parts CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/compiler/unreal/*.inc" "${PROJECT_SOURCE_DIR}/compiler/unreal/*.h")
    add_custom_command(OUTPUT "${broken_lower}"
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/unreal/lost_lines/run.mjs" --write "${broken_lower}"
        DEPENDS "${PROJECT_SOURCE_DIR}/compiler/unreal/lost_lines/run.mjs" "${PROJECT_SOURCE_DIR}/compiler/unreal/lower.c" "${PROJECT_SOURCE_DIR}/tools/lost_lines.mjs")
    set_source_files_properties("${broken_lower}" PROPERTIES OBJECT_DEPENDS "${lower_parts}")
    add_executable(purr_unreal_lost "${broken_lower}" "$<FILTER:$<TARGET_OBJECTS:purr_cli>,EXCLUDE,unreal/lower[.]c[.]>")
    target_include_directories(purr_unreal_lost PRIVATE "${PROJECT_SOURCE_DIR}/compiler/unreal" "${PROJECT_SOURCE_DIR}/compiler/cli")
    target_link_libraries(purr_unreal_lost PRIVATE $<TARGET_PROPERTY:purr_cli,LINK_LIBRARIES>)
    purr_deep_stack(purr_unreal_lost)
    add_test(NAME purr_unreal_lost_lines COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/unreal/lost_lines/run.mjs"
        --purr "$<TARGET_FILE:purr_unreal_lost>" --purrc "$<TARGET_FILE:purrc>" --work "${CMAKE_CURRENT_BINARY_DIR}/unreal_lost_lines")
    set_tests_properties(purr_unreal_lost_lines PROPERTIES TIMEOUT 300 LABELS "unreal;cli")
    # ...nor a call in it: one that does something, in every place each of Unreal's members takes a value
    add_test(NAME purr_unreal_effects COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/unreal/effects_coverage/run.mjs"
        --purr "$<TARGET_FILE:purr_cli>" --purrc "$<TARGET_FILE:purrc>" --work "${CMAKE_CURRENT_BINARY_DIR}/unreal_effects")
    set_tests_properties(purr_unreal_effects PROPERTIES TIMEOUT 900 LABELS "unreal;cli")
    # The developer pages' C++ examples (docs/README.md), each lowered and compiled with this purrc
    add_test(NAME purr_docs_unreal COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tools/docs.mjs" --check-unreal
        --purr "$<TARGET_FILE:purr_cli>" --purrc "$<TARGET_FILE:purrc>" --out "${CMAKE_CURRENT_BINARY_DIR}/docs unreal")
    set_tests_properties(purr_docs_unreal PROPERTIES TIMEOUT 900 LABELS "docs;unreal;cli")
endif()

# purr run where nobody watches (PURR_HIDDEN): refused before it builds
# anything, unless the run ends by itself.
add_test(NAME purr_cli_hidden
    COMMAND "${CMAKE_COMMAND}" "-DPURR=$<TARGET_FILE:purr_cli>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/hidden_test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/hidden_test.cmake")

# The tests that build real games with purr and run them: the build's caches and modes (cache_test.mjs), a game's
# C++ (cpp_test.cmake), and a Unity iOS player's game as sources, compiled here (unity_ios_test.mjs). They need a purr
# with the engine's files and its games' platform layer beside it, which a build tree's purr hasn't: on Windows games
# build for MinGW, another tree's. Given an installation (`cmake --install <tree> --component purr --prefix <folder>`
# of the trees cmake/package.cmake names, into one folder), they run its purr:
#   cmake --preset sanitize -DPURR_TEST_INSTALLATION=<folder>
set(PURR_TEST_INSTALLATION "" CACHE PATH "An installation of purr, for the tests that build real games with it")
if(PURR_TEST_INSTALLATION AND PURR_NODE)
    set(installed_purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}")
    set(installed_web "")
    set(installed_web_cmake OFF)
    if(EXISTS "${PURR_TEST_INSTALLATION}/lib/web")
        set(installed_web --web)
        set(installed_web_cmake ON)
    endif()
    foreach(part modes at-once cache)
        add_test(NAME purr_cli_cache_${part}
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cache_test.mjs" --purr "${installed_purr}" --part ${part} ${installed_web})
        set_tests_properties(purr_cli_cache_${part} PROPERTIES TIMEOUT 3600 LABELS installation)
    endforeach()
    # An older build's check of who joins, taken away as a server is built there again (server_check.c)
    add_test(NAME purr_cli_server_check_build
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_check_test.mjs" "${installed_purr}" --build)
    set_tests_properties(purr_cli_server_check_build PROPERTIES TIMEOUT 900 LABELS "installation;godot;unity;unreal;web")
    # Games and servers for Linux, from this system
    if(EXISTS "${PURR_TEST_INSTALLATION}/lib/linux")
        add_test(NAME purr_cli_linux
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/linux_test.mjs" --purr "${installed_purr}")
        set_tests_properties(purr_cli_linux PROPERTIES TIMEOUT 1800 LABELS installation)
    endif()
    # A Mac's games for both of its CPUs, where the installation has both (.github/mac-universal.sh)
    if(APPLE)
        execute_process(COMMAND lipo "${PURR_TEST_INSTALLATION}/lib/native/libpurr_platform.a" -verify_arch arm64 x86_64
            RESULT_VARIABLE installed_universal OUTPUT_QUIET ERROR_QUIET)
        if(installed_universal EQUAL 0)
            add_test(NAME purr_cli_mac_universal
                COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/mac_universal_test.mjs" --purr "${installed_purr}")
            set_tests_properties(purr_cli_mac_universal PROPERTIES TIMEOUT 1800 LABELS installation)
        endif()
    endif()
    # The packages that come with purr give the same bits in every mode: a Box3D game's and a Box2D game's debug build
    # and release are one simulation, each replaying the match the other recorded (package_modes_test.mjs)
    add_test(NAME purr_cli_package_modes
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/package_modes_test.mjs" --purr "${installed_purr}")
    set_tests_properties(purr_cli_package_modes PROPERTIES TIMEOUT 1800 LABELS installation)
    # Godot C# lowers its simulated scripts with purr-cs, found beside the purr the addon fetched: the package has it
    add_test(NAME purr_cli_package_purr_cs
        COMMAND "${CMAKE_COMMAND}" "-DPURR_CS=${PURR_TEST_INSTALLATION}/bin/purr-cs.dll"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/package_purr_cs.cmake")
    set_tests_properties(purr_cli_package_purr_cs PROPERTIES TIMEOUT 120 LABELS "installation;godot-csharp")
    add_test(NAME purr_cli_cpp
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${installed_purr}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cpp_test" "-DWEB=${installed_web_cmake}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cpp_test.cmake")
    add_test(NAME purr_cli_unity_ios
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_ios_test.mjs" --purr "${installed_purr}"
                --game "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_ios_game" --work "${CMAKE_CURRENT_BINARY_DIR}/unity_ios_test"
                --clang "${CMAKE_C_COMPILER}")
    # The editor's build of a project with a PurrAnimator on a fresh Library lists the controller where the editor
    # exports from, though the build fails until it's exported (tests/unity_fresh_animators_test.cmake)
    add_test(NAME purr_cli_unity_fresh_animators
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${installed_purr}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_fresh_animators_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_fresh_animators_test.cmake")
    # The .purr components prefabs and scenes hold are in the first build of a project whose generated package is gone or
    # another game's (tests/unity_components_test.cmake)
    add_test(NAME purr_cli_unity_components
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${installed_purr}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_components_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_components_test.cmake")
    # A prefab's body spawned at another scale than its prefab's has its shapes sized by it, where the game's code
    # sets a scale, played (tests/unity_spawn_scale_test.cmake)
    add_test(NAME purr_cli_unity_spawn_scale
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${installed_purr}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_spawn_scale_test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_spawn_scale_test.cmake")
    set_tests_properties(purr_cli_cpp purr_cli_unity_ios purr_cli_unity_fresh_animators purr_cli_unity_components purr_cli_unity_spawn_scale
        PROPERTIES TIMEOUT 1800 LABELS installation)
    # Colliders whose objects a Unity project's C# moves and sizes, under a body and beside one, lowered and played
    # (tests/unity_follows_test.cmake)
    if(PURR_DOTNET)
        add_test(NAME purr_cli_unity_follows
            COMMAND "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DPURR=${installed_purr}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
                    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/unity_follows_played"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity_follows_test.cmake")
        set_tests_properties(purr_cli_unity_follows PROPERTIES RESOURCE_LOCK purr_csharp_build TIMEOUT 1800 LABELS installation)
    endif()
    # The file a Consensus match is watched with is of the simulation every host's build is of, the same for each
    if(installed_web_cmake)
        add_test(NAME purr_cli_replay
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_test.mjs" "${installed_purr}" "${CMAKE_CURRENT_BINARY_DIR}/replay_test")
        set_tests_properties(purr_cli_replay PROPERTIES TIMEOUT 900 LABELS installation)
    endif()
    # A page's game (purr web) with web/'s packages, @purrnet/cheetah and @purrnet/three, in a browser
    # (web/tests/run.mjs): it skips until `npm ci` has run in web/
    if(installed_web_cmake AND PURR_BROWSER)
        add_test(NAME purr_web_packages
            COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/web/tests/run.mjs" --purr "${installed_purr}" --browser "${PURR_BROWSER}")
        set_tests_properties(purr_web_packages PROPERTIES TIMEOUT 600 LABELS "installation;web" SKIP_REGULAR_EXPRESSION "SKIPPED:")
    endif()
endif()

# Packages build clang and lld into purr, so users need no compiler of their
# own (see cmake/LLVM.cmake).
option(PURR_EMBED_LLVM "Build clang and lld into purr, from LLVM's static libraries" OFF)
if(PURR_EMBED_LLVM)
    include("${PROJECT_SOURCE_DIR}/cmake/LLVM.cmake")
    target_link_libraries(purr_cli PRIVATE purr_cc)
    target_compile_definitions(purr_cli PRIVATE PURR_EMBEDDED_CLANG "PURR_LLVM_VERSION=\"${PURR_LLVM_VERSION}\"")
endif()
