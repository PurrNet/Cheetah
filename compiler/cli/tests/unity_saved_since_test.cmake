# A script saved after Unity last compiled: purr plays the C# of that compile, and says so, naming the script. Nothing
# is said where the compile is newer, by an assembly's time or by a lowering's key (Unity leaves an assembly that came
# out the same as it was), and where there is no compile to go by.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_saved_since_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_identities/project/" DESTINATION "${WORK}/project")
file(WRITE "${WORK}/project/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(GLOB_RECURSE scripts "${WORK}/project/Assets/*.cs")

# Said before the build, which isn't what is tested: a purr that isn't installed has no engine files and ends there
function(expect_warning expected what)
    execute_process(COMMAND "${PURR}" build Assets --assets Assets -o "${WORK}/game" WORKING_DIRECTORY "${WORK}/project"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    string(FIND "${err}" "was saved after Unity last compiled" at)
    if(expected STREQUAL "" AND NOT at EQUAL -1)
        message(FATAL_ERROR "${what}: nothing should be said of a script saved since, and purr said:\n${err}")
    elseif(NOT expected STREQUAL "")
        string(FIND "${err}" "purr: warning: ${expected} was saved after Unity last compiled" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${what}: purr should have named ${expected}, and said:\n${err}")
        endif()
    endif()
endfunction()

function(later)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 0.1)
endfunction()

file(TOUCH ${scripts})
expect_warning("" "no assemblies")
later()
file(WRITE "${WORK}/project/Library/ScriptAssemblies/Assembly-CSharp.dll" "")
expect_warning("" "compiled since")
later()
file(TOUCH "${WORK}/project/Assets/Refs/Aim.cs")
file(WRITE "${WORK}/project/Assets/Samples~/Later.cs" "// Unity doesn't import this folder\n")
expect_warning("Assets/Refs/Aim.cs" "saved since")
expect_warning("Assets/Refs/Aim.cs" "saved since, asked again")
later()
file(WRITE "${WORK}/project/Library/Purr/csharp/Assembly-CSharp.key" "0")
expect_warning("" "the same assembly, compiled again")
