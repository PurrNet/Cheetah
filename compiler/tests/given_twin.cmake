# What code is given goes by what the functions it calls mean, and by nothing that only another of the same name needs: a
# game of overloads is, in C and in its schedule, the same game with a name of its own for each. That one is the game's own
# text, where a comment on each such name, Say/*_string*/, says what goes on it. It's what purrc puts on it in C, but for
# one with type parameters, whose name there has its types too: Any/*T*/.
#
# cmake -DPURRC=<purrc> -DSOURCE=<game.purr> -DOUT=<folder> -P given_twin.cmake
file(REMOVE_RECURSE "${OUT}")
file(READ "${SOURCE}" text)
string(REGEX MATCHALL "[A-Za-z]/\\*_?[A-Za-z_0-9]+\\*/" marks "${text}")
list(LENGTH marks count)
if(count LESS 20)
    message(FATAL_ERROR "${SOURCE} says of ${count} names which function they are")
endif()
string(REGEX REPLACE "/\\*(_?[A-Za-z_0-9]+)\\*/" "\\1" unique "${text}")
foreach(which IN ITEMS shared unique)
    file(MAKE_DIRECTORY "${OUT}/${which}")
    set(game "${OUT}/${which}/game.purr")
    if(which STREQUAL "shared")
        file(WRITE "${game}" "${text}")
    else()
        file(WRITE "${game}" "${unique}")
    endif()
    execute_process(COMMAND "${PURRC}" "${game}" -o "${OUT}/${which}" --name game --no-line
        RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0 OR NOT "${out}${err}" STREQUAL "")
        message(FATAL_ERROR "purrc on ${game} (${result}):\n${out}${err}")
    endif()
    file(READ "${OUT}/${which}/game.c" code)
    string(LENGTH "${code}" long)
    if(long LESS 1000)
        message(FATAL_ERROR "purrc wrote no game for ${game}")
    endif()
    string(REGEX REPLACE "\n// [A-Za-z_0-9]+\n" "\n" code "${code}") # Each function's name as it's written
    string(REPLACE "/${which}/game.purr" "/game.purr" code "${code}")
    string(REGEX REPLACE "AnyT_([a-z]+)" "Any_\\1_takes_\\1_bool_given_Unit" code "${code}")
    # A call `at` an entity in a function of its own (given.inc): named after the one it calls, which its body says
    string(REGEX REPLACE "purrAt_([A-Za-z]+)[A-Za-z_0-9]*" "purrAt_\\1" code_${which} "${code}")
    execute_process(COMMAND "${PURRC}" "${game}" --schedule
        RESULT_VARIABLE result OUTPUT_VARIABLE schedule_${which} ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "purrc --schedule on ${game} (${result}):\n${err}")
    endif()
endforeach()
if(NOT schedule_shared STREQUAL schedule_unique)
    message(FATAL_ERROR "the schedules differ. With shared names:\n${schedule_shared}\nwith names of their own:\n${schedule_unique}")
endif()
if(NOT code_shared STREQUAL code_unique)
    message(FATAL_ERROR "the C differs: compare ${OUT}/shared/game.c and ${OUT}/unique/game.c")
endif()
