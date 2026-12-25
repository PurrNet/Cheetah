# The C a plain loop over a query's rows is made into when its steps change entities or a `break` can end it
# (e2e/row_changes.purr). A loop that spawns has each task keep its keys, which the loop's thread gives the table
# after the tasks, before their records reach the queue. A loop that breaks is a search: it asks the runtime what's
# next each time round, and goes through rows as written to where it's told, or hands a window of its runs out as
# tasks, making what tasks need only then; a task says so when it ends the loop, and leaves within sixteen rows
# when a run before it has; and only the runs up to the first that ended it are put together. A loop that only
# changes entities makes nothing a loop that sends doesn't.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_changes C file")
endif()
file(READ "${GAME_C}" generated)
include("${CMAKE_CURRENT_LIST_DIR}/calls_as_written.cmake")
calls_as_written(generated)

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_changes is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

function(require body what why)
    string(FIND "${body}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_changes: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse body what why)
    string(FIND "${body}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "row_changes: ${why} (found: ${what})")
    endif()
endfunction()

# `first` comes before `second` in `body`, and both are there
function(ordered body first second why)
    string(FIND "${body}" "${first}" first_at)
    string(FIND "${body}" "${second}" second_at)
    if(first_at EQUAL -1 OR second_at EQUAL -1 OR second_at LESS first_at)
        message(FATAL_ERROR "row_changes: ${why} ('${first}' then '${second}')")
    endif()
endfunction()

# A system's loop with no `break`, in three: before it asks, its rows at once, and the loop as written. And its
# task's function.
macro(loop_parts system)
    function_body("PURR_CODE void purr_system_${system}(" body)
    string(FIND "${body}" "if (purr_loop_shared(purr_tasks, purr_loop_cost)) {" asked_at)
    string(FIND "${body}" "} else { // In order, as written" plain_at)
    if(asked_at EQUAL -1 OR plain_at LESS asked_at)
        message(FATAL_ERROR "row_changes: ${system}'s loop doesn't ask whether threads would come, or isn't there as written for when they don't")
    endif()
    string(SUBSTRING "${body}" 0 ${asked_at} before)
    math(EXPR shared_length "${plain_at} - ${asked_at}")
    string(SUBSTRING "${body}" ${asked_at} ${shared_length} shared)
    string(SUBSTRING "${body}" ${plain_at} -1 plain)
    if(NOT shared MATCHES "purr_parallel_for\\(purr_tasks, (purr_rows_[A-Za-z0-9_]+), ")
        message(FATAL_ERROR "row_changes: ${system}'s loop shares no task out")
    endif()
    function_body("static void ${CMAKE_MATCH_1}(void *purr_ctx, uint32_t purr_task)\n{" task)
    refuse("${before}" "purr_alloc" "${system} makes room for its tasks before it's told threads would come")
    refuse("${before}" "purr_loop_sends_begin" "${system} makes its tasks' queues before it's told threads would come")
endmacro()

# A system's loop with a `break`, in three: before it asks what's next (`before`), a window of its runs at once
# (`shared`), and its rows as written (`plain`). And its task's function.
macro(break_parts system)
    function_body("PURR_CODE void purr_system_${system}(" body)
    string(FIND "${body}" "const uint32_t purr_runs = purr_tasks > 1u ? purr_loop_next(&purr_search, purr_key_at, purr_key_count, purr_per, " asked_at)
    string(FIND "${body}" "if (purr_runs) { // No row before these ended it" window_at)
    string(FIND "${body}" "for (; purr_key_at < purr_key_to; purr_key_at++) {" plain_at)
    if(asked_at EQUAL -1 OR window_at LESS asked_at OR plain_at LESS window_at)
        message(FATAL_ERROR "row_changes: ${system}'s loop doesn't ask what's next of it (and nothing, of one run), then have a "
            "window of its runs at once, then its rows as written to where it was told")
    endif()
    string(SUBSTRING "${body}" 0 ${asked_at} before)
    math(EXPR shared_length "${plain_at} - ${window_at}")
    string(SUBSTRING "${body}" ${window_at} ${shared_length} shared)
    string(SUBSTRING "${body}" ${plain_at} -1 plain)
    if(NOT shared MATCHES "const bool purr_ended = purr_loop_window\\(&purr_search, purr_sends, purr_runs, (purr_rows_[A-Za-z0-9_]+), ")
        message(FATAL_ERROR "row_changes: ${system}'s loop hands no window of its runs out")
    endif()
    function_body("static void ${CMAKE_MATCH_1}(void *purr_ctx, uint32_t purr_task)\n{" task)
    # The search is the loop's own, begun before its first row, and it's asked each time round
    ordered("${before}" "purr_loop_search purr_search = {.memory = &purr_search_memory};" "for (;;) {" "${system}'s search isn't begun before its rows")
    # ...with a word of the program's own for what its runs remember (purr/jobs.h): static, so in no world
    ordered("${before}" "static uint64_t purr_search_memory;" "purr_loop_search purr_search = {.memory = &purr_search_memory};"
            "${system}'s search has no word of its own to remember its runs in")
    refuse("${body}" "purr_loop_shared" "${system}'s loop asks once whether threads would come, where its search says what's next")
    refuse("${body}" "purr_parallel_for" "${system}'s loop shares tasks out past its search")
    # The rows as written: the foreach's own, which make nothing for tasks and ask nothing of them, on to where the
    # search says; then round again, unless those were the last
    refuse("${before}" "purr_alloc" "${system} makes room for its tasks before it's given a window")
    refuse("${before}" "purr_loop_sends_begin" "${system} makes its tasks' queues before it's given a window")
    foreach(made purr_alloc purr_loop_sends_begin purr_loop_broke purr_loop_skips purr_loop_window)
        refuse("${plain}" "${made}" "${system}'s rows as written aren't the foreach's own")
    endforeach()
    require("${body}" "const uint32_t purr_key_to = purr_key_stop;" "${system}'s rows as written don't stop where its search says")
    if(NOT plain MATCHES "\n(#line [^\n]*\n)? *if \\(purr_key_at >= purr_key_count\\) break;\n(#line [^\n]*\n)? *}\n(#line [^\n]*\n)? *purr_query_end[0-9]*:;")
        message(FATAL_ERROR "row_changes: ${system}'s rows as written don't go round again for what's next, or its `break` doesn't leave past that")
    endif()
    # The window: a block for as many tasks as it has runs, which start at its first row and end at its last
    require("${shared}" "purr_loop_sends *const purr_sends = purr_loop_sends_begin(purr_runs);"
        "${system}'s window has nowhere for its tasks to say which of them ended the loop")
    require("${shared}" "_ctx purr_cx = {purr_keys, purr_key_slots, purr_key_to, purr_per, purr_key_at, purr_sends"
        "${system}'s window's tasks aren't told where it starts and ends")
    require("${task}" "const uint32_t purr_key_first = purr_cx->purr_from + purr_task * purr_cx->purr_per;"
        "${system}'s tasks don't count their runs from their window's first row")
    # A task under way when a run before it ends the loop stops within sixteen rows, not at its run's end: the
    # loop's thread waits for the tasks under way. (One not yet started never is: the runtime's, purr_loop_window.)
    require("${task}" "if ((purr_key_at & 15u) == 0u && purr_loop_skips(purr_cx->purr_sends, purr_task)) goto purr_query_end"
        "${system}'s tasks go on to the end of their run after a run before theirs ended the loop")
    # A task leaves its rows early by that question or by the step's `break`, which says first that it ended the
    # loop: with those two taken out of its text, nothing goes to the rows' end
    string(REGEX REPLACE "purr_loop_broke\\(purr_cx->purr_sends, purr_task\\);\n(#line [^\n]*\n)? *goto purr_query_end" "" quiet "${task}")
    if(quiet STREQUAL task)
        message(FATAL_ERROR "row_changes: ${system}'s tasks don't say when they end the loop")
    endif()
    string(REPLACE "purr_loop_skips(purr_cx->purr_sends, purr_task)) goto purr_query_end" "" quiet "${quiet}")
    refuse("${quiet}" "goto purr_query_end" "${system}'s tasks leave their rows without saying that they ended the loop")
    # After them: the runs up to the first that ended it, and nothing of the rest; then out, if one ended it, or on
    # from the window's end
    ordered("${shared}" "purr_loop_window(" "const uint32_t purr_ran = purr_loop_ran(purr_sends);"
        "${system} doesn't ask which run ended the loop once its tasks are done")
    ordered("${shared}" "const uint32_t purr_ran = purr_loop_ran(purr_sends);" "purr_loop_sends_end(purr_sends, "
        "${system}'s tasks' records reach the queue before the run that ended the loop is known")
    refuse("${shared}" "purr_t < purr_runs; purr_t++) {" "${system} puts together what runs past the one that ended the loop handed back")
    refuse("${shared}" "purr_tasks" "${system}'s window is made for every run of the loop, not its own")
    ordered("${shared}" "purr_loop_sends_end(purr_sends, " "if (purr_ended) break;" "${system}'s loop goes on past a window a run of which ended it")
    ordered("${shared}" "if (purr_ended) break;" "purr_key_at = purr_key_to;" "${system}'s loop doesn't go on from its window's end")
endmacro()

# Add, Remove, Destroy, SetParent: records, as a send's are, and nothing else is made
foreach(system Cull Adopt Collect)
    loop_parts(${system})
    require("${shared}" "purr_loop_sends *const purr_sends = purr_loop_sends_begin(purr_tasks);"
        "${system}'s tasks have no queues of their own to record into")
    require("${shared}" "purr_loop_sends_end(purr_sends, purr_recording(&purr_w->commands));"
        "${system}'s tasks' records don't reach the tick's queue")
    require("${task}" "purr_queue *const purr_was = purr_loop_sends_task(purr_cx->purr_sends, purr_task);"
        "${system}'s tasks record into the tick's queue itself")
    require("${task}" "purr_task_queue = purr_was;" "${system}'s tasks leave their queue as their thread's")
    refuse("${shared}" "purr_loop_keys_end" "${system} spawns nothing, and gives the table keys")
    refuse("${task}" "purr_loop_keys_task" "${system} spawns nothing, and its tasks keep keys")
    refuse("${shared}" "_part *const purr_parts" "${system} changes no variable, and makes room for its tasks' values")
endforeach()
require("${plain}" "purr_cmd_send_Levy" "the loop as written doesn't call the command")

# Spawn: a task keeps its keys while it runs, from before its first row to after its last; the loop's thread
# gives them to the table once the tasks are done, and only then do the tasks' records reach the queue
loop_parts(Hatch)
ordered("${task}" "purr_loop_sends_task(purr_cx->purr_sends, purr_task);" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);"
    "Hatch's tasks don't keep the keys they spawn")
ordered("${task}" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);" "purr_cmd_spawn"
    "Hatch's tasks spawn before they have somewhere to keep the key")
ordered("${task}" "purr_cmd_spawn" "purr_loop_keys_done(purr_cx->purr_sends, purr_task);"
    "Hatch's tasks leave their thread keeping keys")
ordered("${shared}" "purr_parallel_for(" "purr_loop_keys_end(purr_sends, &purr_w->entities);"
    "Hatch gives the table its tasks' keys before the tasks ran")
ordered("${shared}" "purr_loop_keys_end(purr_sends, &purr_w->entities);" "purr_loop_sends_end(purr_sends, "
    "Hatch frees its tasks' queues before their keys reach the table")
refuse("${plain}" "purr_loop_keys" "Hatch's loop as written isn't the foreach's own")
# ...and so where a function alone spawns: its Spawn is the task's thread's as much as the step's own
loop_parts(HatchFar)
ordered("${task}" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);" "purr_function_MakeShot("
    "HatchFar's tasks call a function that spawns before they have somewhere to keep its keys")
ordered("${task}" "purr_function_MakeShot(" "purr_loop_keys_done(purr_cx->purr_sends, purr_task);"
    "HatchFar's tasks leave their thread keeping keys")
ordered("${shared}" "purr_loop_keys_end(purr_sends, &purr_w->entities);" "purr_loop_sends_end(purr_sends, "
    "HatchFar frees its tasks' queues before the keys a function spawned reach the table")
# ...and where the Spawn is through a Prefab value: whichever prefab's recorder runs makes its keys in the task
loop_parts(HatchValue)
ordered("${task}" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);" "purr_prefab_choice"
    "HatchValue's tasks spawn through a value before they have somewhere to keep the keys")
ordered("${task}" "purr_prefab_choice" "purr_loop_keys_done(purr_cx->purr_sends, purr_task);"
    "HatchValue's tasks leave their thread keeping keys")
ordered("${shared}" "purr_loop_keys_end(purr_sends, &purr_w->entities);" "purr_loop_sends_end(purr_sends, "
    "HatchValue frees its tasks' queues before the keys a prefab's recorder made reach the table")
# A change through an Entity<T> asks the table as it's recorded and is a record like any other: nothing of a spawn's
loop_parts(Rival)
require("${task}" "purr_changing_Tagged" "Rival's tasks don't ask whether the entity has its component as they record")
require("${task}" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);" "Rival's tasks, which spawn too, don't keep their keys")
# A send only local code hears before a spawn: the spawn's place in the code is numbered before the send's, in
# the task as in the loop as written
loop_parts(HatchShown)
foreach(part task plain)
    if(NOT "${${part}}" MATCHES "purr_cmd_send_Flashed_cause\\([^\n]*purr_causal_next\\(&purr_causal, ([0-9]+)u\\)\\)")
        message(FATAL_ERROR "row_changes: HatchShown sends nothing only local code hears (${part})")
    endif()
    set(${part}_send "${CMAKE_MATCH_1}")
    if(NOT "${${part}}" MATCHES "purr_cmd_spawn[0-9]+\\(purr_w, [^\n]*purr_identity_clock, purr_causal_next\\(&purr_causal, ([0-9]+)u\\)")
        message(FATAL_ERROR "row_changes: HatchShown spawns nothing (${part})")
    endif()
    set(${part}_spawn "${CMAKE_MATCH_1}")
endforeach()
if(NOT task_send EQUAL plain_send OR NOT task_spawn EQUAL plain_spawn OR NOT task_spawn LESS task_send)
    message(FATAL_ERROR "row_changes: HatchShown's spawn has place ${task_spawn} in its task and ${plain_spawn} in the loop as "
        "written, and its send of what only local code hears ${task_send} and ${plain_send}: each the same in both, and the "
        "spawn's the lesser")
endif()

# A `break`: each form
break_parts(FindEarly)
require("${shared}" "for (uint32_t purr_t = purr_ran; purr_t < purr_runs; purr_t++) free(purr_parts[purr_t]."
    "FindEarly keeps the lists of the runs past the one that ended the loop")
require("${shared}" "for (uint32_t purr_t = 0; purr_t < purr_ran; purr_t++) {"
    "FindEarly's tasks' values aren't put together up to the run that ended the loop")
foreach(system FindEarly FindLate FindEdge FindFew)
    break_parts(${system})
    require("${task}" "purr_queue *const purr_was = purr_loop_sends_task(purr_cx->purr_sends, purr_task);"
        "${system}'s tasks record into the tick's queue itself")
    refuse("${task}" "purr_loop_keys_task" "${system} spawns nothing, and its tasks keep keys")
endforeach()
# ...one that records nothing: its tasks take no queue, and still say which of them ended it
break_parts(FindNever)
refuse("${task}" "purr_loop_sends_task" "FindNever records nothing, and its tasks take queues")
# ...and one that spawns
break_parts(FindSpawning)
ordered("${task}" "purr_loop_keys_task(purr_cx->purr_sends, purr_task);" "purr_cmd_spawn"
    "FindSpawning's tasks spawn before they have somewhere to keep the key")
ordered("${shared}" "const uint32_t purr_ran = purr_loop_ran(purr_sends);" "purr_loop_keys_end(purr_sends, &purr_w->entities);"
    "FindSpawning gives the table keys before the run that ended the loop is known")
# A switch's `break` in a step is the switch's own: a task says it ended the loop once for each kind of row its
# query has (the loop's `break`, in each archetype's copy of the step), never for a case's
string(REGEX MATCHALL "purr_loop_broke\\(" broke "${task}")
list(LENGTH broke broke_count)
# (Without its `;`, which a list of the matches would take as one more, empty, element: CMake 4 counts those)
string(REGEX MATCHALL "switched = purr_add_i\\(switched, 100\\)" cases "${task}")
list(LENGTH cases case_count)
if(broke_count EQUAL 0 OR NOT broke_count EQUAL case_count)
    message(FATAL_ERROR "row_changes: FindSpawning's tasks say they ended the loop ${broke_count} times, for ${case_count} copies of the step")
endif()
# A loop no `break` ends is no search
loop_parts(Hatch)
refuse("${body}" "purr_loop_next" "Hatch's loop, which nothing ends early, is asked what's next of it")
refuse("${body}" "purr_loop_window" "Hatch's loop, which nothing ends early, goes a window at a time")

# The loops kept in order ask for no threads
function_body("PURR_CODE void purr_system_Keep(" body)
refuse("${body}" "purr_loop_shared" "a loop of Keep's asks for threads")
refuse("${body}" "purr_parallel_for" "a loop of Keep's shares tasks out")
