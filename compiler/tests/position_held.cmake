# A build that compiles Transform.position by who can be under whom holds a world it takes as a delta by what the
# delta changed (purr_parents_fit_from), and that is enough: it refuses each delta whose world the whole check
# refuses, and looks up no link of its own delta but the one the delta made.
#
#   -DABOVE=<exe> -DROOTS=<exe> -DTYPED=<exe> -DMAKER=<exe> -DOUT=<folder>
# (the four builds of e2e/position_held.purr, with e2e/position_held_host.c: ABOVE holds a link by its two ends,
# ROOTS by its child's archetype, TYPED by its two ends for a call through a typed reference alone, MAKER holds
# none and makes what the others must refuse)
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")

# Every world is the one after tick 4, where what the builds do at tick 3 is done, with a delta from tick 2
function(made exe name)
    execute_process(COMMAND "${${exe}}" ${ARGN} "${OUT}/${name}"
        OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT said MATCHES "hash ([0-9a-f]+)")
        message(FATAL_ERROR "${exe} could not write ${name} (${result}):\n${said}")
    endif()
    set(${name}_HASH "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()
made(ABOVE above make 0 2 4)
made(ROOTS roots make 0 2 4)
foreach(mode 0 1 2 3 4 5 6)
    made(MAKER maker${mode} make ${mode} 2 4)
endforeach()
made(MAKER late late 2 4)

# The builds are of one layout and do the same things: their own worlds are one world. Each thing the maker alone
# does gives another (or the test would show nothing)
if(NOT above_HASH STREQUAL roots_HASH OR NOT above_HASH STREQUAL maker0_HASH)
    message(FATAL_ERROR "the builds' own worlds differ: ${above_HASH} ${roots_HASH} ${maker0_HASH}")
endif()
set(worlds maker0 maker1 maker2 maker3 maker4 maker5 maker6 late)
foreach(a IN LISTS worlds)
    foreach(b IN LISTS worlds)
        if(a STRLESS b AND ${a}_HASH STREQUAL ${b}_HASH)
            message(FATAL_ERROR "${a} and ${b} are one world: ${${a}_HASH}")
        endif()
    endforeach()
endforeach()

set(failed "")
foreach(taker ABOVE ROOTS TYPED)
    # Its own world, another build's that is the same, and the maker's with nothing done: taken, and the delta is
    # held by what it changed. It tags a drone under a hull and a hull that carries drones, spawns a crate, lets a
    # drone go and spawns a drone under a hull: one link is looked up, the last's
    foreach(name above roots maker0)
        execute_process(COMMAND "${${taker}}" take 2 "${OUT}/${name}" taken "${above_HASH}"
            OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            string(APPEND failed "\n${taker} taking ${name} (${result}):\n${said}")
        elseif(NOT said MATCHES "held 1 0 1\n")
            string(APPEND failed "\n${taker} taking ${name}: its delta was not held by one link looked up:\n${said}")
        endif()
    endforeach()
    # What the maker alone does: refused whole, as a delta and as a delta from nothing. A delta is refused by what
    # it changed, with no whole check (the count before the last is the whole checks')
    foreach(name maker1 maker2 maker3 maker4 late)
        execute_process(COMMAND "${${taker}}" take 2 "${OUT}/${name}" refused
            OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            string(APPEND failed "\n${taker} taking ${name} (${result}):\n${said}")
        elseif(NOT said MATCHES "held 1 0 [0-9]+\n")
            string(APPEND failed "\n${taker} taking ${name}: its delta was not refused by what it changed:\n${said}")
        endif()
    endforeach()
    # A delta that puts more entities in an archetype a link is held by otherwise than the world has links is
    # held whole, with no link looked up before: the maker's forty racks given a Transform are taken, as no link
    # of that world is one the taker's code never makes, and with a crate put under a hull in the same tick the
    # world is refused
    foreach(name maker6 maker5)
        if(name STREQUAL "maker5")
            set(expected refused)
        else()
            set(expected taken "${maker6_HASH}")
        endif()
        execute_process(COMMAND "${${taker}}" take 2 "${OUT}/${name}" ${expected}
            OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            string(APPEND failed "\n${taker} taking ${name} (${result}):\n${said}")
        elseif(NOT said MATCHES "held 0 1 0\n")
            string(APPEND failed "\n${taker} taking ${name}: its delta was not held whole:\n${said}")
        endif()
    endforeach()
endforeach()
if(failed)
    message(FATAL_ERROR "a taker's unpack did not do what it had to:${failed}")
endif()
