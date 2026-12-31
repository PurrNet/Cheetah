# How many copies of lists each system of e2e/looked_lists.purr makes in its C: the test's worlds are the same however
# many are made, and here is that none is where the lists are read before anything may have changed them (looked.h).
#
# cmake -DMERGED_C=<game.c> -DPLAIN_C=<game.c, built with NO_CALL_MERGING> -P looked_lists_codegen.cmake

file(READ "${MERGED_C}" merged)
file(READ "${PLAIN_C}" plain)
string(REGEX REPLACE "\n#line[^\n]*" "" merged "${merged}")
string(REGEX REPLACE "\n#line[^\n]*" "" plain "${plain}")

# How often `text`'s function of a system copies lists: of a component, a struct, a list or a map, or in a TryGet
function(copies text name out)
    string(REGEX MATCH "\nPURR_[^\n;]*purr_system_${name}\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function of the system ${name}")
    endif()
    string(SUBSTRING "${text}" ${at} -1 text)
    string(FIND "${text}" "\n}\n" end)
    string(SUBSTRING "${text}" 0 ${end} text)
    string(REGEX MATCHALL "purr_(copy_[A-Za-z]+|list[0-9]+_copy|map[0-9]+_copy|(world_|previous_)?tryget_[A-Za-z]+)\\(" found "${text}")
    list(LENGTH found count)
    set(${out} ${count} PARENT_SCOPE)
    set(body "${text}" PARENT_SCOPE)
endfunction()

set(none Twice Lists Both Argued Asked Said Kept Part Tried TriedTwice Before TriedBefore Each EachOther Shown Handed Blocks Numbers Elsewhere
    ReadFirst Left Aliased Again Mapped MappedOut EachChanged) # (A map's Get and TryGet copy the one value they give, and
# a foreach whose body changes the list reads it where the world has it each round)
foreach(name IN LISTS none)
    copies("${merged}" ${name} count)
    if(NOT count EQUAL 0)
        message(FATAL_ERROR "${name} copies lists ${count} times, and nothing changes them before they're read:\n${body}")
    endif()
endforeach()
# ...nor looks for a list again each round, where what changes is another field of the component
copies("${merged}" EachOther count)
if(body MATCHES "purr_now")
    message(FATAL_ERROR "EachOther looks for its list each round, and nothing changes it:\n${body}")
endif()
copies("${merged}" EachChanged count)
if(NOT body MATCHES "purr_now")
    message(FATAL_ERROR "EachChanged goes through its list as it was, and its body changes it:\n${body}")
endif()
# ...and one where something may, which is needed: more are what the value goes into next
set(needed Changed Far Called Argument Looped RowsChanged RowChanged TriedChanged Gone Own AliasChanged First
    Mutable Switched Best BestOfAll Inside)
foreach(name IN LISTS needed)
    copies("${merged}" ${name} count)
    if(count LESS 1)
        message(FATAL_ERROR "${name} copies no list, and what it read may change before it reads it again:\n${body}")
    endif()
endforeach()
copies("${plain}" Twice count)
if(NOT count EQUAL 0 OR plain MATCHES "purr_[a-z_]*trylook_")
    message(FATAL_ERROR "the build with every read as it's written has some made one, or lists it doesn't copy")
endif()
copies("${plain}" Kept count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "the build with every read as it's written copies the bag Kept keeps ${count} times, not once")
endif()
list(LENGTH none some)
list(LENGTH needed others)
message(STATUS "${some} systems copy no list, and ${others} one they need")
