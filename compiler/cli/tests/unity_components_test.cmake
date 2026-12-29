# What a build makes of the .purr components a Unity project's prefabs and scenes hold, where the project's
# Packages/dev.purrnet.cheetah.generated, which says how Unity saves them, isn't of the game as it is: gone (a clone of a
# project that doesn't commit it), of an older game, left in the middle of a merge. The first build has them as the next
# would, in the editor's build and a player's, and a build with the folder as it should be makes nothing twice. The
# project is tests/unity_identities's, whose Unit.prefab and Level.unity hold a Cargo of its Game.purr.
#
#   cmake -DPURR=<an installed purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_components_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_identities/project/" DESTINATION "${WORK}/project")
set(project "${WORK}/project")
set(assets "${project}/Assets")
set(generated "${project}/Packages/dev.purrnet.cheetah.generated")
set(prefab "${project}/Library/Purr/prefabs/Assets/Unit.prefab.tprefab")
set(scene "${project}/Library/Purr/prefabs/Assets/Level.unity.tprefab")
# The script Unity has of Cargo is the one purr writes, by its GUID. The fixture's stands in for it
string(SHA256 script "purr component Cargo")
string(SUBSTRING "${script}" 0 32 script)
file(READ "${assets}/Unit.prefab" text)
string(REPLACE "22222222222222222222222222222222" "${script}" given "${text}")
if(given STREQUAL text)
    message(FATAL_ERROR "the fixture's Unit.prefab holds no Cargo to name by its real script")
endif()
file(WRITE "${assets}/Unit.prefab" "${given}")
file(READ "${assets}/Game.purr" game)

# One build, which has to end with `expected`; what it said in `said`, and whether it built the declarations first
function(build what expected)
    file(GLOB inner "${assets}/.purr/*/components")
    if(inner)
        file(REMOVE_RECURSE ${inner})
    endif()
    execute_process(COMMAND "${PURR}" unity Assets -o Library/Purr --assets Assets ${ARGN}
        WORKING_DIRECTORY "${project}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL expected)
        message(FATAL_ERROR "${what}: purr unity ended with ${code}, not ${expected}:\n${out}${err}")
    endif()
    file(GLOB inner "${assets}/.purr/*/components/components.json")
    set(said "${out}${err}" PARENT_SCOPE)
    if(inner)
        set(looked TRUE PARENT_SCOPE)
    else()
        set(looked FALSE PARENT_SCOPE)
    endif()
endfunction()

# The prefab and the scene the match has are given a Cargo of `fields`
function(crates what fields)
    foreach(file "${prefab}" "${scene}")
        file(READ "${file}" text)
        string(FIND "${text}" "Cargo { ${fields} };" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${what}: ${file} has no Cargo { ${fields} }:\n${text}")
        endif()
    endforeach()
endfunction()

function(expect_looked what expected)
    if(NOT looked STREQUAL expected)
        message(FATAL_ERROR "${what}: whether the declarations were built first is ${looked}, not ${expected}:\n${said}")
    endif()
endfunction()

set(all "mass = 4, tint = Color(1, 0, 0, 1)")

file(REMOVE_RECURSE "${generated}")
build("a clone without the folder" 0 --dev)
crates("a clone without the folder" "${all}")
expect_looked("a clone without the folder" TRUE)
file(COPY "${generated}/" DESTINATION "${WORK}/committed")
file(READ "${generated}/components.json" whole)

# As it should be: the first build read the prefabs by what it then wrote, so there's nothing left for one more
build("the folder of this game" 0 --dev)
crates("the folder of this game" "${all}")
expect_looked("the folder of this game" FALSE)
if(NOT said MATCHES "nothing changed since the last build")
    message(FATAL_ERROR "the build after the first, with nothing changed, built again:\n${said}")
endif()

# ...and with an edit of the game's code alone
file(WRITE "${assets}/Game.purr" "${game}\nsystem Rust(mut Cargo cargo) { cargo.mass += 1; }\n")
build("an edit of the game's code" 0 --dev)
crates("an edit of the game's code" "${all}")
expect_looked("an edit of the game's code" FALSE)
file(WRITE "${assets}/Game.purr" "${game}")

# A merge's marks, and a folder of the game before Cargo had a tint
file(WRITE "${generated}/components.json" "<<<<<<< HEAD\n${whole}")
build("a folder in the middle of a merge" 0 --dev)
crates("a folder in the middle of a merge" "${all}")
expect_looked("a folder in the middle of a merge" TRUE)
file(READ "${generated}/components.json" now)
if(NOT now STREQUAL whole)
    message(FATAL_ERROR "the build left components.json as the merge did:\n${now}")
endif()
string(REPLACE "Color tint;" "" older "${game}")
if(older STREQUAL game)
    message(FATAL_ERROR "the fixture's Cargo has no `Color tint;` to be older without")
endif()
file(WRITE "${assets}/Game.purr" "${older}")
build("a field gone" 0 --dev)
crates("a field gone" "mass = 4")
file(WRITE "${assets}/Game.purr" "${game}")
build("the folder of an older game" 0 --dev)
crates("the folder of an older game" "${all}")
expect_looked("the folder of an older game" TRUE)

# A component the game has no more, which its prefabs still hold: refused by name, again and again
file(WRITE "${assets}/Game.purr" "scene Main { }\n")
foreach(what "a component gone" "a component gone, again")
    build("${what}" 1 --dev)
    if(NOT said MATCHES "Unit.prefab[^\n]*no component 'Cargo' is declared")
        message(FATAL_ERROR "${what}: the build didn't say which prefab holds it:\n${said}")
    endif()
endforeach()
file(WRITE "${assets}/Game.purr" "${game}")

# A player's build, which never writes the folder
file(REMOVE_RECURSE "${generated}")
build("a player's build without the folder" 0 --release)
crates("a player's build without the folder" "${all}")
if(EXISTS "${generated}")
    message(FATAL_ERROR "a player's build wrote ${generated}")
endif()

# No component of the game's in a prefab: nothing to look for, with the folder or without
file(WRITE "${assets}/Unit.prefab" "${text}")
build("no component held" 0 --dev)
expect_looked("no component held" FALSE)
