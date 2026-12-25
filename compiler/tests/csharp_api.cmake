# The C# front end's declarations of Purr's built-ins are what
# `purrc --csharp-api` writes for Unity, and `--csharp-api-godot` (OPTION) for Godot: a built-in added, changed or removed
# changes them, and the checked-in file must follow.
get_filename_component(dir "${OUT}" DIRECTORY)
file(MAKE_DIRECTORY "${dir}")
execute_process(COMMAND "${PURRC}" ${OPTION} "${OUT}" RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "purrc ${OPTION} failed: ${diagnostics}")
endif()
file(READ "${OUT}" written)
file(READ "${CHECKED_IN}" checked_in)
string(REPLACE "\r\n" "\n" checked_in "${checked_in}") # A checkout with Windows' line endings
if(NOT written STREQUAL checked_in)
    message(FATAL_ERROR "${CHECKED_IN} is stale: purrc's built-ins have changed since it was written. Build purrc and "
                        "write it again, `purrc ${OPTION} ${CHECKED_IN}`, then commit it (what changed: compare it "
                        "with ${OUT})")
endif()
