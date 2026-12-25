# The C a function's plain loop over a query it's handed is made into (e2e/row_functions.purr). The form of the
# function that systems which run once a tick call has the loop both ways, as such a system's own is: it asks
# whether threads would come, and is there as written for when they don't. The form a system that runs for each
# entity calls has it as written alone, and each system calls its own. What the tasks need of the function is
# handed them by value: what it was handed, the scene it spawns into, and the cause its loop was given where it
# was called, from which a spawned entity's key is worked out. What the tasks record goes on the queue of the
# World the function was handed, after them, and a spawn's keys to the table before that. A function with no World
# of its own gives its search's block back with no queue. A call for a few rows, which a function may get many
# times a tick, works nothing out and asks nothing. And the loops that stay in order whoever calls ask nothing.
cmake_minimum_required(VERSION 3.25) # Its policies: IN_LIST
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_functions C file")
endif()
file(READ "${GAME_C}" generated)
string(REPLACE "\r" "" generated "${generated}")
# Without the lines that say where in the source each line is from
string(REGEX REPLACE "\n#line [^\n]*" "" generated "${generated}")

function(require body what why)
    string(FIND "${body}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_functions: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse body what why)
    string(FIND "${body}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "row_functions: ${why} (found: ${what})")
    endif()
endfunction()

# `first` comes before `second` in `body`, and both are there
function(ordered body first second why)
    string(FIND "${body}" "${first}" first_at)
    string(FIND "${body}" "${second}" second_at)
    if(first_at EQUAL -1 OR second_at EQUAL -1 OR second_at LESS first_at)
        message(FATAL_ERROR "row_functions: ${why} ('${first}' then '${second}')")
    endif()
endfunction()

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_functions is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

# The forms of one function: `<output>` is the numbers of those whose loop asks whether threads would come, and
# `<output>_order` of those that have it as written alone. `<output>_body` is the text of the last that asks.
function(forms symbol output)
    string(REGEX MATCHALL "\nPURR_CODE [^\n;]*purr_borrow[0-9]+_${symbol}\\([^\n;]*\\)\n" heads "${generated}")
    set(asks "")
    set(order "")
    set(text "")
    foreach(head IN LISTS heads)
        string(REGEX MATCH "purr_borrow([0-9]+)_" number "${head}")
        set(number "${CMAKE_MATCH_1}")
        function_body("${head}" body)
        if(body MATCHES "purr_loop_shared\\(|purr_loop_next\\(")
            list(APPEND asks "${number}")
            set(text "${body}")
        else()
            list(APPEND order "${number}")
        endif()
    endforeach()
    set(${output} "${asks}" PARENT_SCOPE)
    set(${output}_order "${order}" PARENT_SCOPE)
    set(${output}_body "${text}" PARENT_SCOPE)
endfunction()

# The numbers of the forms of `symbol` that `caller` calls
function(called caller symbol output)
    function_body("PURR_CODE void ${caller}(" body)
    string(REGEX MATCHALL "purr_borrow[0-9]+_${symbol}\\(" calls "${body}")
    set(numbers "")
    foreach(call IN LISTS calls)
        string(REGEX MATCH "purr_borrow([0-9]+)_" number "${call}")
        list(APPEND numbers "${CMAKE_MATCH_1}")
    endforeach()
    list(REMOVE_DUPLICATES numbers)
    set(${output} "${numbers}" PARENT_SCOPE)
endfunction()

# A function whose loop goes at once whoever calls it here has `count` forms, one for each query it's handed, and
# each asks, and is there as written for when no thread comes. `body` is the last of them.
macro(at_once name count)
    forms(purr_function_${name} ${name})
    list(LENGTH ${name} asking)
    if(NOT asking EQUAL ${count} OR NOT "${${name}_order}" STREQUAL "")
        message(FATAL_ERROR "row_functions: ${name} is handed ${count} queries, each by a system that runs once a tick, and "
            "has ${asking} forms whose loop asks whether threads would come and these that don't: '${${name}_order}'")
    endif()
    set(body "${${name}_body}")
    asks_late(${name} "${body}")
endmacro()

# How many rows are one run of a loop's, by purrc's reckoning of its step: the fixture's four rows are to be one
# run of every loop here, and its six thousand more than one, or the e2e runs one of a loop's two ways only
function(one_run name rows)
    if(rows LESS 4 OR rows GREATER 5999)
        message(FATAL_ERROR "row_functions: ${name}'s loop takes ${rows} rows for one run: the fixture's four rows are to be one run, and its "
            "six thousand more than one")
    endif()
endfunction()

# A function may be called for a few rows many times a tick, where a system's loop starts once. So the form that
# asks works its runs out and asks about them only where the rows are more than one run: a test of their count is
# all a call for a few rows has before the loop as written. A loop a `break` can end is there twice for it: the
# foreach as written for rows that are one run, with nothing of the search in it, and the search for more.
function(asks_late name body)
    set(sums "purr_per = (uint32_t)(((uint64_t)purr_key_count + 1023u) / 1024u);")
    refuse("${body}" "if (purr_loop_shared(" "${name}'s loop asks whether threads would come on every call, of rows that are one run too")
    if(body MATCHES "purr_loop_next\\(")
        # (The test says the one run is the way to expect: without that word the search's code, written into a
        # caller that calls in a loop, costs every call for a few rows 1.2 to 1.5 ns)
        if(NOT body MATCHES "\n *if \\(__builtin_expect\\(purr_key_count <= ([0-9]+)u, 1\\)\\) { // One run of its rows: the foreach as written\n")
            message(FATAL_ERROR "row_functions: ${name}'s search isn't the foreach as written for rows that are one run, which a call for a few rows "
                "is, or its test doesn't say that the one run is the way to expect")
        endif()
        one_run(${name} "${CMAKE_MATCH_1}")
        set(few "if (__builtin_expect(purr_key_count <= ${CMAKE_MATCH_1}u, 1)) { // One run of its rows: the foreach as written")
        set(more "} else { // More: a search, as a system's is")
        set(plain "for (uint32_t purr_key_at = 0; purr_key_at < purr_key_count; purr_key_at++) {")
        ordered("${body}" "${few}" "${plain}" "${name}'s rows that are one run aren't gone through as the foreach it was")
        ordered("${body}" "${plain}" "${more}" "${name}'s rows that are one run aren't gone through as the foreach it was")
        foreach(searching IN ITEMS "${sums}" "purr_loop_search purr_search = {.memory = &purr_search_memory};" "purr_loop_next(&purr_search, " "purr_loop_window(&purr_search, "
                "purr_loop_sends_begin(" "for (; purr_key_at < purr_key_to; purr_key_at++) {")
            ordered("${body}" "${more}" "${searching}" "${name}'s rows that are one run pay for its search, on every call")
        endforeach()
        # What the search remembers from one tick to the next is a static word of its own, there before it begins
        ordered("${body}" "${more}" "static uint64_t purr_search_memory;" "${name}'s search has no word of its own to remember its runs in")
        ordered("${body}" "static uint64_t purr_search_memory;" "purr_loop_search purr_search = {.memory = &purr_search_memory};"
            "${name}'s search has no word of its own to remember its runs in")
        # ...and the two are one loop: one cause, given before either, and one end
        string(REGEX MATCHALL "purr_query_cause = purr_causal_next\\(" causes "${body}") # (No ';' in what's matched: it's a list)
        list(LENGTH causes count)
        if(count GREATER 1)
            message(FATAL_ERROR "row_functions: ${name}'s loop is given ${count} causes, one for each time it's written: its rows' "
                "sends and spawns would be others in a call with a few rows")
        endif()
        if(count EQUAL 1)
            ordered("${body}" "(void)purr_query_cause;" "${few}" "${name}'s loop isn't given its cause before its rows are counted")
        endif()
    else()
        if(NOT body MATCHES "\n *uint32_t purr_per = ([0-9]+)u, purr_tasks = 1u;\n")
            message(FATAL_ERROR "row_functions: ${name}'s loop doesn't start as one run of its rows, which a call for a few rows is")
        endif()
        one_run(${name} "${CMAKE_MATCH_1}")
        set(more "if (purr_key_count > ${CMAKE_MATCH_1}u) { // More than one run of its rows")
        ordered("${body}" "${more}" "${sums}" "${name}'s loop works its runs out on every call, where rows that are one run need none of it")
        ordered("${body}" "${more}" "purr_tasks = (uint32_t)(((uint64_t)purr_key_count + purr_per - 1u) / purr_per);"
            "${name}'s loop works its runs out on every call, where rows that are one run need none of it")
        ordered("${body}" "${more}" "purr_loop_cost = (uint64_t)purr_key_count * "
            "${name}'s loop works its rows' cost out on every call")
        require("${body}" "if (purr_tasks > 1u && purr_loop_shared(purr_tasks, purr_loop_cost)) {"
            "${name}'s loop asks whether threads would come of rows that are one run")
    endif()
endfunction()

# Total: handed its query by Count, by Through for Count, and by Look, which runs for each of its entities. The
# first two forms' loops ask; Look's is as written alone, and each system calls its own
forms(purr_function_Total Total)
list(LENGTH Total asking)
list(LENGTH Total_order staying)
if(NOT asking EQUAL 2 OR NOT staying EQUAL 1)
    message(FATAL_ERROR "row_functions: Total has ${asking} forms whose loop asks whether threads would come and "
        "${staying} whose doesn't, where Count's and Through's ask and Look's doesn't")
endif()
called(purr_system_Count purr_function_Total by_Count)
called(purr_system_Look purr_function_Total by_Look)
if(NOT by_Count IN_LIST Total)
    message(FATAL_ERROR "row_functions: Count, which runs once a tick, calls the form of Total that stays in order (${by_Count})")
endif()
if(NOT "${by_Look}" STREQUAL "${Total_order}")
    message(FATAL_ERROR "row_functions: Look, which runs for each of its entities on the tick's threads, calls a form of "
        "Total whose loop asks for threads (${by_Look}; the one in order is ${Total_order})")
endif()
# ...and Through hands its query on to a form that asks
string(REGEX MATCHALL "\nPURR_CODE [^\n;]*purr_borrow[0-9]+_purr_function_Through\\([^\n;]*\\)\n" through_heads "${generated}")
list(LENGTH through_heads through_forms)
if(NOT through_forms EQUAL 1)
    message(FATAL_ERROR "row_functions: Through has ${through_forms} forms, where Count alone calls it")
endif()
list(GET through_heads 0 through_head)
function_body("${through_head}" through_body)
string(REGEX MATCH "purr_borrow([0-9]+)_purr_function_Total\\(" handed_on "${through_body}")
if(NOT CMAKE_MATCH_1 IN_LIST Total)
    message(FATAL_ERROR "row_functions: Through, which Count hands its query, hands it on to the form of Total that "
        "stays in order (${CMAKE_MATCH_1})")
endif()
set(body "${Total_body}")
asks_late(Total "${body}")
ordered("${body}" "if (purr_tasks > 1u && purr_loop_shared(purr_tasks, purr_loop_cost)) {" "} else { // In order, as written"
    "Total's loop doesn't ask whether threads would come, or isn't there as written for when they don't")
require("${body}" "_ctx purr_cx = {purr_keys, purr_key_slots, purr_key_count, purr_per, NULL, purr_parts, rows};"
    "Total's tasks aren't handed the World its rows are in")

# Above: what it's handed, by value
at_once(Above 1)
require("${body}" "_ctx purr_cx = {purr_keys, purr_key_slots, purr_key_count, purr_per, NULL, purr_parts, rows, least, tuning};"
    "Above's tasks aren't handed what the function was")
at_once(Ids 1)
require("${body}" "purr_parts, rows, every};" "Ids' tasks aren't handed what the function was")

# Prod sends: the tasks' records go on the queue of the World it was handed, and their cause is the one the loop
# was given before it asked, from the path of the place it was called at
at_once(Prod 1)
require("${body}" "purr_causal_context purr_causal = {purr_cause_path, purr_causal_counts,"
    "Prod's places aren't numbered from the place it was called at")
ordered("${body}" "const uint64_t purr_query_cause = purr_causal_next(&purr_causal, 0u);" "if (purr_tasks > 1u && purr_loop_shared(purr_tasks, purr_loop_cost)) {"
    "Prod's loop isn't given its cause before it asks whether threads would come: its rows' would be others at once")
require("${body}" "purr_sends, purr_w, rows, from, purr_query_cause};"
    "Prod's tasks aren't handed the loop's cause, or what the function was handed")
ordered("${body}" "purr_parallel_for(purr_tasks, " "purr_loop_sends_end(purr_sends, purr_recording(&purr_w->commands));"
    "Prod's tasks' records don't go on its World's queue after them")

# Hatch spawns: the scene it spawns into is the tasks' too, and the keys go to the table before the records
at_once(Hatch 1)
require("${body}" "purr_causal_context purr_causal = {purr_cause_path, purr_causal_counts,"
    "Hatch's places aren't numbered from the place it was called at: two calls would spawn one entity")
ordered("${body}" "const uint64_t purr_query_cause = purr_causal_next(&purr_causal, 0u);" "if (purr_tasks > 1u && purr_loop_shared(purr_tasks, purr_loop_cost)) {"
    "Hatch's loop isn't given its cause before it asks whether threads would come")
require("${body}" "purr_sends, purr_parts, purr_w, purr_scene, rows, kind, purr_query_cause};"
    "Hatch's tasks aren't handed the scene it spawns into, the loop's cause, or what the function was handed")
ordered("${body}" "purr_parallel_for(purr_tasks, " "purr_loop_keys_end(purr_sends, &purr_w->entities);"
    "Hatch's tasks' keys aren't given the table after them")
ordered("${body}" "purr_loop_keys_end(purr_sends, &purr_w->entities);" "purr_loop_sends_end(purr_sends, purr_recording(&purr_w->commands));"
    "Hatch's records reach the queue before their keys reach the table")

# Find: a search, in a function with no World of its own
at_once(Find 2)
refuse("${body}" "purr_world *purr_w" "Find records nothing and has a World of its own all the same: its check is of a function that has none")
require("${body}" "purr_loop_next(&purr_search, purr_key_at, purr_key_count, purr_per, " "Find's loop doesn't ask what's next of it")
require("${body}" "purr_parts, rows, wanted};" "Find's tasks aren't handed what the function was")
require("${body}" "purr_loop_sends_end(purr_sends, NULL);" "Find's search doesn't give its block back")
refuse("${body}" "purr_recording(" "Find has no World of its own, and its search gives its block's records to a queue")

# Claim: a search that sends and spawns on its way. Its windows' records and keys go where a loop's do, and what
# the rows in order record, in either writing of them, is the function's own code's
at_once(Claim 3)
require("${body}" "purr_sends, purr_parts, purr_w, purr_scene, rows, mark, kind, purr_query_cause};"
    "Claim's tasks aren't handed the scene it spawns into, the loop's cause, or what the function was handed")
ordered("${body}" "purr_loop_window(&purr_search, " "purr_loop_keys_end(purr_sends, &purr_w->entities);"
    "Claim's windows' keys aren't given the table after them")
ordered("${body}" "purr_loop_keys_end(purr_sends, &purr_w->entities);" "purr_loop_sends_end(purr_sends, purr_recording(&purr_w->commands));"
    "Claim's records reach the queue before their keys reach the table")
refuse("${body}" "purr_loop_sends_end(purr_sends, NULL);" "Claim's windows record, and what they recorded is given no queue")

# The loops that stay in order whoever calls: nothing is asked
foreach(symbol IN ITEMS purr_function_AddUp purr_function_Among purr_function_FirstAbove purr_method_Scale_Total)
    forms(${symbol} staying)
    list(LENGTH staying_order has)
    if(NOT "${staying}" STREQUAL "" OR has EQUAL 0)
        message(FATAL_ERROR "row_functions: ${symbol}'s loop stays in order whoever calls it, and a form of it asks for "
            "threads (${staying}), or it has no form at all (${has})")
    endif()
endforeach()
