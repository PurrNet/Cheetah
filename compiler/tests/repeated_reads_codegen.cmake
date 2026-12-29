# How many looks each system of e2e/repeated_reads.purr makes in its C: the test's worlds are the same however often a
# system looks, and here is what the one look saves (repeats.h, edits.h), and that no look the code needs is saved.
#
# cmake -DMERGED_C=<game.c> -DPLAIN_C=<game.c, built with NO_CALL_MERGING> -P repeated_reads_codegen.cmake

file(READ "${MERGED_C}" merged)
file(READ "${PLAIN_C}" plain)
string(REGEX REPLACE "\n#line[^\n]*" "" merged "${merged}")

# The body of a system's function in `text`
function(system_body text name out)
    string(REGEX MATCH "\nPURR_[^\n;]*purr_system_${name}\\([^\n;]*\\)\n{\n" begin "${text}")
    string(FIND "${text}" "${begin}" at)
    if(begin STREQUAL "" OR at LESS 0)
        message(FATAL_ERROR "no function of the system ${name}")
    endif()
    string(SUBSTRING "${text}" ${at} -1 text)
    string(FIND "${text}" "\n}\n" end)
    string(SUBSTRING "${text}" 0 ${end} text)
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

# <system> <gets> <trygets> <has> <edits>: a component's looks by entity
set(systems
    "Once 1 0 0 0"    # Three reads of one entity's component
    "Changed 2 0 0 1" # ...read again after a change of it
    "Own 2 0 0 0"     # ...and after the system's own, which the entity may be
    "Moved 4 0 0 0"   # The entity a local names changes
    "Tested 0 3 0 0"  # A test and the read it guards are one look
    "Guarded 0 1 0 0"
    "Listed 0 1 0 0"
    "Looped 2 0 0 1"  # Once before the loop's change, and once a round after it
    "Sides 2 0 0 2"
    "Before 2 0 0 1"
    "Called 1 0 0 0"
    "Acted 3 0 0 0"   # A called function changes it
    "Unsure 4 0 0 0"  # One side of a choice, which may not run
    "Picked 2 0 0 0"
    "Inside 3 0 0 1"  # An Edit of one entity that reads others
    "Left 3 0 0 2"    # ...after what a `break` left, too
    "Lines 3 0 0 3")  # An assignment's own line: read, then changed
foreach(line IN LISTS systems)
    string(REPLACE " " ";" parts "${line}")
    list(POP_FRONT parts name)
    system_body("${merged}" ${name} body)
    set(made "")
    foreach(look IN ITEMS get tryget has edit)
        string(REGEX MATCHALL "purr_(world_)?${look}_[A-Z][A-Za-z]*\\(" found "${body}")
        list(LENGTH found count)
        list(APPEND made ${count})
    endforeach()
    if(NOT made STREQUAL parts)
        message(FATAL_ERROR "${name} makes ${made} looks (gets;tryGets;has;edits), not ${parts}:\n${body}")
    endif()
endforeach()
system_body("${merged}" Placed body)
string(REGEX MATCHALL "purr_[a-z_]*local_to_world[a-z_]*\\(" found "${body}")
list(LENGTH found count)
if(NOT count EQUAL 2)
    message(FATAL_ERROR "Placed works out ${count} places, not 2: one before its entity moves and one after\n${body}")
endif()
string(REGEX MATCHALL "purr_mul_q\\(" found "${body}")
list(LENGTH found count)
if(NOT count EQUAL 2)
    message(FATAL_ERROR "Placed multiplies ${count} rotations, not 2: Math.Mul(a, b) once, and a * b\n${body}")
endif()
if(plain MATCHES "purr_same[0-9]+")
    message(FATAL_ERROR "the build with every read as it's written still makes some of them one")
endif()
list(LENGTH systems count)
message(STATUS "${count} systems look as often as they must")
