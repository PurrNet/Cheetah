# The package's purr-cs, which a Godot C# project's build runs from beside the purr it fetched, with the project's own
# dotnet: there, and it starts, as does the one for a dotnet of another CPU
#
#   cmake -DPURR_CS=<installation>/bin/purr-cs.dll -P package_purr_cs.cmake
if(NOT EXISTS "${PURR_CS}")
    message(FATAL_ERROR "The package has no ${PURR_CS}: a Godot C# game can't be built with it. cmake/package.cmake "
                        "publishes compiler/csharp/Cli/purr-cs.csproj into its bin/")
endif()
find_program(dotnet NAMES dotnet)
if(NOT dotnet)
    message(FATAL_ERROR "No dotnet to start ${PURR_CS} with: install the .NET 8 SDK (https://dotnet.microsoft.com/download)")
endif()
get_filename_component(beside "${PURR_CS}" DIRECTORY)
foreach(purr_cs IN ITEMS "${PURR_CS}" "${beside}/purr-cs-any/purr-cs.dll")
    execute_process(COMMAND "${dotnet}" "${purr_cs}" --physics-members RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0 OR NOT out MATCHES "Rigidbody")
        message(FATAL_ERROR "The package's ${purr_cs} didn't start (exit ${result}):\n${err}${out}")
    endif()
endforeach()
