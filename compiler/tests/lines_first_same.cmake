# A front end's own lines, before the line they stand in (compiler/src/lines_first.h): lines_first/in_line.purr has them
# where a front end writes them, and lines_first/before.purr is the same game with each a statement of its own. purrc
# writes the same C for both and the same schedule. Those of lines_first/stay.purr stay in their lines, each of which says why.
#
# cmake -DPURRC=<purrc> -DSOURCES=<compiler/tests/lines_first> -DOUT=<folder> -P lines_first_same.cmake
file(REMOVE_RECURSE "${OUT}")
foreach(which IN ITEMS in_line before stay)
    file(MAKE_DIRECTORY "${OUT}/${which}")
    execute_process(COMMAND "${PURRC}" "${SOURCES}/${which}.purr" -o "${OUT}/${which}" --name game --no-line
        RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0 OR NOT "${out}${err}" STREQUAL "")
        message(FATAL_ERROR "purrc on ${which}.purr (${result}):\n${out}${err}")
    endif()
    file(READ "${OUT}/${which}/game.c" code)
    string(REGEX REPLACE "\"[^\"\n]*/lines_first/[a-z_]+\\.purr\", [0-9]+u" "" code "${code}") # Where each system is written
    string(FIND "${code}" "\n" first) # ...and the source, on the first line (a REPLACE of "^..." takes every line)
    string(SUBSTRING "${code}" ${first} -1 code_${which})
    execute_process(COMMAND "${PURRC}" "${SOURCES}/${which}.purr" --schedule
        RESULT_VARIABLE result OUTPUT_VARIABLE schedule ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "purrc --schedule on ${which}.purr (${result}):\n${err}")
    endif()
    string(REGEX REPLACE "(line |[a-z_]+\\.purr:)[0-9]+" "" schedule "${schedule}")
    string(REGEX REPLACE "^[a-z_]+:" "" schedule_${which} "${schedule}")
endforeach()
if(NOT schedule_in_line STREQUAL schedule_before)
    message(FATAL_ERROR "the schedules differ. in_line.purr:\n${schedule_in_line}\nbefore.purr:\n${schedule_before}")
endif()
if(NOT code_in_line STREQUAL code_before)
    message(FATAL_ERROR "the C differs: compare ${OUT}/in_line/game.c and ${OUT}/before/game.c")
endif()
file(READ "${SOURCES}/stay.purr" written)
string(REGEX MATCHALL "purr_value" written "${written}")
string(REGEX MATCHALL "purr_looped[a-z0-9_]* = " kept "${code_stay}")
list(LENGTH written lines)
list(LENGTH kept stayed)
if(NOT stayed EQUAL lines)
    message(FATAL_ERROR "${stayed} of stay.purr's ${lines} stay in their line: see ${OUT}/stay/game.c")
endif()
