# Runs the game of compiler/csharp/tests/identity-coroutines twice: as its C# lowers (SHOWN: the shown lines of
# Flasher.cs, which stand in a coroutine, in a method Invoke calls and in a handler that waits, each a made event sent
# where its task passes the line) and from the same C# with every shown line deleted (PLAIN). Each prints its world's
# hash after each of twelve ticks (e2e/identity_coroutines_test.c).
#
# What holds for a shown line in a task: every value of the simulation is the
# same in both games, which the test's own checks say tick by tick, and the world's hash is the same from the tick
# the Flasher's last task ends in (the seventh). While one of them waits the hash is another: a task's frame is
# hashed, and with a shown line it holds the entity the made event names and a count for each send. A shown line in
# no task changes no hash at all (purrc_shown_lines_same).
#
# cmake -DSHOWN=<program> -DPLAIN=<program> -DEMULATOR=<how this platform runs one, parts split by |> -P identity_coroutines_same.cmake

string(REPLACE "|" ";" emulator "${EMULATOR}")
set(lines "")
foreach(program IN ITEMS "${SHOWN}" "${PLAIN}")
    execute_process(COMMAND ${emulator} "${program}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${program} failed (${result}):\n${out}\n${err}")
    endif()
    string(REPLACE "\r" "" out "${out}")
    string(REGEX MATCHALL "coroutines [0-9]+ hash [0-9a-f]+" found "${out}")
    list(LENGTH found count)
    if(NOT count EQUAL 12)
        message(FATAL_ERROR "${program} printed ${count} ticks:\n${out}")
    endif()
    list(APPEND lines "${found}")
endforeach()
foreach(i RANGE 11)
    math(EXPR j "${i} + 12")
    math(EXPR tick "${i} + 1")
    list(GET lines ${i} a)
    list(GET lines ${j} b)
    if(tick LESS 7 AND a STREQUAL b)
        message(FATAL_ERROR "tick ${tick}: a task with a shown line in it waits, and the hash is the one without the line (${a}): a task's frame holds the made event's entity and counts. If that is no longer so, say it here")
    endif()
    if(NOT tick LESS 7 AND NOT a STREQUAL b)
        message(FATAL_ERROR "a shown line in a task changed the simulation after its task ended:\n  as the C# lowers:              ${a}\n  with its shown lines deleted:  ${b}")
    endif()
endforeach()
message(STATUS "6 ticks with the tasks' frames apart, 6 ticks the same")
