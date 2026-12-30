# The match's task pass, as it is written for task_owner:
# what no run of the game can tell, because the game's results are the same either way.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated task_owner C file")
endif()
file(READ "${GAME_C}" generated)

# The pass, from its first line to the end of its function
string(FIND "${generated}" "static void purr_run_tasks(purr_world *purr_w)\n{" start)
if(start EQUAL -1)
    message(FATAL_ERROR "task_owner has no task pass")
endif()
string(SUBSTRING "${generated}" ${start} -1 pass)
string(FIND "${pass}" "\n}\n" end)
string(SUBSTRING "${pass}" 0 ${end} pass)

# It is handed the tasks to end and the ones to look at, and takes out the rows it is handed
foreach(required IN ITEMS
    "purr_waits_pass(purr_w, &purr_match_tasks, purr_now, &purr_ending, &purr_ending_count, &purr_going, &purr_count)"
    "purr_waits_leaving(purr_w, &purr_match_tasks, &purr_leaving)"
    "purr_waits_remove(purr_w, &purr_match_tasks, purr_leaving[purr_e].kind, purr_i)"
    # A task that was looked at and did not run (ended since the pass began, or due at the pass after this one) made
    # no scratch and released nothing: it gets neither the reset nor the flush a task that ran gets
    "if (purr_task_v.wake < 0 || purr_task_v.wake > purr_now) goto purr_looked;"
    "        purr_scratch_reset(purr_mark);\n        purr_heaps_flush(&purr_w->heap);\n        purr_looked:;"
    # A task with a handle is asked whether it was cancelled only if this thread cancelled a handle since the pass
    # began (the ones cancelled before are among the tasks to end), and after its step only if it did meanwhile
    "    const uint32_t purr_pass_cancels = purr_task_cancels;"
    "const uint32_t purr_cancels = purr_task_cancels;"
    "int32_t purr_r = purr_pass_cancels != purr_cancels && purr_f.purr_handle_id && purr_task_match_status("
    "if (purr_cancels != purr_task_cancels && purr_f.purr_handle_id && purr_task_match_status("
    # The places by handle are made only in a pass in which a task awaits another, and left all 0 after it (a place
    # left behind is not believed, the walk asking the list for the awaited task's id there: so no run tells)
    "    if (purr_awaits) {\n        purr_by_slot = "
    "for (uint32_t i = 0; purr_awaits && i < purr_count; i++) { // The places by slot, left all 0 as they were found"
    "purr_by_slot[due->slot] = 0u;")
    string(FIND "${pass}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "task_owner's task pass is missing: ${required}")
    endif()
endforeach()

# ...every such task: the pass's asks of the store are two a kind of task with a handle, each behind the count
string(REGEX MATCHALL "purr_task_match_status\\(" asks "${pass}")
string(REGEX MATCHALL "int32_t purr_r = purr_pass_cancels != purr_cancels && purr_f\\.purr_handle_id && purr_task_match_status\\(" before "${pass}")
string(REGEX MATCHALL "if \\(purr_cancels != purr_task_cancels && purr_f\\.purr_handle_id && purr_task_match_status\\(" after "${pass}")
list(LENGTH asks asks_count)
list(LENGTH before before_count)
list(LENGTH after after_count)
math(EXPR behind "${before_count} + ${after_count}")
if(after_count LESS 5 OR NOT before_count EQUAL after_count OR NOT asks_count EQUAL behind)
    message(FATAL_ERROR "task_owner's task pass asks the handles' store whatever happened: of its ${asks_count} asks, ${before_count} before a step and ${after_count} after wait for a cancelled handle")
endif()

# ...and goes through no table's rows to find them, sorts nothing itself, asks of no task whether its owner is
# alive, and allocates nothing of its own (its lists are the thread's, kept): a waiting task costs the pass nothing
foreach(forbidden IN ITEMS
    "purr_i < purr_w->purr_tasks_"
    "qsort("
    "purr_entity_alive("
    "alloc("
    "free(")
    string(FIND "${pass}" "${forbidden}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "task_owner's task pass looks at every task, sorts, or allocates: ${forbidden}")
    endif()
endforeach()

# A statement of a task that has a handle asks the handles' store whether the task was cancelled only if this thread
# cancelled a handle since the task's step began: every step notes the count as it begins
if(NOT generated MATCHES "    if \\(!run\\.id \\|\\| run\\.cancels == purr_task_cancels\\) return false;\n")
    message(FATAL_ERROR "task_owner's tasks ask the handles' store at every statement")
endif()
string(REGEX MATCHALL "purr_task_running_now = \\(purr_task_running\\){\\.match = purr_w, \\.id = " steps "${generated}")
string(REGEX MATCHALL "\\.cancels = purr_task_cancels, \\.frame = " noted "${generated}")
list(LENGTH steps steps_count)
list(LENGTH noted noted_count)
if(steps_count LESS 10 OR NOT steps_count EQUAL noted_count)
    message(FATAL_ERROR "task_owner's steps do not all note the cancelled handles' count: ${noted_count} of ${steps_count}")
endif()

# Task.Count is worked out in its place among its statement's others, into a value of its own: never inside a C
# expression, whose parts a C compiler may work out in any order (the first match is its declaration)
string(REGEX MATCHALL "purr_tasks_count\\(purr_w, " calls "${generated}")
string(REGEX MATCHALL "int32_t purr_called[0-9]+ = purr_tasks_count\\(purr_w, " kept "${generated}")
list(LENGTH calls calls_count)
list(LENGTH kept kept_count)
if(calls_count LESS 20 OR NOT calls_count EQUAL kept_count)
    message(FATAL_ERROR "task_owner counts an entity's tasks inside an expression: ${kept_count} of ${calls_count} calls are values of their own")
endif()
