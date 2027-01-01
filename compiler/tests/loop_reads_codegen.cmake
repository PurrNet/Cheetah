# Which loops of e2e/loop_reads.purr read each entry of their list once for all the rows of a task, in its C
#
# cmake -DGAME_C=<game.c> -P loop_reads_codegen.cmake

file(READ "${GAME_C}" text)

function(kept system out)
    set(${out} "" PARENT_SCOPE)
    if(text MATCHES "typedef struct purr_hoist_${system} {([^}]*)}")
        set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    endif()
endfunction()

kept(Cheer cheer)
if(NOT cheer MATCHES "purr_float3 l0_r" OR NOT cheer MATCHES " Score l0_r" OR NOT cheer MATCHES " Runner l0_r")
    message(FATAL_ERROR "Cheer doesn't read where each runner is, its Score and its Runner once: '${cheer}'")
endif()
kept(Find find)
if(NOT find MATCHES " Cart l0_r" OR NOT find MATCHES "purr_float3 l0_r" OR NOT find MATCHES "purr_float3 l1_r")
    message(FATAL_ERROR "Find doesn't go through both of its lists once: '${find}'")
endif()
kept(Trade trade)
if(trade MATCHES " Score l0_r")
    message(FATAL_ERROR "Trade changes the Scores it reads, and reads them once for all its rows: '${trade}'")
endif()
foreach(system CheerPlain FindPlain TradePlain)
    kept(${system} plain)
    if(plain)
        message(FATAL_ERROR "${system} is there to compare with, and keeps what it reads: '${plain}'")
    endif()
endforeach()
message(STATUS "loops over a cached list read each entry once, where nothing changes it")
