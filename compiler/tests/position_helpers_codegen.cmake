# The C of a game whose systems reach Transform.position through functions and a method they hand their own
# Transform (e2e/position_helpers.purr). A function a system none of whose entities is ever under a Transform calls
# so is there twice: as it's written, for everything else that calls it, and as purr_root_<name>, where position of
# the Transform it's handed is its localPosition, which that system's rows and the other root forms call. One that
# only a system whose entities can be under a Transform calls is there once, and so is every function of the same
# game with those entities given a parent (MOORED): nothing pays for a form it doesn't call.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated position_helpers C file")
endif()
if(NOT DEFINED PURRC OR NOT DEFINED SOURCE OR NOT DEFINED OUT)
    message(FATAL_ERROR "PURRC, SOURCE and OUT are required")
endif()
file(READ "${GAME_C}" generated)
include("${CMAKE_CURRENT_LIST_DIR}/calls_as_written.cmake")
calls_as_written(generated)
foreach(required IN ITEMS
    # Both forms of a function, and of a method
    "purr_function_Where(const purr_world *purr_w"
    "purr_root_function_Where(const purr_world *purr_w"
    "purr_function_Put(const purr_world *purr_w"
    "purr_root_function_Put(const purr_world *purr_w"
    "purr_method_Buoy_Note(const purr_world *purr_w"
    "purr_root_method_Buoy_Note(const purr_world *purr_w"
    # A function as it's written asks; its root form reads the field, and sets it after the same check
    "return purr_property_Transform_get_position(purr_owner_world_transform, transform, purr_owner_entity_transform);"
    "return transform.localPosition;"
    "purr_property_Transform_set_position(purr_owner_world_transform, &((*transform)), purr_where_transform, purr_owner_entity_transform, at);"
    "purr_property_Transform_set_rootPosition(&((*transform)), purr_where_transform, at);"
    "purr_self->seen = transform.localPosition;"
    # A root form calls the root forms of what it hands the Transform on to
    "purr_root_function_Put(purr_w, &((*transform)), purr_where_transform, purr_owner_entity_transform, purr_owner_world_transform, purr_add_f3(purr_root_function_Where(purr_w, (*transform), purr_owner_entity_transform, purr_owner_world_transform), by));"
    "return purr_add_f3(purr_root_function_Where(purr_w, transform, purr_owner_entity_transform, purr_owner_world_transform), (purr_float3){0.0f, by, 0.0f});"
    # The buoys' rows call the root forms...
    "buoy->at = purr_root_function_Lifted(purr_w, (*transform), purr_this, purr_w, 0.0f);"
    "purr_root_method_Buoy_Note(purr_w, &((*buoy)), PURR_IN_MATCH, (*transform), purr_this, purr_w);"
    # ...the turrets' and the links', whose entities can be under a Transform, the functions as they're written
    "turret->at = purr_function_Settled(purr_w, (*transform), purr_this, purr_w, 2);"
    "link->at = purr_function_Where(purr_w, (*transform), purr_this, purr_w);"
    # ...and so do the scouts' for a query's row, which is another entity's, though no scout is ever under one
    "scout->spotted = purr_function_Where(purr_w, row.transform, row.entity, purr_w);"
    "purr_method_Scout_Sight(purr_w, &((*scout)), PURR_IN_MATCH, row.transform, row.entity, purr_w);"
    "scout->recalled = purr_function_Where(purr_w, row.transform, row.entity, purr_w);"
    # ...and the guns', which log what they write through the World, the root form of the form that logs (each
    # handed the log its task read)
    "purr_put_off_function_Strike(purr_gather *const purr_log, purr_world *purr_w"
    "purr_root_put_off_function_Strike(purr_gather *const purr_log, purr_world *purr_w"
    "purr_root_put_off_function_Strike(purr_log, purr_w, purr_bindings, (*transform), purr_this, purr_w, gun->mark,")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_helpers is missing: ${required}")
    endif()
endforeach()
# Only the turrets' system calls Settled, and only the scouts' Seen, which reaches another entity's, and Sight,
# with another entity's Transform
foreach(absent IN ITEMS "purr_root_function_Settled" "purr_root_function_Seen" "purr_root_method_Scout_Sight")
    string(FIND "${generated}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_helpers has a root form nothing calls: ${absent}")
    endif()
endforeach()
# The same game with its buoys and its guns given a parent: no system's entities are never under a Transform
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${PURRC}" "${SOURCE}" -o "${OUT}" --name game --define MOORED
    RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "position_helpers with MOORED failed: ${diagnostics}")
endif()
file(READ "${OUT}/game.c" moored)
calls_as_written(moored)
string(FIND "${moored}" "purr_root_" found)
if(NOT found EQUAL -1)
    message(FATAL_ERROR "position_helpers with every entity given a parent has a root form of a function, which nothing there calls")
endif()
foreach(required IN ITEMS
    "buoy->at = purr_function_Lifted(purr_w, (*transform), purr_this, purr_w, 0.0f);"
    "purr_put_off_function_Strike(purr_log, purr_w, purr_bindings, (*transform), purr_this, purr_w, gun->mark,")
    string(FIND "${moored}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_helpers with MOORED is missing: ${required}")
    endif()
endforeach()
