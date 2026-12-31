# What a scene does in the engine it's made in, and what it does in the match (run.mjs): the same scenes and scripts played
# by both, held to each other tick by tick, and cases/<engine>/known.txt the list of what differs. One test an engine,
# where the configure names one, with an installed purr (PURR_TEST_INSTALLATION). Labelled conformance, as the tests that
# hold front ends to something are: Validate's machine for those has Godot, so it plays Godot's. Unity's and Unreal's want
# a machine with that engine.
if(NOT PURR_NODE OR PURR_WEB OR PURR_ANDROID OR CMAKE_CROSSCOMPILING)
    return()
endif()
add_test(NAME purr_engine_against_match_judge COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/judge.test.mjs")
if(NOT PURR_TEST_INSTALLATION)
    return()
endif()

function(purr_engine_against_match engine)
    add_test(NAME purr_engine_against_match_${engine}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --engine ${engine}
            --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            --work "${CMAKE_CURRENT_BINARY_DIR}/${engine}" ${ARGN})
    set_tests_properties(purr_engine_against_match_${engine} PROPERTIES TIMEOUT 900 LABELS conformance)
endfunction()

if(PURR_GODOT) # Its addon is the purr_godot_addon target's
    purr_engine_against_match(godot --godot "${PURR_GODOT}" --addon "${CMAKE_BINARY_DIR}/godot/addons/purr")
endif()
if(PURR_UNITY_EDITORS) # The first of them: known.txt is one version's list
    list(GET PURR_UNITY_EDITORS 0 editor)
    purr_engine_against_match(unity --unity "${editor}")
    set_tests_properties(purr_engine_against_match_unity PROPERTIES TIMEOUT 3600)
endif()
if(PURR_UNREAL) # Its plugin loads the purr_unreal target's library
    purr_engine_against_match(unreal --unreal "${PURR_UNREAL}" --library "$<TARGET_FILE:purr_unreal>")
    set_tests_properties(purr_engine_against_match_unreal PROPERTIES TIMEOUT 5400 RUN_SERIAL TRUE)
endif()
