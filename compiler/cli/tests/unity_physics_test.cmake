# A Unity project's game with Box3D and Box2D (tests/unity_physics: bodies, shapes by the scale, parts, a joint, a
# mesh), checked by purr schedule --assets against the real packages: their unity.json's rules bake prefabs and scenes
# that compile with the packages as they are, and their Purr for a Unity project compiles with them.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_physics_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_physics/" DESTINATION "${WORK}")
file(WRITE "${WORK}/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.0f1\n")
file(WRITE "${WORK}/Assets/purr.packages" "\"${SOURCE}/packages/box3d\"\n\"${SOURCE}/packages/box2d\"\n")
file(WRITE "${WORK}/Assets/Game.purr" "scene Main { }\n")

execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}):\n${out}${err}")
endif()
foreach(text IN ITEMS "Box3D.StartAtTransform" "Box3D.PartOfTheBodyAbove" "Box2D.PartOfTheBodyAbove")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${text}, and is:\n${out}")
    endif()
endforeach()

# A GameObject is shown where its body is in the tick that moved it: each package's FollowTransform, which copies a
# body's place into its entity's Transform, runs after every system of the package that writes a Body (the one that
# writes where the step left it among them). Its place was a number in the stage once, which went stale as the
# packages' own were numbered again: it then ran before the step, and every Transform was a tick behind.
string(REGEX REPLACE "[][;]" "," plan "${out}")
string(REPLACE "\r\n" "\n" plan "${plan}")
string(REPLACE "\n" ";" plan "${plan}")
foreach(package IN ITEMS Box3D Box2D)
    set(follows -1)
    set(writers "")
    set(system "")
    set(stage -1)
    foreach(line IN LISTS plan)
        if(line MATCHES "^stage +([0-9]+) +([^ ]+)")
            set(stage "${CMAKE_MATCH_1}")
            set(system "${CMAKE_MATCH_2}")
            if(system STREQUAL "${package}.FollowTransform")
                set(follows "${stage}")
            endif()
        elseif(line MATCHES "^ +writes .*${package}\\.Body([^A-Za-z0-9_]|$)" AND system MATCHES "^${package}\\.")
            list(APPEND writers "${system}=${stage}")
        endif()
    endforeach()
    if(follows EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${package}.FollowTransform, and is:\n${out}")
    endif()
    list(LENGTH writers count)
    if(count LESS 3 OR NOT writers MATCHES "${package}\\.Leave=")
        message(FATAL_ERROR "the schedule should say which of ${package}'s systems write its Body, ${package}.Leave "
                            "among them, and this found ${writers} in:\n${out}")
    endif()
    foreach(writer IN LISTS writers)
        string(REGEX MATCH "^(.*)=([0-9]+)$" found "${writer}")
        if(NOT CMAKE_MATCH_2 LESS follows)
            message(FATAL_ERROR "${package}.FollowTransform is at stage ${follows} and ${CMAKE_MATCH_1}, which writes "
                                "${package}.Body, at stage ${CMAKE_MATCH_2}: the Transform would be a tick behind the "
                                "body. Name the system in FollowTransform's After, in the package's unity.json")
        endif()
    endforeach()
endforeach()
# A part turned against its body, and one that's a part of nothing, are said
foreach(text IN ITEMS "warning: Fin is rotated relative to Cart" "warning: Stray's Box3D.Part has no body")
    string(FIND "${err}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "purr should have said '${text}', and said:\n${err}")
    endif()
endforeach()
