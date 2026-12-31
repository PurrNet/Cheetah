# A supervisor builds this from its own approved Unity fixture, before any
# player connects. No game code, library path or schema comes from the relay.
if(PURR_CONSENSUS_RACE AND NOT PURR_WEB AND NOT CMAKE_CROSSCOMPILING)
    add_executable(purr_consensus_verify EXCLUDE_FROM_ALL consensus/verify.c
        "${PURR_CONSENSUS_RACE}/game.c" "${PURR_CONSENSUS_RACE}/game_plumbing.c"
        "${PURR_CONSENSUS_RACE}/game_identity.c" "${PURR_CONSENSUS_RACE}/game_lines.c")
    target_include_directories(purr_consensus_verify PRIVATE "${PURR_CONSENSUS_RACE}")
    target_link_libraries(purr_consensus_verify PRIVATE purr_platform)
    add_executable(purr_consensus_hostcost EXCLUDE_FROM_ALL consensus/hostcost.c
        "${PURR_CONSENSUS_RACE}/game.c" "${PURR_CONSENSUS_RACE}/game_plumbing.c"
        "${PURR_CONSENSUS_RACE}/game_identity.c" "${PURR_CONSENSUS_RACE}/game_lines.c")
    target_include_directories(purr_consensus_hostcost PRIVATE "${PURR_CONSENSUS_RACE}")
    target_link_libraries(purr_consensus_hostcost PRIVATE purr_platform)
    if(WIN32)
        target_link_libraries(purr_consensus_hostcost PRIVATE psapi)
        # The local socket benchmark runs this exact generated game through
        # a real dedicated server. Only the test supervisor loads the DLL.
        add_library(purr_consensus_livehost SHARED EXCLUDE_FROM_ALL consensus/livehost.c
            "${PURR_CONSENSUS_RACE}/game.c" "${PURR_CONSENSUS_RACE}/game_plumbing.c"
            "${PURR_CONSENSUS_RACE}/game_identity.c" "${PURR_CONSENSUS_RACE}/game_lines.c")
        target_include_directories(purr_consensus_livehost PRIVATE "${PURR_CONSENSUS_RACE}")
        target_link_libraries(purr_consensus_livehost PRIVATE purr_platform)
        # Replay with the staged player's table, independently of the linked fixture.
        add_executable(purr_consensus_library_verify EXCLUDE_FROM_ALL consensus/verify.c)
        target_compile_definitions(purr_consensus_library_verify PRIVATE PURR_VERIFY_LIBRARY=1)
        target_link_libraries(purr_consensus_library_verify PRIVATE purr_platform shell32)
    endif()
endif()

# The package's post-processor outside Unity (weaver/): a fixture game is compiled, woven by the package's own files
# (Editor/CodeGen) and run against a stand-in for the running game. It needs .NET 8's SDK or a later one, and
# Mono.Cecil from NuGet the first time: without a dotnet there's no such test. It has nothing of a platform in it, so
# the builds for the browser and for Android don't run it a second time.
find_program(PURR_DOTNET NAMES dotnet)
if(PURR_DOTNET AND NOT PURR_WEB AND NOT PURR_ANDROID)
    add_test(NAME purr_unity_weaver
        COMMAND "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/weaver"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/weaver" -P "${CMAKE_CURRENT_SOURCE_DIR}/weaver_test.cmake")
    set_tests_properties(purr_unity_weaver PROPERTIES TIMEOUT 900)
endif()

# What every launch of an editor goes through (batch.mjs), without an editor (batch_test.mjs): a stand-in program
# is launched as an editor is and writes its -logFile, with the log of the launch before free and with it held open
# by another process, as Unity's licensing client holds the log of the editor that started it.
# Node runs it on the machine that builds, so a build for another system (the browser,
# Android, iOS) has no such test.
if(PURR_NODE AND NOT CMAKE_CROSSCOMPILING)
    add_executable(purr_unity_batch_stand_in batch_stand_in.c)
    target_link_libraries(purr_unity_batch_stand_in PRIVATE purr_flags)
    if(WIN32)
        # The stand-in never makes a console, whoever starts it
        if(NOT MINGW)
            target_link_options(purr_unity_batch_stand_in PRIVATE "LINKER:/subsystem:windows,/entry:mainCRTStartup")
        else()
            target_link_options(purr_unity_batch_stand_in PRIVATE -Wl,--subsystem,windows,-e,mainCRTStartup)
        endif()
    endif()
    add_test(NAME purr_unity_batch
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/batch_test.mjs" "$<TARGET_FILE:purr_unity_batch_stand_in>"
                "${CMAKE_CURRENT_BINARY_DIR}/batch")
    set_tests_properties(purr_unity_batch PROPERTIES TIMEOUT 180)
endif()

# The Unity package's tests, in real editors (run.mjs): the identities project (unity/Identities) is copied to the
# build tree, its game is built with purr inside Unity in batch mode with no graphics, and its EditMode and PlayMode
# tests are run, each launch under a time limit. They need Unity editors, which no machine has unless it was given
# them, and a purr that builds real games, so there is a test only where the configure names both, one for each
# editor (purr_unity_<its version>):
#   cmake --preset sanitize -DPURR_TEST_INSTALLATION=<folder> "-DPURR_UNITY_EDITORS=<Unity executable>[;<another>]"
#         -DPURR_UNITY_PURRNET=<the folder with PurrNet's package.json: in its repository, Assets/PurrNet>
# A configure that names no editor is as it was without this folder.
set(PURR_UNITY_EDITORS "" CACHE STRING "Unity editors, each by its executable, that the Unity package's tests run in (purr_unity_<version>)")
if(NOT PURR_UNITY_EDITORS)
    return()
endif()
if(NOT PURR_TEST_INSTALLATION)
    message(FATAL_ERROR "PURR_UNITY_EDITORS names Unity editors, whose tests build a game with an installed purr: "
                        "name its folder too, -DPURR_TEST_INSTALLATION=<folder> (the one `cmake --install <tree> "
                        "--component purr --prefix <folder>` made, see compiler/cli/CMakeLists.txt)")
endif()
if(NOT PURR_NODE)
    message(FATAL_ERROR "PURR_UNITY_EDITORS names Unity editors, whose tests are run by Node (unity/tests/run.mjs), "
                        "and no node was found: install Node, or name it with -DPURR_NODE=<node>")
endif()
# PurrNet's package, which the simulation's package needs in every project (a player of a match is PurrNet's PlayerID
# in its C#): each test copies it into its project's copy (batch.mjs, withPurrNet)
set(PURR_UNITY_PURRNET "" CACHE PATH "The folder of PurrNet's package (dev.purrnet.purrnet), which the Unity package's tests copy into their projects")
if(NOT EXISTS "${PURR_UNITY_PURRNET}/package.json")
    message(FATAL_ERROR "PURR_UNITY_EDITORS names Unity editors, whose projects need PurrNet's package beside the "
                        "simulation's: name its folder too, -DPURR_UNITY_PURRNET=<the folder with PurrNet's "
                        "package.json: in its repository, Assets/PurrNet> (now: '${PURR_UNITY_PURRNET}')")
endif()

set(names "")
set(player_names "")
foreach(editor IN LISTS PURR_UNITY_EDITORS)
    if(NOT EXISTS "${editor}" OR IS_DIRECTORY "${editor}")
        message(FATAL_ERROR "PURR_UNITY_EDITORS names ${editor}, which is no file: name each editor by its executable "
                            "(Unity.exe on Windows, Unity.app/Contents/MacOS/Unity on macOS, Editor/Unity on Linux)")
    endif()
    # Its version is in its path, as Unity Hub installs it (.../Editor/6000.0.85f2/Editor/Unity.exe)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+[abfp][0-9]+" version "${editor}")
    if(NOT version)
        string(MD5 version "${editor}")
        string(SUBSTRING "${version}" 0 8 version)
    endif()
    set(name purr_unity_${version})
    if(name IN_LIST names)
        message(FATAL_ERROR "PURR_UNITY_EDITORS names ${editor} twice, or two editors of one version (${version})")
    endif()
    list(APPEND names ${name})
    add_test(NAME ${name}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/work" --limit 900)
    # The physics project (unity/Physics), Unity's own Rigidbody and colliders as the simulation's physics, the same
    # way in a work folder of its own (purr_unity_physics_<version>)
    add_test(NAME purr_unity_physics_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Physics"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/physics" --limit 900)
    list(APPEND names purr_unity_physics_${version})
    # The 2D physics project (unity/Physics2D), Unity's own Rigidbody2D and 2D colliders as the simulation's 2D physics,
    # held against Unity's own 2D physics on the same scene (purr_unity_physics2d_<version>)
    add_test(NAME purr_unity_physics2d_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Physics2D"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/physics2d" --limit 900)
    list(APPEND names purr_unity_physics2d_${version})
    # The Input System's actions (unity/InputActions), pressed on a test keyboard and mouse (purr_unity_input_<version>)
    add_test(NAME purr_unity_input_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../InputActions"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/input" --limit 900)
    list(APPEND names purr_unity_input_${version})
    # The NavMeshes baked in the editor (unity/Navigation), asked by simulated code and held against what Unity says of the
    # same ones (purr_unity_navigation_<version>)
    add_test(NAME purr_unity_navigation_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Navigation"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/navigation" --limit 900)
    list(APPEND names purr_unity_navigation_${version})
    # Unity's Tilemaps (unity/Tilemaps), whose tiles simulated code changes, held against what Unity's own do of the same
    # changes (purr_unity_tilemaps_<version>)
    add_test(NAME purr_unity_tilemaps_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Tilemaps"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/tilemaps" --limit 900)
    list(APPEND names purr_unity_tilemaps_${version})
    # A match written in .purr alone (unity/Duel): its components on the scene's objects, its events heard by plain C#
    # and its commands called from it (purr_unity_duel_<version>)
    add_test(NAME purr_unity_duel_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Duel"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/duel" --limit 900)
    list(APPEND names purr_unity_duel_${version})
    # The porter's project (unity/Porter): a MonoBehaviour on a prefab and in a scene made simulated by the package's
    # Make Simulated function, then compiled, built and played, its Inspector values the match's
    # (purr_unity_port_<version>)
    add_test(NAME purr_unity_port_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --editor "${editor}"
                --project "${CMAKE_CURRENT_SOURCE_DIR}/../Porter"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/port" --limit 900)
    list(APPEND names purr_unity_port_${version})
    # Play Mode Scenarios (Multiplayer Play Mode) started while the game's build is owed (purr_unity_scenarios_<version>)
    add_test(NAME purr_unity_scenarios_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/scenarios.mjs" --editor "${editor}"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --work "${CMAKE_CURRENT_BINARY_DIR}/scenarios" --limit 600)
    list(APPEND names purr_unity_scenarios_${version})

    # A player built by that editor from the same project, run, and compared tick by tick with the editor's Play
    # (players.mjs): one test for each kind of player the editor has the module for, named apart from the editor's
    # own (purr_unity_player_<version>_<kind>) and labelled `players`, so a quick run leaves them out
    # (ctest -LE players). Unity 6000's desktop players are Mono's and IL2CPP's, Unity 7000's CoreCLR's. A WebGL
    # player needs the installation's web platform layer, and runs where there is a Chrome or an Edge. (Windows'
    # editors alone, whose modules are found beside them here: a Mac's and Linux's keep theirs elsewhere, and
    # players.mjs builds no other desktop's player yet.)
    if(WIN32)
        get_filename_component(engines "${editor}" DIRECTORY)
        set(engines "${engines}/Data/PlaybackEngines")
        foreach(backend mono il2cpp coreclr)
            if(EXISTS "${engines}/windowsstandalonesupport/Variations/win64_player_nondevelopment_${backend}")
                add_test(NAME purr_unity_player_${version}_${backend}
                    COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/players.mjs" --editor "${editor}"
                            --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/work"
                            --target windows --backend ${backend})
                list(APPEND player_names purr_unity_player_${version}_${backend})
            endif()
        endforeach()
        if(EXISTS "${engines}/WebGLSupport" AND EXISTS "${PURR_TEST_INSTALLATION}/lib/web")
            add_test(NAME purr_unity_player_${version}_webgl
                COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/players.mjs" --editor "${editor}"
                        --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/work"
                        --target webgl --only game,editor,build,run)
            if(PURR_BROWSER)
                set_tests_properties(purr_unity_player_${version}_webgl PROPERTIES ENVIRONMENT "PURR_BROWSER=${PURR_BROWSER}")
            endif()
            list(APPEND player_names purr_unity_player_${version}_webgl)
        endif()
        # An Android player is built and its APK looked into, where the installation has Android's platform layer
        # (purr finds an NDK by ANDROID_NDK_HOME or an Android SDK's, and says so where there is none); an iOS
        # player's Xcode project is written and looked into. Neither is run: a phone, and a Mac, do that.
        if(EXISTS "${engines}/AndroidPlayer" AND EXISTS "${PURR_TEST_INSTALLATION}/lib/android")
            add_test(NAME purr_unity_player_${version}_android
                COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/players.mjs" --editor "${editor}"
                        --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/work"
                        --target android --only game,build)
            list(APPEND player_names purr_unity_player_${version}_android)
        endif()
        if(EXISTS "${engines}/iOSSupport")
            add_test(NAME purr_unity_player_${version}_ios
                COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/players.mjs" --editor "${editor}"
                        --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}" --work "${CMAKE_CURRENT_BINARY_DIR}/work"
                        --target ios --only game,build)
            list(APPEND player_names purr_unity_player_${version}_ios)
        endif()
    endif()
endforeach()
# Each player test launches the editor four times (the game, the editor's record, the build, the build again) and
# an IL2CPP or a WebGL build takes the whole machine for minutes: one at a time, as the editors' own tests
if(player_names)
    set_tests_properties(${player_names} PROPERTIES TIMEOUT 7200 RUN_SERIAL TRUE LABELS "installation;unity;players")
endif()
# Three launches of the editor, the first of which imports the project and has purr compile the engine: each is
# ended at its own limit, so the test's is past their sum. One editor at a time, and not beside the other tests
# that build games, which would only make each other late.
set_tests_properties(${names} PROPERTIES TIMEOUT 3000 RUN_SERIAL TRUE LABELS "installation;unity")

# The adapter to PurrNet's transports has tests of its own in the same editors, where the configure names PurrNet's
# package as well (transports/CMakeLists.txt)
add_subdirectory(transports)
