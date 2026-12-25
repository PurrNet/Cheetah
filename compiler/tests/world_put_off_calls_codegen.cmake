# The C of a game whose systems put off writes that functions make (e2e/world_put_off_calls.purr). A function a
# system writes through is there twice: as it's written, for everything that calls it in order, and as
# purr_put_off_<name>, which the system's rows call and which logs. One that only code in order reaches is there
# once, and so is every function where the rows are in order (a debugger's build): nothing pays for a second form
# it doesn't call.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated world_put_off_calls C file")
endif()
if(NOT DEFINED IN_ORDER OR NOT EXISTS "${IN_ORDER}/game.c" OR NOT EXISTS "${IN_ORDER}/game_plumbing.c")
    message(FATAL_ERROR "IN_ORDER must name the folder of the same game's C with its rows in order")
endif()
file(READ "${GAME_C}" generated)
foreach(required IN ITEMS
    # Both forms of a function, and of a method
    "purr_function_Hit(purr_world *purr_w"
    "purr_put_off_function_Hit(purr_gather *const purr_log, purr_world *purr_w"
    "purr_method_Gun_Cool(purr_world *purr_w"
    "purr_put_off_method_Gun_Cool(purr_gather *const purr_log, purr_world *purr_w"
    # A second form calls the second form of what it calls, and logs its own statement
    "struct purr_put_off_function_Spread_0 purr_ge;"
    # Looks reads what it writes, so its rows are in order, and the handler isn't a system: they call the functions
    # as they're written
    "purr_function_Hit(purr_w, purr_bindings, gun->target, purr_mod_i(health.value, 7), gun->id);"
    "purr_function_Hit(purr_w, purr_bindings, struck->target, struck->amount, struck->by);"
    "purr_function_Mark(purr_w, purr_bindings, struck->target, struck->by);"
    # ...and the rows that log call the second forms
    "purr_put_off_function_Seal(purr_log, purr_w, purr_bindings, gun->target, purr_mod_i(gun->id, 7));")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "world_put_off_calls is missing: ${required}")
    endif()
endforeach()
# Only the handler calls Mark; a function that takes an Action is copied into its calls, never a second function
foreach(absent IN ITEMS "purr_put_off_function_Mark" "purr_put_off_function_Twice" "purr_put_off_function_Never" "purr_put_off_function_Stamp(")
    string(FIND "${generated}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "world_put_off_calls has a second form nothing calls: ${absent}")
    endif()
endforeach()
foreach(file IN ITEMS game.c game_plumbing.c)
    file(READ "${IN_ORDER}/${file}" ordered)
    string(FIND "${ordered}" "purr_put_off_" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "world_put_off_calls in order has a second form of a function in ${file}, which nothing there calls")
    endif()
endforeach()
