# A match keeps the lists of the game's constants as objects of its own, so a world that comes from a build whose constant
# says something else isn't this build's as it is: the two have two hashes, and a reload carries the world over, which makes
# them again (platform/tests/held/held.c has that). Where a match keeps no objects, a constant is in the code alone.
function(hash_of out name steps)
    file(MAKE_DIRECTORY "${OUT}")
    file(WRITE "${OUT}/${name}.purr" "const List<int> STEPS = [1, ${steps}];
scene Main { }
singleton Walk { List<int> steps; }
system Begin(mut Walk walk)
{
    if (walk.steps.count == 0) walk.steps = STEPS;
}
")
    execute_process(COMMAND "${PURRC}" "${OUT}/${name}.purr" -o "${OUT}" --name "${name}" ${ARGN}
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${name} doesn't compile: ${diagnostics}")
    endif()
    file(READ "${OUT}/${name}.c" generated)
    string(REGEX MATCH "\\.hash = (0x[0-9A-F]+)ull" hash "${generated}")
    if(NOT hash)
        message(FATAL_ERROR "${name} says no hash")
    endif()
    set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

hash_of(stored stored 2 --objects-stored)
hash_of(stored_again stored_again 2 --objects-stored)
hash_of(stored_other stored_other 3 --objects-stored)
hash_of(plain plain 2)
hash_of(plain_other plain_other 3)
if(NOT stored STREQUAL stored_again)
    message(FATAL_ERROR "one game has two hashes: ${stored} and ${stored_again}")
endif()
if(stored STREQUAL stored_other)
    message(FATAL_ERROR "a constant a match keeps says something else, and the game's hash is the same: ${stored}")
endif()
if(NOT plain STREQUAL plain_other)
    message(FATAL_ERROR "a constant in the code alone changed the game's hash: ${plain} and ${plain_other}")
endif()
