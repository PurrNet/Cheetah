# A build that compiles Transform.position as localPosition refuses a world from bytes with a parent link its own
# code never makes (purr_parents_fit), and takes its own: whatever the thread that unpacks ran before. The check
# reads the world's links, a map, and a map is read through the thread's heaps: read through another world's, it
# took a world it had to refuse (a thread that had run nothing, or a world as far on), and read where no map was
# when the thread's last world had no link yet, which stopped the program on the build's own world.
#
#   -DTAKER=<exe> -DDIRECT=<exe> -DCHAIN=<exe> -DOUT=<folder>
# (the three builds of e2e/position_roots_transfer.purr, with e2e/position_roots_transfer_host.c)
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")

# The makers: each writes its world after tick 3 and a delta from tick 2, the tick before its parents are given
foreach(maker TAKER DIRECT CHAIN)
    execute_process(COMMAND "${${maker}}" make 2 3 "${OUT}/${maker}.full" "${OUT}/${maker}.delta"
        OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT said MATCHES "hash ([0-9a-f]+)")
        message(FATAL_ERROR "${maker} could not write its world (${result}):\n${said}")
    endif()
    set(${maker}_HASH "${CMAKE_MATCH_1}")
endforeach()
# The three worlds differ (or the test would show nothing): each build gave another parent
if(TAKER_HASH STREQUAL DIRECT_HASH OR TAKER_HASH STREQUAL CHAIN_HASH OR DIRECT_HASH STREQUAL CHAIN_HASH)
    message(FATAL_ERROR "the builds made the same world: ${TAKER_HASH} ${DIRECT_HASH} ${CHAIN_HASH}")
endif()

set(failed "")
foreach(thread fresh other same)
    foreach(maker TAKER DIRECT CHAIN)
        if(maker MATCHES "^TAKER$") # (not STREQUAL: TAKER is a variable here, and would be read as one)
            set(expect taken "${TAKER_HASH}")
        else()
            set(expect refused)
        endif()
        execute_process(COMMAND "${TAKER}" take ${thread} 2 "${OUT}/${maker}.full" "${OUT}/${maker}.delta" ${expect}
            OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            string(APPEND failed "\n${maker}'s world, on a thread that ran ${thread} (${result}):\n${said}")
        endif()
    endforeach()
endforeach()
if(failed)
    message(FATAL_ERROR "the taker's unpack did not do what it had to:${failed}")
endif()
