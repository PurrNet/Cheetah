# The C of e2e/row_cause.purr: which code has a cause worked out for it. A cause is what the identity of whatever
# code makes is worked out from (a spawned entity's key, a sent event's place in its order): a system's, a
# handler's, a loop's (a place among the code around it) and each row's (two hashes of the row's entity onto its
# loop's). Code that can make nothing has none: no context, no loop's cause, no row's, and its rows' tasks are
# handed none. Code that may make something has it exactly as it had, which the test's pinned hashes hold; this
# holds that the code which makes nothing pays nothing, and that nothing here was left out of what does.
cmake_minimum_required(VERSION 3.25) # Its policies: IN_LIST
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_cause C file")
endif()
file(READ "${GAME_C}" generated)
string(REPLACE "\r" "" generated "${generated}")
# Without the lines that say where in the source each line is from
string(REGEX REPLACE "\n#line [^\n]*" "" generated "${generated}")

# The text of the one function whose head is `PURR_CODE ... <symbol>(...)`, to its closing brace
function(function_body symbol output)
    string(REGEX MATCHALL "\nPURR_CODE [^\n;]*[ *]${symbol}\\([^\n;]*\\)\n" heads "${generated}")
    list(LENGTH heads count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "row_cause: ${count} functions named ${symbol} in the C, where one was to be")
    endif()
    list(GET heads 0 head)
    string(FIND "${generated}" "${head}" begin)
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

# How many times `what` (a regular expression with no ';' in what it matches) is in `body`
function(count_of body what output)
    string(REGEX MATCHALL "${what}" found "${body}")
    list(LENGTH found count)
    set(${output} ${count} PARENT_SCOPE)
endfunction()

set(CONTEXT "purr_causal_context purr_causal = {")
# (A row's context has its loop's cause and the row's entity, whose hashes it puts on at the first identity it gives)
set(ROW "purr_causal_context purr_causal = \\{purr_(query|parallel)_cause, purr_causal_counts, [0-9]+u, 1u, ")
set(LOOP "const uint64_t purr_query_cause = purr_causal_next\\(&purr_causal, ")

# Code that makes nothing: no cause of any kind, by any name. Totals, a function called that makes nothing, a
# component changed, a record of a change to an entity that's there (Tags, Retire) and a roll (Rolls, Jitter)
foreach(symbol IN ITEMS purr_system_Sum purr_system_Tags purr_system_Rolls purr_system_NestedQuiet purr_system_Drift
        purr_system_DriftSome purr_system_Jitter purr_system_Retire purr_system_Count purr_system_Fly purr_handler_Poked
        purr_handler_Hatched purr_function_Twice)
    function_body(${symbol} body)
    foreach(cause IN ITEMS "purr_causal" "purr_row_cause" "purr_query_cause" "purr_causal_entity(" "purr_causal_next(")
        string(FIND "${body}" "${cause}" found)
        if(NOT found EQUAL -1)
            message(FATAL_ERROR "row_cause: ${symbol} makes no identity (it spawns nothing, sends nothing and calls nothing that "
                "does), and a cause is worked out in it all the same: '${cause}'")
        endif()
    endforeach()
endforeach()

# Code that may make something: a context of its own, and where it goes through a query's rows whose step may,
# the loop's cause and each row's. `loops` is how many of its loops' steps may (each loop is written more than
# once, so the C has at least that many of each)
function(makes symbol loops)
    function_body(${symbol} body)
    string(FIND "${body}" "${CONTEXT}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_cause: ${symbol} may make an identity and has no cause of its own: its sends and spawns would take none")
    endif()
    count_of("${body}" "${LOOP}" loop_causes)
    count_of("${body}" "${ROW}" row_causes)
    if(loops EQUAL 0)
        if(NOT loop_causes EQUAL 0 OR NOT row_causes EQUAL 0)
            message(FATAL_ERROR "row_cause: ${symbol} has no loop whose step may make an identity, and has ${loop_causes} loops' "
                "causes and ${row_causes} rows'")
        endif()
    elseif(loop_causes LESS ${loops} OR row_causes LESS ${loops})
        message(FATAL_ERROR "row_cause: ${symbol} has ${loops} loops whose steps may make an identity, and ${loop_causes} loops' "
            "causes and ${row_causes} rows': a step's sends and spawns would take the cause of the code around its loop")
    endif()
endfunction()
makes(purr_function_Prod 0)
makes(purr_function_Lay 0)
makes(purr_system_Setup 0)
makes(purr_system_Sends 1)
makes(purr_system_Spawns 1)
makes(purr_system_Sparks 1)
makes(purr_system_Calls 2)
makes(purr_system_Nested 2)      # The loop inside sends, so the one around it takes causes for its rows too
makes(purr_system_BlockQuiet 1)  # A function's code written into the step: taken to make something, as it may
makes(purr_system_BlockSends 1)
makes(purr_system_BlockLoud 2)   # ...and the written-in function's own loop, whose step sends
makes(purr_system_BlockAround 2) # ...and one whose step is the block alone, which sends
makes(purr_system_AroundEach 1)
makes(purr_system_Call 0)
makes(purr_system_Hatch 0)
makes(purr_system_Nudge 0)
makes(purr_handler_Marked 0)
makes(purr_handler_Echoed 0)

# The rows' tasks of the loops that go at once (purr_rows_<System>_<n>): one that's handed its loop's
# cause works out each row's from it, and one that isn't works out none. Five of the fixture's loops at once have
# a step that may make an identity (Sends', Spawns', Sparks' and Calls' two) and four have none (Sum's two, Tags',
# whose records go at once, and NestedQuiet's outer one).
string(REGEX MATCHALL "\nstatic void purr_rows_[A-Za-z0-9_]+\\(void \\*purr_ctx, uint32_t purr_task\\)\n" tasks "${generated}")
set(with 0)
set(without 0)
foreach(head IN LISTS tasks)
    string(FIND "${generated}" "${head}" begin)
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    string(STRIP "${head}" name)
    string(FIND "${body}" "uint64_t purr_query_cause = purr_cx->purr_query_cause;" handed)
    count_of("${body}" "${ROW}" row_causes)
    string(FIND "${body}" "purr_causal" any)
    if(handed EQUAL -1)
        if(NOT any EQUAL -1 OR NOT row_causes EQUAL 0)
            message(FATAL_ERROR "row_cause: the tasks of a loop that's handed no cause work one out (${name})")
        endif()
        math(EXPR without "${without} + 1")
    else()
        if(row_causes EQUAL 0)
            message(FATAL_ERROR "row_cause: the tasks of a loop are handed its cause and work out no row's from it (${name})")
        endif()
        math(EXPR with "${with} + 1")
    endif()
endforeach()
if(NOT with EQUAL 5 OR NOT without EQUAL 4)
    message(FATAL_ERROR "row_cause: ${with} loops at once are handed a cause and ${without} aren't, where the fixture has 5 whose "
        "step may make an identity and 4 whose step can't")
endif()
