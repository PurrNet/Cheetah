# A system reads its entity's own component from its row, and asks the World for it only after a change that may have been
# of it: how often each system of e2e/read_again.purr asks (given.inc). Its worlds are right however often it does.
#
# cmake -DGAME_C=<game.c> -P read_again_codegen.cmake

file(READ "${GAME_C}" text)
string(REGEX REPLACE "\n#line[^\n]*" "" text "${text}")

# <system> <asks>
set(systems
    "Edited 1"         # Two fields after one change
    "SetWhole 1"
    "Method 1"
    "Inside 1"         # In the Edit it's what that holds, and after it it's asked for
    "OtherField 0"     # Another field changed
    "OtherComponent 0"
    "Earlier 0")       # Read before the change only

foreach(system IN LISTS systems)
    string(REPLACE " " ";" system "${system}")
    list(GET system 0 name)
    list(GET system 1 wanted)
    string(REGEX MATCH "\nPURR_[^\n;]*purr_system_${name}\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function of the system ${name}")
    endif()
    string(SUBSTRING "${text}" ${at} -1 body)
    string(FIND "${body}" "\n}\n" end)
    string(SUBSTRING "${body}" 0 ${end} body)
    string(REGEX MATCHALL "purr_(world_)?get_Shield\\(" asks "${body}")
    list(LENGTH asks count)
    if(NOT count EQUAL wanted)
        message(FATAL_ERROR "${name} asks for its Shield ${count} times, not ${wanted}:\n${body}")
    endif()
endforeach()
