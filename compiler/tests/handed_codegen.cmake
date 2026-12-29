# A function handed a component as itself (`in Shield from`) is told whose it is, and asks for it again, only where what it
# reads of it may have changed: how often each function of e2e/handed.purr asks (given_handed.inc). Its worlds are right
# however often it does.
#
# cmake -DGAME_C=<game.c> -P handed_codegen.cmake

file(READ "${GAME_C}" text)
string(REGEX REPLACE "\n#line[^\n]*" "" text "${text}")

# <function> <whose, which it is told> <asks>
set(functions
    "Read 0 0"         # Changes nothing
    "Copied 0 0"       # Handed the value
    "OtherField 0 0"   # Another field changed
    "Earlier 0 0"      # Read before the change only
    "Struck 1 1"
    "Deep 1 0"         # Only hands it on
    "Mine 1 1"
    "Both 1 1"
    "Two 2 2"
    "Taken 0 1"        # Its entity's own, and another it's handed to change
    "TakenWith 0 1"
    "TakenOn 0 1"
    "TakenOther 0 0"
    "TakenAfter 0 0")

foreach(function IN LISTS functions)
    string(REPLACE " " ";" function "${function}")
    list(GET function 0 name)
    list(GET function 1 told)
    list(GET function 2 wanted)
    string(REGEX MATCH "\nPURR_[^\n;]*purr_function_${name}_lc\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function ${name}")
    endif()
    string(REGEX MATCHALL "purr_entity purrOf[0-9]" owners "${begin}")
    list(LENGTH owners count)
    if(NOT count EQUAL told)
        message(FATAL_ERROR "${name} is told whose ${count} components are, not ${told}:${begin}")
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
