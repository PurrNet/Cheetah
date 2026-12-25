# Runs purrc for purr_add_game (see Purr.cmake), where its warnings are errors:
# the build fails on any warning but those the game means to have, listed one
# per line in EXPECTED, and on one of those that's missing. Those aren't shown.
#
# cmake -DPURRC=<purrc> -DEXPECTED=<file> [-DPACK=<pack> -DPACK_STAMP=<stamp>] -P run_purrc.cmake -- <purrc's arguments>...

set(args "")
set(after FALSE)
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
    if(after)
        list(APPEND args "${CMAKE_ARGV${i}}")
    elseif(CMAKE_ARGV${i} STREQUAL "--")
        set(after TRUE)
    endif()
endforeach()

# Standalone optimized games can omit assets with no checked Purr references.
if(STRIP_UNUSED_ASSETS)
    list(APPEND args --strip-unused-assets)
endif()
if(STRIP_NAMES)
    list(APPEND args --strip-names)
endif()

execute_process(
    COMMAND "${PURRC}" ${args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr)
# Its own words, where editors can read where each message points.
string(STRIP "${stdout}${stderr}" said)
if(NOT result EQUAL 0)
    message(NOTICE "${said}")
    message(FATAL_ERROR "purrc failed")
endif()

# Lines, with any ';' in them kept from splitting them further.
string(ASCII 31 semicolon)
function(lines_of text out)
    string(REPLACE "\r" "" text "${text}")
    string(REPLACE ";" "${semicolon}" text "${text}")
    string(REPLACE "\n" ";" text "${text}")
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

lines_of("${stderr}" output)
set(warnings "")
foreach(line IN LISTS output)
    if(line MATCHES ": warning: (.*)$")
        list(APPEND warnings "${CMAKE_MATCH_1}")
    endif()
endforeach()
set(expected "")
if(EXISTS "${EXPECTED}")
    file(READ "${EXPECTED}" content)
    lines_of("${content}" expected)
    list(REMOVE_ITEM expected "")
endif()

set(problems "")
foreach(warning IN LISTS warnings)
    set(known FALSE)
    foreach(text IN LISTS expected)
        string(FIND "${warning}" "${text}" at)
        if(NOT at EQUAL -1)
            set(known TRUE)
        endif()
    endforeach()
    if(NOT known)
        string(REPLACE "${semicolon}" ";" warning "${warning}")
        string(APPEND problems "\nwarning: ${warning}")
    endif()
endforeach()
foreach(text IN LISTS expected)
    set(found FALSE)
    foreach(warning IN LISTS warnings)
        string(FIND "${warning}" "${text}" at)
        if(NOT at EQUAL -1)
            set(found TRUE)
        endif()
    endforeach()
    if(NOT found)
        string(REPLACE "${semicolon}" ";" text "${text}")
        string(APPEND problems "\nexpected, but purrc didn't say it: ${text}")
    endif()
endforeach()

if(problems)
    message(NOTICE "${said}")
    message(FATAL_ERROR "Warnings are errors in this build. Fix them, or list the expected ones after WARNINGS in "
                        "purr_add_game.${problems}")
endif()

# Which pack there is (PACK, beside the C), in PACK_STAMP, written only when that changes: the program's link
# depends on it, which takes the pack beside it and into its page (Purr.cmake). purrc leaves alone a pack it
# would write the same, and a pack's header has the digest of all its bytes (purr/pack.h), so its size and its
# header say which pack it is with nothing else of it read. Kept at every run that ends well, so a run that
# failed after purrc wrote a new pack leaves the next one to say so.
if(PACK_STAMP)
    set(state "no pack")
    if(EXISTS "${PACK}")
        file(SIZE "${PACK}" size)
        file(READ "${PACK}" header LIMIT 72 HEX)
        set(state "${size} ${header}")
    endif()
    set(stamped "")
    if(EXISTS "${PACK_STAMP}")
        file(READ "${PACK_STAMP}" stamped)
    endif()
    if(NOT stamped STREQUAL state)
        file(WRITE "${PACK_STAMP}" "${state}")
    endif()
endif()
