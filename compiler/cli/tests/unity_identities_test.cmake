# A Unity project whose game is its simulated classes (tests/unity_identities/project: their facts, the Purr they lower
# to beside them, a prefab with a field of every shape, a scene with a prefab's instances), checked by purr schedule
# --assets: what the bake writes of the classes on Unity's objects compiles against the Purr the classes lower to,
# each value in its field's type, and an object with a class and no PurrEntity is an entity. Then the project whose
# objects are wrong (tests/unity_identities/faults): the command fails, with what the bake said.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_identities_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_identities/project/" DESTINATION "${WORK}/project")
file(WRITE "${WORK}/project/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")

execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}):\n${out}${err}")
endif()
# The classes' own systems are the game's
foreach(text IN ITEMS "Enemy_Chase" "Turret_Aim")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${text}, and is:\n${out}")
    endif()
endforeach()
# Every object's Transform is offered (no PurrEntity lists one), and an entity keeps its own where the classes' code
# reaches it: the two of the scene that Enemy's Chase moves, of the twelve the two scenes have between them
foreach(text IN ITEMS "which no PurrEntity lists): 2 of 12 kept." "): 2 of 10 kept"
        "Level.Grunt, Level.Enemy: system Game.Enemy_Chase takes Transform" "): none of 2 kept")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should say which entities keep the Transform Unity gives each, with '${text}', and is:\n${out}")
    endif()
endforeach()

file(COPY "${SOURCE}/compiler/cli/tests/unity_identities/faults/" DESTINATION "${WORK}/faults")
file(WRITE "${WORK}/faults/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/faults"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets should have failed over objects that are wrong, and said:\n${out}${err}")
endif()
foreach(text IN ITEMS
        "Assets/Lone.prefab: error: Lone (\"\") has Game.Enemy, which needs Health on the same object"
        "Assets/Twice.prefab: error: Head (\"Body/Head\") has two Health components"
        "Assets/Wrong.prefab: error: Wrong (\"\")'s Game.Spawner.target is set to Door, which has no Game.Enemy")
    string(FIND "${err}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "purr should have said '${text}', and said:\n${err}")
    endif()
endforeach()
