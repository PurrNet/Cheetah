# The C of a game whose event handlers ask Transform.position of the entity their event was sent to
# (e2e/position_handlers.purr). The buoys' handlers, whose entities are never under a Transform, read the field,
# set it after the finite check and call the functions' root forms, as the buoys' system does; the turrets', under
# hulls, ask. The same game with no system whose position is settled (BARE) has nothing that holds a world to which
# entities can be under which, and its handlers all ask: a handler alone brings no check to an unpack.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated position_handlers C file")
endif()
if(NOT DEFINED PURRC OR NOT DEFINED SOURCE OR NOT DEFINED OUT)
    message(FATAL_ERROR "PURRC, SOURCE and OUT are required")
endif()
file(READ "${GAME_C}" generated)
include("${CMAKE_CURRENT_LIST_DIR}/calls_as_written.cmake")
calls_as_written(generated)
foreach(required IN ITEMS
    # The buoys' handler: the field, the setter after the finite check, the functions' root forms
    "buoy->before = transform->localPosition;"
    "purr_property_Transform_set_rootPosition(&((*transform)), PURR_IN_MATCH, purr_add_f3(buoy->before, ping->push));"
    "purr_root_function_Put(purr_w, &((*transform)), PURR_IN_MATCH, purr_this, purr_w, purr_add_f3(purr_root_function_Where(purr_w, (*transform), purr_this, purr_w), ping->push));"
    "buoy->heard = transform->localPosition;"
    "buoy->through = purr_root_function_Where(purr_w, (*transform), purr_this, purr_w);"
    # ...and the one that hears a buoy go
    "fleet->sunk_at = transform->localPosition;"
    # ...but not the one that goes on in a later tick
    "buoy->echo = purr_property_Transform_get_position(purr_w, (*transform), purr_this);"
    # The turrets' handler, whose entities are under hulls, asks
    "purr_property_Transform_set_position(purr_w, &((*transform)), PURR_IN_MATCH, purr_this, purr_add_f3(purr_property_Transform_get_position(purr_w, (*transform), purr_this), ping->push));"
    "purr_function_Put(purr_w, &((*transform)), PURR_IN_MATCH, purr_this, purr_w, purr_add_f3(purr_function_Where(purr_w, (*transform), purr_this, purr_w), ping->push));"
    "turret->heard = purr_property_Transform_get_position(purr_w, (*transform), purr_this);"
    "turret->through = purr_function_Where(purr_w, (*transform), purr_this, purr_w);"
    # The build's worlds are held to which entities can be under a Transform, for the buoys' system
    "ok = ok && purr_parents_fit(w, true);")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_handlers is missing: ${required}")
    endif()
endforeach()
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${PURRC}" "${SOURCE}" -o "${OUT}" --name game --define BARE
    RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "position_handlers with BARE failed: ${diagnostics}")
endif()
file(READ "${OUT}/game.c" bare)
calls_as_written(bare)
foreach(absent IN ITEMS "purr_root_" "purr_parents_fit" "set_rootPosition(&")
    string(FIND "${bare}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_handlers with no settled system has what only one brings: ${absent}")
    endif()
endforeach()
foreach(required IN ITEMS
    "buoy->before = purr_property_Transform_get_position(purr_w, (*transform), purr_this);"
    "buoy->through = purr_function_Where(purr_w, (*transform), purr_this, purr_w);"
    "fleet->sunk_at = purr_property_Transform_get_position(purr_w, (*transform), purr_this);")
    string(FIND "${bare}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_handlers with BARE is missing: ${required}")
    endif()
endforeach()
