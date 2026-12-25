# A field a component no longer has. A Unity prefab's (Purr text named after the asset, as purr unity gives it) is
# left out, saying nothing, and the game builds: code that still uses the field is what fails. A .tprefab's is an
# error, as in text written by hand it's a mistake, and though a prefab's values are checked on their own and again
# at each Spawn of it, it's said once. Run with PURRC and OUT.
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}/out")
file(WRITE "${OUT}/game.purr" "scene Main { }\n"
     "component Spin { float speed = 1; }\n"
     "event(EarlySpawned) Go(with Main) { Spawn(Cube); Spawn(Cube); }\n"
     "system Turn(mut Spin spin) { spin.speed += 1; }\n")
set(prefab "prefab Cube\n{\n    Spin { speed = 2, test = 5 };\n}\n")

function(compile prefab_file expect_built times)
    file(WRITE "${OUT}/${prefab_file}" "${prefab}")
    execute_process(
        COMMAND "${PURRC}" "${OUT}/game.purr" "${OUT}/${prefab_file}" -o "${OUT}/out"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    file(REMOVE "${OUT}/${prefab_file}")
    if("${stdout}${stderr}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${stdout}${stderr}")
    endif()
    if(expect_built AND NOT result EQUAL 0)
        message(FATAL_ERROR "purrc refused a Unity prefab setting a field its component no longer has:\n${stderr}")
    elseif(NOT expect_built AND result EQUAL 0)
        message(FATAL_ERROR "purrc built a .tprefab setting a field its component hasn't")
    endif()
    string(REGEX MATCHALL "has no field 'test'" said "${stderr}")
    list(LENGTH said count)
    if(NOT count EQUAL times)
        message(FATAL_ERROR "${prefab_file}: it was said ${count} times, not ${times}:\n${stderr}")
    endif()
    set(stderr "${stderr}" PARENT_SCOPE)
endfunction()

compile(Cube.prefab TRUE 0)

compile(cube.tprefab FALSE 1)
string(FIND "${stderr}" "error: component 'Spin' has no field 'test'" found)
string(FIND "${stderr}" "in Unity" unity)
if(found EQUAL -1 OR NOT unity EQUAL -1)
    message(FATAL_ERROR "the .tprefab's error isn't the plain one:\n${stderr}")
endif()

# Compact numeric fields retain each occurrence's source position on failure.
string(REPEAT "// padding\n" 6200 padding)
set(prefab "prefab Cube {\n entity A { Spin { speed = true }; }\n entity B { Spin { speed = true }; }\n}\n${padding}")
compile(Cube.prefab FALSE 0)
string(REGEX MATCHALL "field 'speed' is float, not bool" wrong_type "${stderr}")
list(LENGTH wrong_type count)
if(NOT count EQUAL 2 OR NOT stderr MATCHES "Cube.prefab:2:" OR NOT stderr MATCHES "Cube.prefab:3:")
    message(FATAL_ERROR "expected the two original source locations:\n${stderr}")
endif()

# A component the game hasn't, which an object's PurrEntity lists (purr unity writes the list as the entity's
# components): said once, at the asset's text, with where it is fixed, Unity's Inspector. A .tprefab's says to
# declare it or take it out of the entity.
function(missing prefab_file expect)
    file(WRITE "${OUT}/${prefab_file}" "prefab Cube\n{\n    Spin;\n    Sail;\n}\n")
    execute_process(
        COMMAND "${PURRC}" "${OUT}/game.purr" "${OUT}/${prefab_file}" -o "${OUT}/out"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    file(REMOVE "${OUT}/${prefab_file}")
    if(result EQUAL 0)
        message(FATAL_ERROR "purrc built ${prefab_file}, whose entity has a component nothing declares")
    endif()
    string(REGEX MATCHALL "no component 'Sail' is declared" said "${stderr}")
    list(LENGTH said count)
    string(FIND "${stderr}" "${expect}" found)
    if(NOT count EQUAL 1 OR found EQUAL -1)
        message(FATAL_ERROR "${prefab_file}: not said once as `${expect}`:\n${stderr}")
    endif()
endfunction()
missing(Cube.prefab "error: no component 'Sail' is declared, but the PurrEntity on the asset's root object lists it")
missing(Cube.prefab "note: remove it from the PurrEntity's list in Unity's Inspector, or declare it in the game's code")
missing(cube.tprefab "error: no component 'Sail' is declared. Declare it ('component Sail { ... }'), or remove it from the entity")

# Input width and the cost of following nested references are independent.
set(prefab "prefab Part {\n")
foreach(i RANGE 1 1100)
    string(APPEND prefab "entity Child${i} { Spin; }\n")
endforeach()
string(APPEND prefab "}\nprefab Cube {\n")
foreach(i RANGE 1 14)
    string(APPEND prefab "entity Copy${i} : Part { }\n")
endforeach()
set(copies "${prefab}")
string(APPEND prefab "}\n")
compile(Cube.prefab TRUE 0)
compile(cube.tprefab TRUE 0)
# One diagnostic even with multiple spawn sites. 15 x 1,100 extra children.
set(prefab "${copies}entity Copy15 : Part { }\n}\n")
compile(cube.tprefab FALSE 0)
string(REGEX MATCHALL "nested prefabs add more than 16384 entities" said "${stderr}")
list(LENGTH said count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "the expansion limit was reported ${count} times:\n${stderr}")
endif()
