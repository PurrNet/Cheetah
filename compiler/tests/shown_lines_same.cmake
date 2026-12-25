# Runs the game of compiler/csharp/tests/identity-shown twice: as its C# lowers (SHOWN: its shown lines taken out of
# the simulation, a made event sent where one that is shown once is passed) and from the same C# with every shown
# line deleted (PLAIN). Each prints its world's hash and how many entities it has after every tick
# (e2e/shown_lines_test.c), and the two must print the same: a shown line never changes the simulation.
#
# cmake -DSHOWN=<program> -DPLAIN=<program> -DEMULATOR=<how this platform runs one, parts split by |> -P shown_lines_same.cmake

string(REPLACE "|" ";" emulator "${EMULATOR}")
set(lines "")
foreach(program IN ITEMS "${SHOWN}" "${PLAIN}")
    execute_process(COMMAND ${emulator} "${program}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${program} failed (${result}):\n${out}\n${err}")
    endif()
    string(REPLACE "\r" "" out "${out}")
    string(REGEX MATCHALL "shownlines [^\n]*" found "${out}")
    list(LENGTH found count)
    if(NOT count EQUAL 120)
        message(FATAL_ERROR "${program} printed ${count} ticks:\n${out}")
    endif()
    list(APPEND lines "${found}")
endforeach()
foreach(i RANGE 119)
    math(EXPR j "${i} + 120")
    list(GET lines ${i} a)
    list(GET lines ${j} b)
    if(NOT a STREQUAL b)
        message(FATAL_ERROR "a shown line changed the simulation:\n  as the C# lowers:              ${a}\n  with its shown lines deleted:  ${b}")
    endif()
endforeach()
message(STATUS "120 ticks the same")
