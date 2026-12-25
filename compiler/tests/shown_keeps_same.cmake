# Runs the game of compiler/csharp/tests/identity-shown-keeps twice: as its C# lowers (SHOWN) and from the same C#
# with every shown line deleted (PLAIN). Its shown lines make the simulation keep what they are handed (a Transform
# for the entities of a class that reads its own nowhere else, a count in a task's frame for each run it sends, and in
# the frame of a coroutine and of a method Invoke calls the entity the made event names, for as long as they wait), so
# the two worlds are not the same world and their hashes say nothing of each other. What a shown line may not do is
# change what the simulation computes: each game prints, after every tick, its entities (how many, and their
# identities) and every field the game's code reads (e2e/shown_keeps_test.c), and the two must print the same.
# And the hashes must differ: with the same hash this fixture would keep nothing, and say nothing
# purrc_shown_lines_same doesn't.
#
# cmake -DSHOWN=<program> -DPLAIN=<program> -DEMULATOR=<how this platform runs one, parts split by |> -P shown_keeps_same.cmake

string(REPLACE "|" ";" emulator "${EMULATOR}")
set(lines "")
set(hashes "")
foreach(program IN ITEMS "${SHOWN}" "${PLAIN}")
    execute_process(COMMAND ${emulator} "${program}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${program} failed (${result}):\n${out}\n${err}")
    endif()
    string(REPLACE "\r" "" out "${out}")
    string(REGEX MATCHALL "shownkeeps [^\n]*" found "${out}")
    string(REGEX MATCHALL "shownhash [^\n]*" hashed "${out}")
    list(LENGTH found count)
    list(LENGTH hashed hashCount)
    if(NOT count EQUAL 120 OR NOT hashCount EQUAL 120)
        message(FATAL_ERROR "${program} printed ${count} ticks and ${hashCount} hashes:\n${out}")
    endif()
    list(APPEND lines "${found}")
    list(APPEND hashes "${hashed}")
endforeach()
set(differ 0)
foreach(i RANGE 119)
    math(EXPR j "${i} + 120")
    list(GET lines ${i} a)
    list(GET lines ${j} b)
    if(NOT a STREQUAL b)
        message(FATAL_ERROR "a shown line changed what the simulation computes:\n  as the C# lowers:              ${a}\n  with its shown lines deleted:  ${b}")
    endif()
    list(GET hashes ${i} a)
    list(GET hashes ${j} b)
    if(NOT a STREQUAL b)
        math(EXPR differ "${differ} + 1")
    endif()
endforeach()
if(differ EQUAL 0)
    message(FATAL_ERROR "the two games' hashes are the same every tick: the fixture's shown lines make the simulation keep nothing, and this test is for the ones that do (a class whose only use of `transform` is a line handed `transform.position`)")
endif()
message(STATUS "120 ticks with the same entities and the same fields; the worlds' hashes differ in ${differ} of them")
