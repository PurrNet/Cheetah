# The C a plain loop over a query's rows is made into when its rows may go at once (e2e/row_loops.purr's Shout,
# whose rows Warm runs beside, writing Body.heat): the threads are asked for before anything is made for them,
# the loop as written is still there for when they aren't coming, a task's rows read the lanes the loop reads and
# no other, and the system's work for the tick is a foreach's.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_loops C file")
endif()
file(READ "${GAME_C}" generated)

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_loops is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

function(require body what why)
    string(FIND "${body}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_loops: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse body what why)
    string(FIND "${body}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "row_loops: ${why} (found: ${what})")
    endif()
endfunction()

function_body("PURR_CODE void purr_system_Shout(" shout)
require("${shout}" "if (purr_loop_shared(purr_tasks, purr_loop_cost)) {" "Shout's loop doesn't ask whether threads would come")
require("${shout}" "} else { // In order, as written" "Shout's loop isn't there as written, for when no threads come")
string(FIND "${shout}" "purr_loop_shared(" asked_at)
string(FIND "${shout}" "purr_entities_ordered_archetypes_slots(" keys_at)
string(FIND "${shout}" "purr_loop_sends_begin(" sends_at)
string(FIND "${shout}" "purr_parallel_for(" shared_at)
string(FIND "${shout}" "} else { // In order, as written" plain_at)
if(keys_at EQUAL -1 OR keys_at GREATER asked_at)
    message(FATAL_ERROR "row_loops: Shout asks for threads before it has its rows' count")
endif()
if(sends_at LESS asked_at OR shared_at LESS sends_at OR plain_at LESS shared_at)
    message(FATAL_ERROR "row_loops: Shout makes its tasks' queues, or shares its rows out, before it's told threads would come")
endif()
string(SUBSTRING "${shout}" 0 ${asked_at} before)
refuse("${before}" "purr_realloc(" "Shout gathers its rows before it's told threads would come")
refuse("${before}" "purr_alloc" "Shout makes room before it's told threads would come")
refuse("${before}" "purr_gather_" "Shout copies rows before it's told threads would come")

# The task: Shout's rows from one run of the keys. Its loop reads Body.id and Body.x (the table's columns 2 and
# 3); Body.heat (column 6) is Warm's, written on other threads while this runs.
if(NOT shout MATCHES "purr_parallel_for\\(purr_tasks, (purr_rows_[A-Za-z0-9_]+), ")
    message(FATAL_ERROR "row_loops: Shout's loop shares no task out")
endif()
set(task "${CMAKE_MATCH_1}")
function_body("static void ${task}(void *purr_ctx, uint32_t purr_task)\n{" step)
require("${step}" "purr_loop_sends_task(purr_cx->purr_sends, purr_task)" "a task's events don't go to its own place in the loop's")
require("${step}" "for (uint32_t purr_key_at = purr_key_first; purr_key_at < purr_key_count; purr_key_at++)"
    "a task doesn't go through its own run of the keys")
require("${step}" "&purr_columns_arch1_Body_Fighter, purr_qc, 2)" "a task's rows don't read Body.id where it is")
require("${step}" "&purr_columns_arch1_Body_Fighter, purr_qc, 3)" "a task's rows don't read Body.x where it is")
refuse("${step}" "&purr_columns_arch1_Body_Fighter, purr_qc, 6)"
    "a task's rows read Body.heat, which Warm writes beside them: a task reads the lanes its loop reads and no other")
refuse("${step}" "purr_gather_Body(" "a task's rows copy the whole component, with the lanes other systems are writing")
refuse("${step}" "purr_realloc(" "a task gathers its rows")

# A plain loop's system is reckoned as a foreach's: nothing puts the tick on the threads for it
refuse("${generated}" "UINT64_C(1) << 40" "a system's work is set to put the tick on the threads")
