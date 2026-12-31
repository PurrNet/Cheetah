# Which loops of e2e/loop_cells.purr read a grid's cell each time round in their C: those that must, and no other
# (repeats.h, read_before).
#
# cmake -DMERGED_C=<game.c> -DPLAIN_C=<game.c, built with NO_CALL_MERGING> -P loop_cells_codegen.cmake

file(READ "${MERGED_C}" merged)
file(READ "${PLAIN_C}" plain)

# How many of a system's loops have a cell in their condition, in `text`
function(loops_reading text name out)
    string(REGEX REPLACE "\n#line[^\n]*" "" text "${text}")
    string(REGEX MATCH "\nPURR_[^\n;]*purr_system_${name}\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function of the system ${name}")
    endif()
    string(SUBSTRING "${text}" ${at} -1 text)
    string(FIND "${text}" "\n}\n" end)
    string(SUBSTRING "${text}" 0 ${end} text)
    string(REGEX MATCHALL "while \\([^\n]*purr_grid[0-9]+_get(_ro)?\\(" found "${text}")
    list(LENGTH found count)
    set(${out} ${count} PARENT_SCOPE)
endfunction()

# <system> <loops that read theirs each time> <...as it's written>
foreach(line IN ITEMS "Once 0 1" "Other 0 1" "Sides 1 2" "Grown 1 1" "Walked 1 1" "Named 1 1" "Own 1 1" "Called 1 1" "PutIn 1 1"
        "Whole 1 1" "Local 1 2")
    string(REPLACE " " ";" parts "${line}")
    list(GET parts 0 name)
    list(GET parts 1 want)
    list(GET parts 2 want_plain)
    loops_reading("${merged}" ${name} count)
    loops_reading("${plain}" ${name} count_plain)
    if(NOT count EQUAL want OR NOT count_plain EQUAL want_plain)
        message(FATAL_ERROR "${count} of ${name}'s loops read a cell each time round, not ${want} (as it's written ${count_plain}, not ${want_plain})")
    endif()
endforeach()
message(STATUS "11 systems' loops read their cells as often as they must")
