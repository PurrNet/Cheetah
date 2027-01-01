# Which types of a C# game are objects in the store (compiler/src/mentions.h), from its C#: what purr-cs writes with
# `--say-copies`, whose last line names the plain values, and what purrc finds of that. SOURCE's `// In the store:` says which.
#
#   cmake -DDOTNET=<dotnet> -DPURR_CS=<purr-cs.dll> -DPURRC=<purrc> -DSOURCE=<file.cs> -DOUT=<folder> -P mentions_csharp.cmake
cmake_policy(SET CMP0007 NEW)
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${DOTNET}" "${PURR_CS}" "${SOURCE}" -o "${OUT}/game.purr" --say-copies
    TIMEOUT 60 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "purr-cs --say-copies ended with ${status}:\n${said}")
endif()
execute_process(COMMAND "${PURRC}" "${OUT}/game.purr" -o "${OUT}" --sharing "${OUT}/types.tsv"
    TIMEOUT 20 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "purrc --sharing ended with ${status}:\n${said}")
endif()

file(READ "${OUT}/types.tsv" found)
string(REGEX REPLACE "\t[^\n]*\n" ";" found "${found}")
list(FILTER found EXCLUDE REGEX "^$")
list(SORT found)
file(READ "${SOURCE}" text)
if(NOT text MATCHES "// In the store: ([^\r\n]+)")
    message(FATAL_ERROR "${SOURCE} doesn't say what is in the store")
endif()
string(REPLACE ", " ";" says "${CMAKE_MATCH_1}")
list(SORT says)
if(NOT found STREQUAL says)
    message(FATAL_ERROR "In the store:\n  ${found}\n${SOURCE} says:\n  ${says}")
endif()
message(STATUS "In the store, as said: ${found}")
