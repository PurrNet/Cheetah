# The Unity package's adapter to PurrNet's transports, in real editors (../transports.mjs): a project made in the
# build tree from the identities project, what project/ adds to it and a copy of PurrNet's package; its game built
# with purr inside Unity; one editor's checks; and a match between two editors, a host and a client, over PurrNet's
# UDP Transport on the loopback address. Every editor runs in batch mode with no graphics under a time limit.
#
# They need what the tests beside them need (Unity editors and a purr that builds real games: PURR_UNITY_EDITORS,
# PURR_TEST_INSTALLATION) and PurrNet's package, which is no part of this repository, so there is a test only where
# the configure names its folder too, one for each editor (purr_transports_unity_<its version>):
#   cmake --preset sanitize -DPURR_TEST_INSTALLATION=<folder> "-DPURR_UNITY_EDITORS=<Unity executable>[;<another>]"
#         -DPURR_UNITY_PURRNET=<the folder with PurrNet's package.json: in its repository, Assets/PurrNet>
# The folder is read and never written.
set(PURR_UNITY_PURRNET "" CACHE PATH "The folder of PurrNet's package (dev.purrnet.purrnet), which the tests of the Unity package's transports copy into their project (purr_transports_unity_<version>)")
if(NOT PURR_UNITY_PURRNET)
    return()
endif()
if(NOT EXISTS "${PURR_UNITY_PURRNET}/package.json")
    message(FATAL_ERROR "PURR_UNITY_PURRNET names ${PURR_UNITY_PURRNET}, which has no package.json: name the folder of "
                        "PurrNet's package (in PurrNet's repository, Assets/PurrNet)")
endif()

set(names "")
set(player_names "")
set(migrate_names "")
foreach(editor IN LISTS PURR_UNITY_EDITORS)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+[abfp][0-9]+" version "${editor}")
    if(NOT version)
        string(MD5 version "${editor}")
        string(SUBSTRING "${version}" 0 8 version)
    endif()
    set(name purr_transports_unity_${version})
    list(APPEND names ${name})
    add_test(NAME ${name}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../transports.mjs" --editor "${editor}"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/work" --limit 1200)
    # A match that changes hands, among three editors: its host leaves, and then stops with no goodbye, the player
    # its Match Transport named takes the match over on the port the host had, and the third follows. Its game is
    # the same with hostMigration = true, which the step builds; labelled `migrate`.
    add_test(NAME purr_transports_migrate_${version}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../transports.mjs" --editor "${editor}"
                --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/work" --limit 1200 --only build,migrate)
    list(APPEND migrate_names purr_transports_migrate_${version})
    # The same match with a built player in it: the editor builds the project's Windows player (managed code
    # stripped at Unity's highest level), two of it play the match, then a player joins an editor's and an editor
    # joins a player's. One test for each kind of player the editor has the module for, as the tests beside these
    # (purr_unity_player_<version>_<kind>), labelled `players` so that a quick run leaves them out. Each builds
    # the game first, so it stands alone.
    if(WIN32)
        get_filename_component(engines "${editor}" DIRECTORY)
        set(engines "${engines}/Data/PlaybackEngines")
        foreach(backend mono il2cpp coreclr)
            if(EXISTS "${engines}/windowsstandalonesupport/Variations/win64_player_nondevelopment_${backend}")
                add_test(NAME purr_transports_player_${version}_${backend}
                    COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../transports.mjs" --editor "${editor}"
                            --purr "${PURR_TEST_INSTALLATION}/bin/purr" --purrnet "${PURR_UNITY_PURRNET}"
                            --work "${CMAKE_CURRENT_BINARY_DIR}/work" --limit 1800
                            --only build,player,players,player-joins,player-hosts --backend ${backend})
                list(APPEND player_names purr_transports_player_${version}_${backend})
            endif()
        endforeach()
    endif()
endforeach()
if(migrate_names)
    set_tests_properties(${migrate_names} PROPERTIES TIMEOUT 7200 RUN_SERIAL TRUE LABELS "installation;unity;transports;migrate")
endif()
if(player_names)
    set_tests_properties(${player_names} PROPERTIES TIMEOUT 7200 RUN_SERIAL TRUE LABELS "installation;unity;transports;players")
endif()
# A dozen launches of the editor, two at a time for a match, the first of which imports PurrNet's package: each is
# ended at its own limit, so the test's is past what they take together. One at a time, as the tests beside them.
set_tests_properties(${names} PROPERTIES TIMEOUT 7200 RUN_SERIAL TRUE LABELS "installation;unity;transports")
