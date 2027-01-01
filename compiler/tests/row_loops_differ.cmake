# A plain loop over a query's rows goes at once only where its steps could be a `parallel` loop's:
# whatever purrc refuses of a `parallel` loop's steps keeps the same loop, written `foreach`, in order. But for three things, which a `parallel` loop is refused
# and a plain one isn't. Changing what's around it in a form its rows' values are put together by after: the two fixtures a `parallel` loop is refused that in,
# parallel_query_outer_local and parallel_query_outer_write, keep a float's total, which is no such form, and so
# stay in order for that. Changing entities (Add, Remove, Destroy, SetParent, Spawn, a command's call, its own and
# a function's), which are records in the tick's queue, and ending early by a `break`: those fixtures are FREED. Every errors/ fixture with a `parallel` loop
# is named here, with what becomes of it when its first `parallel (` is written `foreach (`:
#
#   ORDER     `purrc --schedule` lists the loop as "in order", for the thing named here, and none of the
#             program's as "at once"
#   FREED     the loop goes at once, or is served by an index its guard gives it, and nothing lists it as kept in
#             order for the thing named here, which is what kept it before a plain loop could do it
#   REFUSED   it doesn't compile as a foreach either: no loop may do what it does, or a foreach has no such header
#   UNLISTED  it compiles and isn't a once-a-tick system's loop over a query (a view's, a function's, a grid's or a
#             list's), so no system's loop is listed, and none goes at once that didn't
#
# A fixture this doesn't name fails it. A step rule's fixture belongs in ORDER, with a loop over a query in a
# system that runs once a tick: errors/parallel_query_*.purr are those, one for each thing a step is refused.
# Each is listed with the words its loop must be kept in order by: a fixture's guard can have its loop indexed,
# or its step can do a second thing that keeps it in order, and either would hide that the rule it's here for
# had gone.
#
# Those four words are about the systems' loops, which `--schedule` lists first. A function's own plain loop over
# a query it's handed is listed after them, under a heading of its own, and a fixture that has one says what its line is, with function_loop: a function's loop that goes at
# once, or stops, with nobody having looked fails this too. (A `parallel` loop is refused in a function whatever
# its steps do, so there is no step rule of a function's to hold a plain loop to here: the plain loop's own rules
# for a function are compiler/tests/schedule/row_functions.txt's.)
cmake_minimum_required(VERSION 3.25) # Its policies: IN_LIST
set(ORDER "")
macro(in_order name words)
    list(APPEND ORDER "${name}")
    set(why_${name} "${words}")
endmacro()
set(FREED "")
macro(freed name words)
    list(APPEND FREED "${name}")
    set(why_${name} "${words}")
endmacro()
freed(parallel_query_add "adds, removes, destroys or moves an entity")
freed(parallel_query_break "ends the loop")
freed(parallel_query_destroy "adds, removes, destroys or moves an entity")
freed(parallel_query_function_acts "calls 'Strike', which sends")
freed(parallel_query_function_spawns "calls 'Hatch', which spawns")
freed(parallel_query_parent "adds, removes, destroys or moves an entity")
freed(parallel_query_remove "adds, removes, destroys or moves an entity")
freed(parallel_query_send_command "a command")
freed(parallel_query_spawn "spawns")
in_order(parallel_query_foreach "loops over a query inside")
in_order(parallel_query_function_task_owner "calls 'Douse', which ends an entity's tasks")
in_order(parallel_query_function_tasks "calls 'Soon', which starts 'Later'")
in_order(parallel_query_function_world_set "calls 'Keep', which sets components through its World")
in_order(parallel_query_handed "calls 'Count', which loops over a query passed to it")
in_order(parallel_query_load "loads or unloads a scene")
in_order(parallel_query_mut_argument "changes 'total' through 'Add'")
in_order(parallel_query_nested "holds a parallel loop")
in_order(parallel_query_out_argument "changes 'total' through 'Near'")
in_order(parallel_query_outer_local "totals 'sum', a float, and the order of additions changes a float total")
in_order(parallel_query_outer_row "reads 'o', the row of an outer loop")
in_order(parallel_query_outer_write "totals 'total.sum', a float, and the order of additions changes a float total")
in_order(parallel_query_return "returns from the system")
in_order(parallel_query_send_text "sends 'Said', which holds text or lists")
in_order(parallel_query_snap "snaps")
in_order(parallel_query_store "uses Storage ('List')")
in_order(parallel_query_task "calls 'Later', which starts a task")
in_order(parallel_query_task_for_entity "passes a block to 'Edit'")
in_order(parallel_query_task_owner "counts or ends an entity's tasks")
in_order(parallel_query_task_owner_ends "counts or ends an entity's tasks")
in_order(parallel_query_visibility "uses visibility groups ('Set')")
in_order(parallel_query_world_edit "passes a block to 'Edit'")
in_order(parallel_query_world_set "changes an entity through the World ('Set')")
# (These two are a list's loops around a query's: what keeps the query's loop in order is its own step's log.
# Their rules over a query are parallel_query_foreach's and parallel_query_outer_row's.)
in_order(query_parallel "calls 'Debug.Log'")
in_order(query_row_parallel "calls 'Debug.Log'")
set(REFUSED
    cached_parallel parallel_by_too_big parallel_by_unknown parallel_element_property parallel_in_place
    parallel_list_past_block parallel_not_collection
    parallel_offset_float parallel_past_block parallel_query_by parallel_query_local_read_only
    parallel_query_typed_row parallel_query_write task_owner_function_in_parallel worker_asset_offset
    world_edit_in_parallel)
set(UNLISTED
    fetch_parallel_helper function_acts_in_parallel function_tasks_in_parallel grid_parallel_local io_parallel
    io_parallel_helper nested_parallel_list nested_sort_element out_in_parallel parallel_break parallel_clear parallel_in_function
    parallel_list_add parallel_list_local parallel_list_other_element parallel_list_resize parallel_list_text
    parallel_mut_argument parallel_nested parallel_other_cell parallel_outer_local parallel_query_in_function
    parallel_query_local_handed parallel_query_local_outer parallel_query_local_text parallel_query_send_local
    parallel_return parallel_spawn query_borrow_parallel task_owner_in_parallel world_edit_parallel_step
    world_function_parallel_set world_parallel_set)
set(FUNCTIONS "")
macro(function_loop name words)
    list(APPEND FUNCTIONS "${name}")
    set(function_${name} "${words}")
endmacro()
# The system's loop stays in order for calling it, and each call's rows go at once
function_loop(parallel_query_handed "Count, line 5: at once from ")
function_loop(parallel_query_in_function "Strike, line 7: in order: is served by an index")
function_loop(query_borrow_parallel "Read, line 4: in order: returns from the function")

file(MAKE_DIRECTORY "${OUT}")
file(GLOB_RECURSE sources "${ERRORS}/*.purr")
set(seen "")
set(wrong "")
foreach(source IN LISTS sources)
    file(READ "${source}" text)
    string(REPLACE "\r" "" text "${text}")
    # The first loop, not the word in the `// expect:` line above it
    string(REGEX MATCH "\n[ \t]*parallel \\(" loop "${text}")
    if(loop STREQUAL "")
        continue()
    endif()
    file(RELATIVE_PATH name "${ERRORS}" "${source}")
    string(REGEX REPLACE "\\.purr$" "" name "${name}")
    list(APPEND seen "${name}")
    if(name IN_LIST ORDER)
        set(expected ORDER)
    elseif(name IN_LIST FREED)
        set(expected FREED)
    elseif(name IN_LIST REFUSED)
        set(expected REFUSED)
    elseif(name IN_LIST UNLISTED)
        set(expected UNLISTED)
    else()
        string(APPEND wrong "errors/${name}.purr has a parallel loop row_loops_differ.cmake doesn't name: put it in ORDER, "
            "FREED, REFUSED or UNLISTED there, by what its first loop is as a 'foreach'\n")
        continue()
    endif()

    string(FIND "${text}" "${loop}" at)
    string(LENGTH "${loop}" length)
    math(EXPR after "${at} + ${length}")
    string(SUBSTRING "${text}" 0 ${at} head)
    string(SUBSTRING "${text}" ${after} -1 tail)
    string(REPLACE "parallel (" "foreach (" loop "${loop}")
    string(REPLACE "/" "_" flat "${name}")
    file(WRITE "${OUT}/${flat}.purr" "${head}${loop}${tail}")
    execute_process(
        COMMAND "${PURRC}" "${OUT}/${flat}.purr" --schedule
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    if("${stdout}${stderr}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report for errors/${name}.purr as a foreach:\n${stdout}${stderr}")
    endif()

    string(FIND "${stdout}" "\nPlain loops over a query's rows" listed)
    set(lines "")
    if(NOT listed EQUAL -1)
        string(SUBSTRING "${stdout}" ${listed} -1 lines)
    endif()
    # The functions' loops are listed after the systems', and aren't what ORDER, FREED and UNLISTED are about
    set(theirs "")
    string(FIND "${lines}" "\nPlain loops over a query's rows, in functions handed the query" functions)
    if(NOT functions EQUAL -1)
        string(SUBSTRING "${lines}" ${functions} -1 theirs)
        string(SUBSTRING "${lines}" 0 ${functions} lines)
    endif()
    if(name IN_LIST FUNCTIONS)
        string(FIND "${theirs}" "${function_${name}}" said)
        if(said EQUAL -1)
            string(APPEND wrong "errors/${name}.purr as a 'foreach' doesn't list its function's loop as "
                "row_loops_differ.cmake has it ('${function_${name}}'):${theirs}${stderr}\n")
        endif()
    elseif(NOT theirs STREQUAL "")
        string(APPEND wrong "errors/${name}.purr as a 'foreach' has a function's loop over a query it's handed, which "
            "row_loops_differ.cmake doesn't name: say what its line is there, with function_loop${theirs}\n")
    endif()
    if(NOT result EQUAL 0)
        set(got REFUSED)
    elseif(lines MATCHES ": at once from ")
        set(got "AT ONCE")
    elseif(lines MATCHES ": in order: ")
        set(got ORDER)
    else()
        set(got UNLISTED)
    endif()
    if(expected STREQUAL "FREED")
        string(FIND "${lines}" "${why_${name}}" kept)
        if(got STREQUAL "ORDER" AND NOT lines MATCHES ": in order: is served by an index")
            set(kept 0)
        endif()
        if(NOT kept EQUAL -1 OR NOT (got STREQUAL "AT ONCE" OR got STREQUAL "ORDER"))
            string(APPEND wrong "errors/${name}.purr as a 'foreach' is ${got}, where a plain loop may do what its 'parallel' "
                "loop is refused (${why_${name}}): it goes at once, or by an index its guard gives it${lines}${stderr}\n")
        endif()
    elseif(got STREQUAL "AT ONCE")
        string(APPEND wrong "errors/${name}.purr's loop is refused as a 'parallel', and goes at once as a 'foreach': a plain "
            "loop's rule (check.c, rows_expr and rows_stmt) lets through what a parallel loop's steps are refused${lines}\n")
    elseif(NOT got STREQUAL expected)
        string(APPEND wrong "errors/${name}.purr as a 'foreach' is ${got}, and row_loops_differ.cmake has it in ${expected}: "
            "move it there if that's what it should be\n${lines}${stderr}\n")
    elseif(got STREQUAL "ORDER")
        string(FIND "${lines}" ": in order: ${why_${name}}" kept)
        if(kept EQUAL -1)
            string(APPEND wrong "errors/${name}.purr as a 'foreach' stays in order, but not for what its 'parallel' loop is "
                "refused for (${why_${name}}): if a plain loop's rule (check.c, rows_expr and rows_stmt) no longer "
                "keeps that in order, something else about this fixture is all that does${lines}\n")
        endif()
    endif()
endforeach()

foreach(name IN LISTS ORDER FREED REFUSED UNLISTED FUNCTIONS)
    if(NOT name IN_LIST seen)
        string(APPEND wrong "row_loops_differ.cmake names errors/${name}.purr, which has no parallel loop: take it out of its list\n")
    endif()
endforeach()
if(NOT wrong STREQUAL "")
    message(FATAL_ERROR "${wrong}")
endif()
