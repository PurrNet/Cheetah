# The functions and structs a front end writes once for every call (UnityRotationOf, UnityRaycastHit) are in each
# assembly's Purr that uses them: two assemblies' are one where they read the same. What a script wrote twice, and
# helpers that differ, are still an error.
#
#   cmake -DPURRC=<purrc> -DWORK=<scratch folder> -P shared_helpers.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/out")
file(WRITE "${WORK}/Main.purr" "scene Main\n{\n}\n")
set(helper "struct UnityHit\n{\n    float distance;\n}\n\nfloat UnityTwice(float value)\n{\n    mut UnityHit hit = default;\n    hit.distance = value * 2;\n    return hit.distance;\n}\n")

# An assembly's Purr: its own seven lines, then `helper`, which its map says no line of C# wrote unless `written`
function(assembly name helper written)
    file(WRITE "${WORK}/Library/Purr/csharp/${name}.purr"
        "component ${name}\n{\n    float size;\n}\n\nsystem ${name}_Grow(mut ${name} it)\n{\n    it.size = UnityTwice(it.size);\n}\n\n${helper}")
    set(map "1\tAssets/${name}.cs\t3\t5\n")
    if(written)
        string(APPEND map "11\tAssets/${name}.cs\t9\t5\n16\tAssets/${name}.cs\t13\t5\n")
    else()
        string(APPEND map "11\t\t0\t0\n")
    endif()
    file(WRITE "${WORK}/Library/Purr/csharp/${name}.purr.map" "${map}")
endfunction()

# `clash`: the name purrc says is there twice, or "" where they build
function(build clash)
    execute_process(COMMAND "${PURRC}" Main.purr Library/Purr/csharp/One.purr Library/Purr/csharp/Two.purr -o "${WORK}/out"
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE said)
    if(clash AND (code EQUAL 0 OR NOT said MATCHES "${clash}"))
        message(FATAL_ERROR "purrc should have refused a second ${clash}, and said (${code}):\n${said}")
    elseif(NOT clash AND NOT code EQUAL 0)
        message(FATAL_ERROR "two assemblies that use the same helper don't build together:\n${said}")
    endif()
endfunction()

assembly(One "${helper}" FALSE)
assembly(Two "${helper}" FALSE)
build("")

string(REPLACE "* 2" "* 3" other "${helper}")
assembly(Two "${other}" FALSE)
build("UnityTwice")

# (the first one is said: the function is wrong again because of it)
assembly(Two "${helper}" TRUE)
build("UnityHit")
