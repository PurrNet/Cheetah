# What e2e/world_points.purr asks with in its C: a place alone by purr_world_point, and a matrix kept whole by the walk
#
# cmake -DGAME_C=<game.c> -P world_points_codegen.cmake

file(READ "${GAME_C}" text)

# How many times `code` is in the C
function(times code out)
    string(REPLACE "${code}" "" without "${text}")
    string(LENGTH "${text}" whole)
    string(LENGTH "${without}" rest)
    string(LENGTH "${code}" each)
    math(EXPR count "(${whole} - ${rest}) / ${each}")
    set(${out} ${count} PARENT_SCOPE)
endfunction()

foreach(code IN ITEMS "return purr_world_point_held(purr_w, purr_bindings, e)" "held->at = purr_world_point_held(purr_w, purr_bindings, purr_this)"
        "held->other = purr_world_point_held(purr_w, purr_bindings, " "beside->at = purr_local_world_point(purr_l, beside->root)"
        "beside->childAt = purr_local_world_point(purr_l, beside->child)" "matrix = purr_local_to_world_held(purr_w, purr_bindings, e)")
    times("${code}" count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "'${code}' is written ${count} times, not once")
    endif()
endforeach()
times("purr_column_xyz(purr_local_to_world" count)
if(count)
    message(FATAL_ERROR "${count} places asked for alone make their matrix")
endif()
message(STATUS "a place asked for alone makes no matrix")
