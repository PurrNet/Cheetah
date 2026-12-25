# The C of a function a task hands its query (schedule/row_functions_task.purr; its schedule is beside it). A
# task is no system that runs once a tick: it goes on at the tick's end, and what it's handed is its own. So the
# form of the function a task calls has its loop as written and asks nothing of threads, where the form a system
# that runs once a tick calls asks; the two are different forms, and each caller calls its own. A function only a
# task hands its query has the one form, in order.
cmake_minimum_required(VERSION 3.25) # Its policies: IN_LIST
if(NOT DEFINED PURRC OR NOT DEFINED SOURCE OR NOT DEFINED OUT)
    message(FATAL_ERROR "PURRC, SOURCE and OUT must be given")
endif()
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${PURRC}" "${SOURCE}" -o "${OUT}" --name game
    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
if("${stdout}${stderr}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
    message(FATAL_ERROR "a sanitizer's report compiling row_functions_task:\n${stdout}${stderr}")
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "row_functions_task doesn't compile to C: ${stdout}${stderr}")
endif()
file(READ "${OUT}/game.c" generated)
string(REPLACE "\r" "" generated "${generated}")
# Without the lines that say where in the source each line is from
string(REGEX REPLACE "\n#line [^\n]*" "" generated "${generated}")

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_functions_task is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

# The forms of one function: `<output>` is the numbers of those whose loop asks whether threads would come, and
# `<output>_order` of those that have it as written alone
function(forms symbol output)
    string(REGEX MATCHALL "\nPURR_CODE [^\n;]*purr_borrow[0-9]+_${symbol}\\([^\n;]*\\)\n" heads "${generated}")
    set(asks "")
    set(order "")
    foreach(head IN LISTS heads)
        string(REGEX MATCH "purr_borrow([0-9]+)_" number "${head}")
        set(number "${CMAKE_MATCH_1}")
        function_body("${head}" body)
        if(NOT body MATCHES "for \\(uint32_t purr_(key|span)_at = 0; purr_(key|span)_at < purr_(key|span)_count; purr_(key|span)_at\\+\\+\\) {")
            message(FATAL_ERROR "row_functions_task: a form of ${symbol} has no loop as written: the fixture's query finds no entity, "
                "and this checks nothing")
        endif()
        if(body MATCHES "purr_loop_shared\\(|purr_loop_next\\(|purr_parallel_for\\(|purr_loop_window\\(")
            list(APPEND asks "${number}")
        else()
            list(APPEND order "${number}")
        endif()
    endforeach()
    set(${output} "${asks}" PARENT_SCOPE)
    set(${output}_order "${order}" PARENT_SCOPE)
endfunction()

# The numbers of the forms of `symbol` that the function starting `caller` calls
function(called caller symbol output)
    function_body("${caller}" body)
    string(REGEX MATCHALL "purr_borrow[0-9]+_${symbol}\\(" calls "${body}")
    set(numbers "")
    foreach(call IN LISTS calls)
        string(REGEX MATCH "purr_borrow([0-9]+)_" number "${call}")
        list(APPEND numbers "${CMAKE_MATCH_1}")
    endforeach()
    list(REMOVE_DUPLICATES numbers)
    set(${output} "${numbers}" PARENT_SCOPE)
endfunction()

set(task "static int32_t purr_resume_function_Sweep_body(")
set(system "PURR_CODE void purr_system_Count(")

# Sum: one form that asks, which the system calls, and one in order, which the task calls
forms(purr_function_Sum sum)
list(LENGTH sum sum_asking)
list(LENGTH sum_order sum_ordered)
if(NOT sum_asking EQUAL 1 OR NOT sum_ordered EQUAL 1)
    message(FATAL_ERROR "row_functions_task: Sum is handed its query by a system that runs once a tick and by a task, and has "
        "${sum_asking} forms whose loop asks whether threads would come ('${sum}') and ${sum_ordered} in order ('${sum_order}'): one of each")
endif()
called("${system}" purr_function_Sum by_system)
if(NOT "${by_system}" STREQUAL "${sum}")
    message(FATAL_ERROR "row_functions_task: the system Count calls the forms '${by_system}' of Sum, and the one that asks is '${sum}'")
endif()
called("${task}" purr_function_Sum by_task)
if(NOT "${by_task}" STREQUAL "${sum_order}")
    message(FATAL_ERROR "row_functions_task: the task Sweep calls the forms '${by_task}' of Sum, and the one in order is '${sum_order}': "
        "a task's loop would ask for threads at the tick's end, where nothing says they may come")
endif()

# Waited: only the task hands it a query, so it has the one form, in order, and the task calls it
forms(purr_function_Waited waited)
list(LENGTH waited_order waited_ordered)
if(NOT "${waited}" STREQUAL "" OR NOT waited_ordered EQUAL 1)
    message(FATAL_ERROR "row_functions_task: Waited is handed its query by a task alone, and has these forms that ask ('${waited}') "
        "and these in order ('${waited_order}'): one, in order")
endif()
called("${task}" purr_function_Waited waited_by_task)
if(NOT "${waited_by_task}" STREQUAL "${waited_order}")
    message(FATAL_ERROR "row_functions_task: the task Sweep calls the forms '${waited_by_task}' of Waited, and the one there is is '${waited_order}'")
endif()

# ...and the task's own code asks for no thread either
function_body("${task}" body)
if(body MATCHES "purr_loop_shared\\(|purr_loop_next\\(|purr_parallel_for\\(|purr_loop_window\\(")
    message(FATAL_ERROR "row_functions_task: the task Sweep's own code asks for threads")
endif()
