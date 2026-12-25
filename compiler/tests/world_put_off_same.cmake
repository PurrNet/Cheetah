# Runs one game built as it's shipped, where a per-entity system's put-off statements run from a log or in place
# (PUT_OFF), and built with every system's rows in order as a debugger's build has them (IN_ORDER, purrc
# --split-plumbing), and checks that the lines they print that start with WORD (the world's hash and what the
# statements left, tick by tick) are the same, TICKS of them, and that both passed their own tests.
#
# cmake -DPUT_OFF=<program> -DIN_ORDER=<program> -DEMULATOR=<how this platform runs one, parts split by |>
#       -DWORD=<word> -DTICKS=<lines> [-DDIFFERENCE=<what a difference is> -DMEANS=<and where it comes from>]
#       -P world_put_off_same.cmake
#
# DIFFERENCE and MEANS are for another game held against its debugger's build the same way (purrc_guarded_rows_same):
# without them a difference is said as the put-off statements'.

if(NOT DEFINED DIFFERENCE)
    set(DIFFERENCE "the statements put off left another world than the rows in order")
    set(MEANS "A statement run from the log (gather_codegen.inc) got a value the row didn't have where the statement is.")
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")
set(lines "")
foreach(program IN ITEMS "${PUT_OFF}" "${IN_ORDER}")
    execute_process(COMMAND ${emulator} "${program}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${program} failed (${result}):\n${out}\n${err}")
    endif()
    string(REPLACE "\r" "" out "${out}")
    string(REGEX MATCHALL "${WORD} [^\n]*" found "${out}")
    list(LENGTH found count)
    if(NOT count EQUAL ${TICKS})
        message(FATAL_ERROR "${program} printed ${count} `${WORD}` lines, not ${TICKS}:\n${out}")
    endif()
    list(APPEND lines "${found}")
endforeach()
math(EXPR end "${TICKS} - 1")
foreach(i RANGE ${end})
    math(EXPR j "${i} + ${TICKS}")
    list(GET lines ${i} a)
    list(GET lines ${j} b)
    if(NOT a STREQUAL b)
        message(FATAL_ERROR "${DIFFERENCE}:\n  as shipped: ${a}\n  in order:   ${b}\n${MEANS}")
    endif()
endforeach()
message(STATUS "${TICKS} ticks the same")
