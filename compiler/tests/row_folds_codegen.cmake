# The C a plain loop over a query's rows is made into when its steps change what's around them in a form its rows'
# values are put together by after (e2e/row_folds.purr): the threads are asked for before anything is made for
# them; a task changes partial values of its own, never the singleton, the system's variable or the world's list;
# what the tasks hand back is put together on the loop's thread, in the tasks' order, by the step's own
# operation; the loop as written is still there, changing the real variables, for when no threads come; and a
# loop no form covers asks for no threads at all.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_folds C file")
endif()
file(READ "${GAME_C}" generated)

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_folds is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

function(require body what why)
    string(FIND "${body}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_folds: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse body what why)
    string(FIND "${body}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "row_folds: ${why} (found: ${what})")
    endif()
endfunction()

# A system's loop, in three: before it asks, its rows at once, and the loop as written. And its task's function.
macro(loop_parts system)
    function_body("PURR_CODE void purr_system_${system}(" body)
    string(FIND "${body}" "if (purr_loop_shared(purr_tasks, purr_loop_cost)) {" asked_at)
    string(FIND "${body}" "} else { // In order, as written" plain_at)
    if(asked_at EQUAL -1 OR plain_at LESS asked_at)
        message(FATAL_ERROR "row_folds: ${system}'s loop doesn't ask whether threads would come, or isn't there as written for when they don't")
    endif()
    string(SUBSTRING "${body}" 0 ${asked_at} before)
    math(EXPR shared_length "${plain_at} - ${asked_at}")
    string(SUBSTRING "${body}" ${asked_at} ${shared_length} shared)
    string(SUBSTRING "${body}" ${plain_at} -1 plain)
    if(NOT shared MATCHES "purr_parallel_for\\(purr_tasks, (purr_rows_[A-Za-z0-9_]+), ")
        message(FATAL_ERROR "row_folds: ${system}'s loop shares no task out")
    endif()
    function_body("static void ${CMAKE_MATCH_1}(void *purr_ctx, uint32_t purr_task)\n{" task)
    refuse("${before}" "purr_alloc" "${system} makes room for its tasks' values before it's told threads would come")
    require("${shared}" "_part *const purr_parts = purr_alloc_zeroed(purr_tasks, sizeof *purr_parts);"
        "${system}'s tasks have nowhere to hand their values back")
    require("${shared}" "for (uint32_t purr_t = 0; purr_t < purr_tasks; purr_t++) {"
        "${system}'s tasks' values aren't put together in the tasks' order")
    require("${shared}" "free(purr_parts);" "${system} keeps what its tasks handed back")
    string(FIND "${shared}" "purr_parallel_for(" for_at)
    string(FIND "${shared}" "for (uint32_t purr_t = 0;" merge_at)
    if(merge_at LESS for_at)
        message(FATAL_ERROR "row_folds: ${system} puts its tasks' values together before the tasks ran")
    endif()
    refuse("${plain}" "purr_part" "${system}'s loop as written isn't the foreach's own: it goes by its tasks' values")
endmacro()

# Totals: a task's are its own, from nothing, and the singleton it reads is one it can't write
loop_parts(Total)
require("${task}" "const Sums *sums = purr_cx->sums;" "Total's tasks could write the singleton whose fields their steps total")
require("${task}" "int32_t count = 0;" "a task's count doesn't start from nothing")
require("${task}" "int32_t product = 1;" "a task's product doesn't start from one")
require("${task}" "int32_t mask = (-1);" "a task's '&=' doesn't start from every bit")
refuse("${task}" "sums->direct =" "a task changes the singleton's field itself")
refuse("${task}" "probe." "a task changes the system's struct itself")
require("${shared}" "count = purr_add_i(count, purr_part->f" "the tasks' counts aren't added, wrapping, to the system's")
require("${shared}" "product = purr_mul_i(product, purr_part->f" "the tasks' products aren't multiplied into the system's")
require("${shared}" "sums->direct = purr_add_i(sums->direct, purr_part->f" "the tasks' totals don't reach the singleton's field")
require("${plain}" "sums->direct = purr_add_i(sums->direct, " "the loop as written doesn't total into the singleton's field")

# A least and a greatest: a float's starts as NaN, which Math.Min and Math.Max give way to, and a float's with
# the value first counts only once a row set it
loop_parts(Lowest)
require("${task}" "float lowest = __builtin_nanf(\"\");" "a task's least float doesn't start as NaN")
require("${task}" "int32_t low = INT32_MAX;" "a task's least int doesn't start as the most there is")
require("${shared}" "lowest = purr_min_f(lowest, purr_part->f" "the tasks' least isn't taken by Math.Min, the variable first")
if(NOT shared MATCHES "if \\(purr_part->s[0-9]+\\) highest = purr_max_f\\(purr_part->f[0-9]+, highest\\);")
    message(FATAL_ERROR "row_folds: a float's greatest written with the value first is taken from a task that never set it")
endif()

# The best row: a task's starts as what no key beats, and is taken by the guard's own comparison, with what's kept of it
loop_parts(Finest)
require("${task}" "float nearest = __builtin_inff();" "a task's nearest doesn't start as what no key is under")
require("${task}" "int32_t strongest = INT32_MIN;" "a task's strongest doesn't start as what every key is at least")
if(NOT shared MATCHES "if \\(purr_part->s[0-9]+ && \\(purr_part->f[0-9]+ < nearest\\)\\) {[^}]*nearest = purr_part->f[0-9]+;[^}]*who = purr_part->f[0-9]+;[^}]*whoId = purr_part->f[0-9]+;")
    message(FATAL_ERROR "row_folds: a task's nearest row isn't taken by the guard's own '<', with what's kept of it")
endif()
if(NOT shared MATCHES "if \\(purr_part->s[0-9]+ && \\(purr_part->f[0-9]+ >= strongest\\)\\) {")
    message(FATAL_ERROR "row_folds: a task's strongest row isn't taken by the guard's own '>='")
endif()

# The last value set: only from a task that set it
loop_parts(Latest)
if(NOT shared MATCHES "if \\(purr_part->s[0-9]+\\) found = purr_part->f[0-9]+;")
    message(FATAL_ERROR "row_folds: the last value set is taken from a task that never set it")
endif()

# Lists: what a task's rows add goes into an array of the task's own, never into a list, and the lists, the world's
# among them, are added to on the loop's thread by the list's own Add, each array freed after
loop_parts(Collect)
require("${task}" "const Collected *collected = purr_cx->collected;" "Collect's tasks could write the singleton whose list their steps add to")
refuse("${task}" "PURR_WHERE_Collected" "a task adds to the world's list from its thread")
refuse("${task}" "collected->direct" "a task reaches the world's list")
if(task MATCHES "purr_list[0-9]+_add\\(")
    message(FATAL_ERROR "row_folds: a task adds to a list, where what its rows add is the task's own array")
endif()
if(NOT task MATCHES "purr_rows_[A-Za-z0-9_]+_add[0-9]+\\(&purr_f[0-9]+, &purr_n[0-9]+, &purr_r[0-9]+, b\\.entity\\);")
    message(FATAL_ERROR "row_folds: a step's Add isn't put in its task's own array")
endif()
if(NOT task MATCHES "purr_part->f[0-9]+ = purr_f[0-9]+;[^;]*purr_part->n[0-9]+ = purr_n[0-9]+;")
    message(FATAL_ERROR "row_folds: a task doesn't hand back what its rows added")
endif()
if(NOT shared MATCHES "purr_list[0-9]+_add\\(&\\(collected->direct\\), purr_part->f[0-9]+\\[purr_i\\], PURR_WHERE_Collected\\);")
    message(FATAL_ERROR "row_folds: what the tasks added isn't added to the world's list, in order, on the loop's thread")
endif()
if(NOT shared MATCHES "purr_list[0-9]+_add\\(&\\(near\\), purr_part->f[0-9]+\\[purr_i\\], PURR_IN_SCRATCH\\);[^;]*free\\(purr_part->f[0-9]+\\);")
    message(FATAL_ERROR "row_folds: what the tasks added isn't added to the system's list on the loop's thread, or a task's array is kept")
endif()
refuse("${plain}" "_add0(&purr_f" "the loop as written puts what it adds in a task's array")
require("${plain}" "(&(collected->direct), " "the loop as written doesn't add to the world's list itself")

# A loop no form covers: nothing is asked of the threads
function_body("PURR_CODE void purr_system_Keep(" keep)
refuse("${keep}" "purr_loop_shared(" "a loop that no form covers (a float's total, a total read or divided, a list cleared) asks for threads")
refuse("${keep}" "purr_part" "a loop that stays in order hands values back")
