# An element's property or [InPlace] method that's handed the list the element is in gets a copy, the list as it was before
# (e2e/element_properties.purr). Another list is handed as it is: with a copy for each element, a loop over many would
# take minutes.
#
# cmake -DGAME_C=<game.c> -P element_properties_codegen.cmake

file(READ "${GAME_C}" text)
string(REGEX REPLACE "\n#line[^\n]*" "" text "${text}")

# <function> <copies>
foreach(function IN ITEMS "TakeOwn 2" "TakeOthers 0")
    string(REPLACE " " ";" function "${function}")
    list(GET function 0 name)
    list(GET function 1 wanted)
    string(REGEX MATCH "\nPURR_[^\n;]*purr_function_${name}_lc\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function ${name}")
    endif()
    string(SUBSTRING "${text}" ${at} -1 body)
    string(FIND "${body}" "\n}\n" end)
    string(SUBSTRING "${body}" 0 ${end} body)
    string(REGEX MATCHALL "purr_list[0-9]+_copy\\(" copies "${body}")
    list(LENGTH copies count)
    if(NOT count EQUAL wanted)
        message(FATAL_ERROR "${name} copies a list ${count} times, not ${wanted}:\n${body}")
    endif()
endforeach()
