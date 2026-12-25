# Blocks of spawns of constants are data (spawn_codegen.inc): one of a kind after another a table and a loop, others a
# value each, and what has a value that's no constant, or text, is spawned as written.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated constant_spawns C file")
endif()
file(READ "${GAME_C}" generated)
function(expect what pattern count)
    string(REGEX MATCHALL "${pattern}" found "${generated}")
    list(LENGTH found n)
    if(NOT n EQUAL count)
        message(FATAL_ERROR "constant_spawns has ${n} ${what}, not ${count}")
    endif()
endfunction()
expect("tables of eight" "static const purr_spawn[0-9]+ purr_given[0-9]+\\[8\\] =" 3) # Row's, Seeds' (lit or not, one kind) and the view's
expect("tables of five" "static const purr_spawn[0-9]+ purr_given[0-9]+\\[5\\] =" 1)  # Lay's first walls
expect("tables of four" "static const purr_spawn[0-9]+ purr_given[0-9]+\\[4\\] =" 1)  # ...and its last trees
expect("values alone" "static const purr_spawn[0-9]+ purr_given[0-9]+ =" 4)             # Three trees, and the wall a variable has
expect("walls written in the call" "\\(purr_spawn1\\){" 2)                             # The one beside the gate, and the one of text
