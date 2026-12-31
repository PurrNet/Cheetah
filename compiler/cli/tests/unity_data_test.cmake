# The C# purr unity writes of a game's types (Packages/dev.purrnet.cheetah.generated) compiles as Unity compiles it,
# with no Unity. The game's schema is what its own library says (unity_data/schema.c), and the outline purrc's, of the
# same files; unity_data/write.c writes the C# of both with purr unity's own code; and purr-cs compiles that against the
# package's runtime and its stand-ins for Unity (compiler/csharp/Cli/UnityCodeTest.cs).
#
#   cmake -DGAME=<the game's program> -DSOURCES=<its list of files> -DPURRC=<purrc> -DWRITE=<purr_cli_unity_data_write>
#         -DDOTNET=<dotnet> -DPURR_CS=<purr-cs.dll> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_data_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
function(run what)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "${what} (${code}):\n${out}${err}")
    endif()
    set(said "${out}" PARENT_SCOPE)
endfunction()

run("the game didn't give its schema" "${GAME}" "${WORK}/schema.json")
run("purrc didn't outline the game" "${PURRC}" "@${SOURCES}" --outline)
file(WRITE "${WORK}/outline.json" "${said}")
run("the game's C# wasn't written" "${WRITE}" "${WORK}/schema.json" "${WORK}/outline.json" "${WORK}/code")
run("the C# in ${WORK}/code, which purr unity writes of the game's types, doesn't compile. Its writer is compiler/cli/unity_code.c"
    "${DOTNET}" "${PURR_CS}" --unity-code "${SOURCE}/unity/dev.purrnet.cheetah/Runtime" "${WORK}/code")
