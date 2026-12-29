# What a build makes of the .purr components a Unity project's prefabs and scenes hold, where what purr keeps of how
# Unity saves them (Library/Purr/package/components.json, which is on each machine and not in source control) isn't of the
# game as it is: not there (a new clone), of the game before a pull, not readable. The first build has them as the next
# would, in the editor's build and a player's, and a build with it as it should be makes nothing twice. And the project's
# Packages/dev.purrnet.cheetah.generated, which is in source control, holds nothing of that, and is the same files
# whichever of those the build began with. The project is tests/unity_identities's, whose Unit.prefab and Level.unity hold
# a Cargo of its Game.purr.
#
#   cmake -DPURR=<an installed purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_components_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_identities/project/" DESTINATION "${WORK}/project")
set(project "${WORK}/project")
set(assets "${project}/Assets")
set(generated "${project}/Packages/dev.purrnet.cheetah.generated")
set(records "${project}/Library/Purr/package")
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

# The project's C# is the files it has in source control, each with the same text, and no other
function(as_committed what)
    file(GLOB_RECURSE there RELATIVE "${generated}" "${generated}/*")
    file(GLOB_RECURSE committed RELATIVE "${WORK}/committed" "${WORK}/committed/*")
    if(NOT there STREQUAL committed)
        message(FATAL_ERROR "${what}: the generated package holds\n${there}\nand not\n${committed}")
    endif()
    foreach(name IN LISTS committed)
        file(READ "${generated}/${name}" now)
        file(READ "${WORK}/committed/${name}" then)
        if(NOT now STREQUAL then)
            message(FATAL_ERROR "${what}: the generated package's ${name} is other text than it was:\n${now}")
        endif()
    endforeach()
endfunction()

set(all "mass = 4, tint = Color(1, 0, 0, 1)")

file(REMOVE_RECURSE "${generated}" "${records}")
build("a project purr never built" 0 --dev)
crates("a project purr never built" "${all}")
expect_looked("a project purr never built" TRUE)
file(COPY "${generated}/" DESTINATION "${WORK}/committed")
file(GLOB_RECURSE json RELATIVE "${generated}" "${generated}/*.json*")
if(NOT json STREQUAL "package.json")
    message(FATAL_ERROR "the generated package, which is in source control, holds ${json} and not package.json alone")
endif()
file(READ "${records}/components.json" whole)
file(READ "${records}/schema.json" schema)

# As it should be: the first build read the prefabs by what it then wrote, so there's nothing left for one more
build("nothing changed" 0 --dev)
crates("nothing changed" "${all}")
expect_looked("nothing changed" FALSE)
if(NOT said MATCHES "nothing changed since the last build")
    message(FATAL_ERROR "the build after the first, with nothing changed, built again:\n${said}")
endif()

# What purr kept there, with one of its files gone or not readable
foreach(file components.json schema.json)
    foreach(text "" "{")
        if(text)
            file(WRITE "${records}/${file}" "${text}")
        else()
            file(REMOVE "${records}/${file}")
        endif()
        set(what "a ${file} of '${text}'")
        build("${what}" 0 --dev)
        crates("${what}" "${all}")
        as_committed("${what}")
        file(READ "${records}/components.json" components_now)
        file(READ "${records}/schema.json" schema_now)
        if(NOT components_now STREQUAL whole OR NOT schema_now STREQUAL schema)
            message(FATAL_ERROR "${what}: the build left other records than the game's:\n${components_now}\n${schema_now}")
        endif()
    endforeach()
endforeach()

# A clone: the folder is there, and nothing of Library/Purr but what Unity's compile lowered. Then a project an older
# purr built, which kept both files in the folder, where Unity gave them a .meta: they go, and nothing else changes
file(GLOB library "${project}/Library/Purr/*")
list(FILTER library EXCLUDE REGEX "/csharp$")
file(REMOVE_RECURSE ${library} "${assets}/.purr")
build("a new clone" 0 --dev)
crates("a new clone" "${all}")
expect_looked("a new clone" TRUE)
as_committed("a new clone")
file(REMOVE_RECURSE "${records}")
foreach(file components schema)
    file(WRITE "${generated}/${file}.json" "{}\n")
    file(WRITE "${generated}/${file}.json.meta" "fileFormatVersion: 2\n")
endforeach()
build("a project an older purr built" 0 --dev)
crates("a project an older purr built" "${all}")
as_committed("a project an older purr built")

# ...and with an edit of the game's code alone
file(WRITE "${assets}/Game.purr" "${game}\nsystem Rust(mut Cargo cargo) { cargo.mass += 1; }\n")
build("an edit of the game's code" 0 --dev)
crates("an edit of the game's code" "${all}")
expect_looked("an edit of the game's code" FALSE)
file(WRITE "${assets}/Game.purr" "${game}")

# A pull that gives Cargo a tint, with the C# of it: what's kept here is of the game before
string(REPLACE "Color tint;" "" older "${game}")
if(older STREQUAL game)
    message(FATAL_ERROR "the fixture's Cargo has no `Color tint;` to be older without")
endif()
file(WRITE "${assets}/Game.purr" "${older}")
build("a field gone" 0 --dev)
crates("a field gone" "mass = 4")
file(WRITE "${assets}/Game.purr" "${game}")
file(REMOVE_RECURSE "${generated}")
file(COPY "${WORK}/committed/" DESTINATION "${generated}")
build("a pull" 0 --dev)
crates("a pull" "${all}")
expect_looked("a pull" TRUE)
as_committed("a pull")

# A component the game has no more, which its prefabs still hold: refused by name, again and again
file(WRITE "${assets}/Game.purr" "scene Main { }\n")
foreach(what "a component gone" "a component gone, again")
    build("${what}" 1 --dev)
    if(NOT said MATCHES "Unit.prefab[^\n]*no component 'Cargo' is declared")
        message(FATAL_ERROR "${what}: the build didn't say which prefab holds it:\n${said}")
    endif()
endforeach()
file(WRITE "${assets}/Game.purr" "${game}")

# A player's build, which never writes either
file(REMOVE_RECURSE "${generated}" "${records}")
build("a player's build of a new clone" 0 --release)
crates("a player's build of a new clone" "${all}")
foreach(folder "${generated}" "${records}")
    if(EXISTS "${folder}")
        message(FATAL_ERROR "a player's build wrote ${folder}")
    endif()
endforeach()

# No component of the game's in a prefab: nothing to look for
file(WRITE "${assets}/Unit.prefab" "${text}")
build("no component held" 0 --dev)
expect_looked("no component held" FALSE)
