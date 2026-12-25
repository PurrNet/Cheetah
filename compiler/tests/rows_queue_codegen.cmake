# A system whose rows queue changes and are independent of each other goes through its tables where it's one task, and
# what it queued is put in its entities' order after its rows: without it the game
# still gives the same, so no other test would say. One whose rows aren't independent keeps going by the order.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder to write in> -P rows_queue_codegen.cmake
cmake_minimum_required(VERSION 3.25)
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(WRITE "${OUT}/rows_queue.purr" "component Shot { int left = 5; int seen; }
singleton Total { int shots; }
scene Main { }
event(EarlySpawned) Setup(with Main) { for (var i = 0; i < 9; i++) Spawn(Shot { left = i }); }
system Sorted(mut Shot shot)
{
    shot.left -= 1;
    if (shot.left == 3) Spawn(Shot { left = 2 });
    if (shot.left < 0) this.Destroy();
}
system Batched(mut Shot shot)
{
    shot.seen += 1;
    if (shot.seen > 90) this.Destroy();
}
system Counted(Shot shot, mut Total total)
{
    total.shots = total.shots * 3 + shot.left;
    if (total.shots == 77) this.Destroy();
}
")
execute_process(COMMAND "${PURRC}" "${OUT}/rows_queue.purr" -o "${OUT}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "purrc failed (${result}):\n${out}\n${err}")
endif()
file(READ "${OUT}/rows_queue.c" code)
# How many times each puts its queue in order: a task's code is from its purr_task_ to the next function's end
foreach(system IN ITEMS Sorted Batched Counted)
    string(REGEX MATCH "void purr_task_${system}\\([^\n]*\\)\n{.*" rest "${code}")
    string(FIND "${rest}" "\n}\n" end)
    string(SUBSTRING "${rest}" 0 ${end} body)
    string(FIND "${body}" "purr_row_order_begin()" sorts)
    if(system STREQUAL "Counted")
        if(NOT sorts EQUAL -1)
            message(FATAL_ERROR "${system}'s rows read what others wrote, and don't go in their order (rows_queue_sorted)")
        endif()
    elseif(sorts EQUAL -1)
        message(FATAL_ERROR "${system} goes through its entities one at a time: see rows_queue_sorted in compiler/src/codegen.c")
    endif()
endforeach()
