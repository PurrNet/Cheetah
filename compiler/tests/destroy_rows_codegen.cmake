if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated destroy_rows C file")
endif()
file(READ "${GAME_C}" generated)
foreach(required IN ITEMS
    "bool purr_update_Move("
    "bool purr_destroy[128]"
    "purr_destroy[purr_i - purr_base] = purr_update_Move("
    "if (!purr_destroy[purr_i - purr_base]) continue"
    "purr_row_ran(purr_xo, purr_ent[purr_i])"
    "purr_entity_slot_location(&w->entities, c->entity, &loc)"
    "purr_destroy_at(w, c->entity, loc, purr_slot);"
    "purr_entity_destroy_hinted_direct(&w->entities, e, purr_slot);")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "destroy_rows is missing its optimized path: ${required}")
    endif()
endforeach()
# Observe has an external C observer; CustomStep calls an event-sending helper
# and uses a user operator.
# Both must retain the original interleaved update/command recording.
foreach(fallback IN ITEMS Observe CustomStep)
    string(FIND "${generated}" "bool purr_update_${fallback}(" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "destroy_rows optimized ineligible system ${fallback}")
    endif()
endforeach()
