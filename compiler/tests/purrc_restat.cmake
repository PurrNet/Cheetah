# A purrc run that writes the C it wrote before compiles nothing, and one that changes only the game's identity
# compiles that alone. purrc leaves alone a file it would write the same (folder_write_kept), and Ninja's restat,
# which CMake gives every custom command, stops at an output whose time didn't move. The identity (what an edit of
# the compiler, the engine or what the simulation reads changes) is in <name>_identity.c and nowhere else.
#
# This makes a game in a project of its own that includes this checkout's cmake/Purr.cmake, its flags and its
# sanitizers, and links this build's engine; a host prints the identity the program has. It builds the program;
# saves the game's source again as it was and builds again: purrc runs and nothing is compiled or linked; builds a
# third time with `-d explain`: nothing to do, purrc not run again, and the dependencies its depfile gave Ninja as
# they were. Then purrc is rebuilt as from a compiler source with a comment edited (purrc_edited.mjs: the same
# program with another runtime identity), which writes the same C with a new identity: purrc runs, game_identity.c
# is the one file written and compiled, the program is linked again, and it says the new identity, the one purrc
# wrote. Last, a file the simulation reads is edited, which changes the identity and the pack: those two compile.
#
# cmake -DPURRC=<purrc> -DENGINE=<checkout> -DENGINE_LIB=<the engine's library> -DOUT=<folder> -DCC=<C compiler>
#       -DTOOLCHAIN=<toolchain file> -DMAKE_PROGRAM=<ninja> -DBUILD_TYPE=<configuration> -DSANITIZE=<ON|OFF>
#       -DNODE=<node> -DRUNTIME_HEADER=<purr_runtime_identity.h> -P purrc_restat.cmake
cmake_minimum_required(VERSION 3.25) # IN_LIST

# The runtime identity purrc was built with, from the header the build wrote it into (cmake/identity_hash.cmake)
file(STRINGS "${RUNTIME_HEADER}" RUNTIME REGEX "^#define PURR_SIMULATION_RUNTIME \"[0-9a-f]+\"$")
string(REGEX REPLACE "^#define PURR_SIMULATION_RUNTIME \"([0-9a-f]+)\"$" "\\1" RUNTIME "${RUNTIME}")

set(project "${OUT}/project")
set(build "${OUT}/build")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${project}")
# The game is built with a copy of purrc, which the compiler's edit replaces. It finds what it loads (a sanitized
# build's runtime) beside the purrc it's a copy of
get_filename_component(purrc_name "${PURRC}" NAME)
get_filename_component(purrc_dir "${PURRC}" DIRECTORY)
set(purrc "${OUT}/purrc/${purrc_name}")
file(MAKE_DIRECTORY "${OUT}/purrc")
file(COPY_FILE "${PURRC}" "${purrc}")
if(CMAKE_HOST_WIN32)
    set(ENV{PATH} "${purrc_dir};$ENV{PATH}")
endif()
string(CONCAT source "asset string rules = \"rules.txt\";\nscene Main { }\nsingleton Score { int total; }\n"
                     "system Step(mut Score score) { score.total = score.total + rules.length; }\n")
file(WRITE "${project}/game.purr" "${source}")
file(WRITE "${project}/rules.txt" "the rules of the game\n")
file(WRITE "${project}/host.c" "#include \"game.h\"
#include <stdio.h>
// The identity this program was linked with, as hex
int main(void)
{
    for (int i = 0; i < 32; i++) printf(\"%02x\", purr_game_simulation(&purr_game_api)[i]);
    printf(\"\\n\");
    return 0;
}
")
file(WRITE "${project}/CMakeLists.txt" "cmake_minimum_required(VERSION 3.25)
project(purrc_restat C)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY \"\${CMAKE_BINARY_DIR}/bin\")
set(PURR_SANITIZE ${SANITIZE})
# Purr.cmake finds the engine's own files under PROJECT_SOURCE_DIR.
set(PROJECT_SOURCE_DIR \"${ENGINE}\")
set(PURRC_PATH \"${purrc}\")
set(PURRC_DEPENDS \"${purrc}\")
include(\"${ENGINE}/cmake/Sanitizers.cmake\")
include(\"${ENGINE}/cmake/PurrFlags.cmake\")
include(\"${ENGINE}/cmake/Purr.cmake\")
set(PROJECT_SOURCE_DIR \"${project}\")
# The engine as this build made it, with the flags it was made with
add_library(purr STATIC IMPORTED)
set_target_properties(purr PROPERTIES IMPORTED_LOCATION \"${ENGINE_LIB}\"
    INTERFACE_INCLUDE_DIRECTORIES \"${ENGINE}/engine/include\" INTERFACE_LINK_LIBRARIES purr_flags)
purr_add_game(game SOURCES game.purr HOST host.c)
# A game that's the whole program, whose link takes its pack: only its purrc command is run here
add_library(purr_platform INTERFACE)
purr_add_game(whole SOURCES game.purr NAME game)
")

function(run out)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${ARGN} failed:\n${output}")
    endif()
    set(${out} "${output}" PARENT_SCOPE)
endfunction()

# What a build compiled, by the names of the files it compiled
function(compiled said out)
    string(REPLACE "\r" "" said "${said}")
    string(REGEX MATCHALL "Building C object [^\n]*" lines "${said}")
    set(names "")
    foreach(line IN LISTS lines)
        string(REGEX REPLACE "^.*/([^/]+)\\.c\\.(o|obj)$" "\\1" name "${line}")
        list(APPEND names "${name}")
    endforeach()
    list(SORT names)
    set(${out} "${names}" PARENT_SCOPE)
endfunction()

set(dir "${build}/purr/game")
set(times "game.c" "game.h" "game_identity.c" "game_pack.c")
function(stamp out)
    set(all "")
    foreach(name IN LISTS times)
        file(TIMESTAMP "${dir}/${name}" when "%Y-%m-%dT%H:%M:%S" UTC)
        list(APPEND all "${name}=${when}")
    endforeach()
    set(${out} "${all}" PARENT_SCOPE)
endfunction()

# The identity purrc wrote for the game, and the one its program says
function(identities written said)
    file(READ "${dir}/game_identity.c" text)
    if(NOT text MATCHES "#define PURR_SIMULATION_ID \"([0-9a-f]+)\"")
        message(FATAL_ERROR "game_identity.c names the identity:\n${text}")
    endif()
    set(${written} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    run(output "${build}/bin/game${CMAKE_EXECUTABLE_SUFFIX}")
    string(STRIP "${output}" output)
    set(${said} "${output}" PARENT_SCOPE)
endfunction()

run(said "${CMAKE_COMMAND}" -S "${project}" -B "${build}" -G Ninja "-DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN}"
    "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}" "-DCMAKE_C_COMPILER=${CC}" "-DCMAKE_BUILD_TYPE=${BUILD_TYPE}")
file(READ "${build}/build.ninja" ninja)
if(WIN32)
    set(CMAKE_EXECUTABLE_SUFFIX ".exe")
endif()

run(first "${CMAKE_COMMAND}" --build "${build}" --target game)
compiled("${first}" objects)
if(NOT first MATCHES "purrc game" OR NOT objects STREQUAL "game;game_identity;game_pack;host")
    message(FATAL_ERROR "the first build runs purrc and compiles the game's four files (${objects}):\n${first}")
endif()
identities(written said)
if(NOT said STREQUAL written)
    message(FATAL_ERROR "the program says the identity purrc wrote: ${said}, ${written}")
endif()
file(READ "${dir}/game.h" header)
file(READ "${dir}/game.c" code)
if(header MATCHES "${written}" OR code MATCHES "${written}" OR header MATCHES "PURR_SIMULATION_ID")
    message(FATAL_ERROR "the identity is in game_identity.c alone, not in game.h or game.c")
endif()
stamp(written_times)

# The source saved again as it was, a second later: purrc runs, writes nothing, and nothing is compiled or linked
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
file(WRITE "${project}/game.purr" "${source}")
run(second "${CMAKE_COMMAND}" --build "${build}" --target game)
if(NOT second MATCHES "purrc game")
    message(FATAL_ERROR "a source saved again runs purrc:\n${second}")
endif()
if(second MATCHES "Building C object" OR second MATCHES "Linking")
    message(FATAL_ERROR "purrc wrote the C it had written and it was compiled again: Ninja's restat stops only at an "
                        "output whose time didn't move, so a writer must leave a file it would write the same alone "
                        "(folder_write_kept)\n${second}")
endif()
stamp(kept_times)
if(NOT kept_times STREQUAL written_times)
    message(FATAL_ERROR "files were written again: ${written_times}, then ${kept_times}")
endif()

# ...and then there's nothing to do: the restat's record stands, as do the depfile's dependencies
run(third "${CMAKE_COMMAND}" --build "${build}" --target game -- -d explain)
if(NOT third MATCHES "no work to do" OR third MATCHES "purrc game")
    message(FATAL_ERROR "a third build has nothing to do:\n${third}")
endif()
file(RELATIVE_PATH relative "${build}" "${dir}/game.c")
run(deps "${MAKE_PROGRAM}" -C "${build}" -t deps "${relative}")
# Where CMake gives the command its depfile with no `deps = gcc` (Linux), Ninja reads the file at every build and
# keeps no record of it: then the file itself names the game's files
if(deps MATCHES "deps not found")
    file(READ "${dir}/game.d" deps)
    string(PREPEND deps "(VALID) ")
endif()
if(NOT deps MATCHES "\\(VALID\\)" OR NOT deps MATCHES "game\\.purr" OR NOT deps MATCHES "rules\\.txt")
    message(FATAL_ERROR "purrc's depfile gave Ninja the game's files, still valid:\n${deps}")
endif()

# Which of the game's files (`times`) kept their times from `was` to `is`, and which were written
function(moved was is kept_out written_out)
    set(kept "")
    set(written "")
    foreach(before IN LISTS was)
        string(REGEX REPLACE "=.*" "" name "${before}")
        if(before IN_LIST is)
            list(APPEND kept "${name}")
        else()
            list(APPEND written "${name}")
        endif()
    endforeach()
    set(${kept_out} "${kept}" PARENT_SCOPE)
    set(${written_out} "${written}" PARENT_SCOPE)
endfunction()

# purrc rebuilt from a compiler source with a comment edited: the game's identity changes and its C doesn't. The
# identity's file is written and compiled, nothing else of the game, and the program, linked again, says the new
# identity. (A stale identity in a program is the defect this rules out: the build stops at the files whose times
# didn't move, and the program must still have the identity purrc wrote)
if(NODE)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
    run(edited "${NODE}" "${CMAKE_CURRENT_LIST_DIR}/purrc_edited.mjs" "${PURRC}" "${purrc}" "${RUNTIME}")
    run(rebuilt "${CMAKE_COMMAND}" --build "${build}" --target game)
    compiled("${rebuilt}" objects)
    if(NOT rebuilt MATCHES "purrc game" OR NOT objects STREQUAL "game_identity" OR NOT rebuilt MATCHES "Linking")
        message(FATAL_ERROR "purrc rebuilt from an edited source writes the same C with a new identity: "
                            "game_identity.c alone is compiled, and the program linked (${objects}):\n${rebuilt}")
    endif()
    stamp(rebuilt_times)
    moved("${written_times}" "${rebuilt_times}" kept changed)
    if(NOT changed STREQUAL "game_identity.c")
        message(FATAL_ERROR "the files kept (${kept}) and written (${changed}): game_identity.c alone is written")
    endif()
    set(old "${said}")
    identities(written said)
    if(said STREQUAL old OR NOT said STREQUAL written)
        message(FATAL_ERROR "the program says the new identity: ${said} (before: ${old}, purrc's: ${written})")
    endif()
    set(written_times "${rebuilt_times}")
else()
    message(STATUS "no Node (PURR_NODE): purrc isn't rebuilt as from an edited source")
endif()

# A file the simulation reads, edited: the game's identity and its pack change, and its C doesn't. The identity's
# file and the pack's C are written and compiled, nothing else of the game, and the program says the new identity
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
file(WRITE "${project}/rules.txt" "other rules for the game\n")
run(fourth "${CMAKE_COMMAND}" --build "${build}" --target game)
compiled("${fourth}" objects)
if(NOT fourth MATCHES "purrc game" OR NOT objects STREQUAL "game_identity;game_pack" OR NOT fourth MATCHES "Linking")
    message(FATAL_ERROR "a new identity and pack with the same C compile game_identity.c and the pack's C alone, and "
                        "link (${objects}):\n${fourth}")
endif()
stamp(identity_times)
moved("${written_times}" "${identity_times}" kept changed)
if(NOT changed STREQUAL "game_identity.c;game_pack.c")
    message(FATAL_ERROR "the files kept (${kept}) and written (${changed}): game_identity.c and game_pack.c")
endif()
set(old "${said}")
identities(written said)
if(said STREQUAL old OR NOT said STREQUAL written)
    message(FATAL_ERROR "the program says the new identity: ${said} (before: ${old}, purrc's: ${written})")
endif()

# A game that's the whole program takes its pack as it links (copy_pack.cmake, its web page), which a pack that
# changed with C that didn't would never do: its link depends on the stamp run_purrc.cmake keeps of which pack
# there is, which moves when the pack does and only then
set(stamp "${build}/purr/whole/game_pack.stamp")
if(NOT ninja MATCHES "\nbuild [^\n]*C_EXECUTABLE_LINKER__whole[^\n]*game_pack\\.stamp")
    message(FATAL_ERROR "the program's link depends on its pack's stamp")
endif()
run(made "${CMAKE_COMMAND}" --build "${build}" --target "${stamp}")
file(READ "${stamp}" said)
file(TIMESTAMP "${stamp}" stamped "%Y-%m-%dT%H:%M:%S" UTC)
if(NOT said MATCHES "^[0-9]+ [0-9a-f]+$")
    message(FATAL_ERROR "the stamp says the pack's size and header: '${said}'")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
file(WRITE "${project}/game.purr" "${source}")
run(same "${CMAKE_COMMAND}" --build "${build}" --target "${stamp}")
file(TIMESTAMP "${stamp}" still "%Y-%m-%dT%H:%M:%S" UTC)
if(NOT same MATCHES "purrc whole" OR NOT still STREQUAL stamped)
    message(FATAL_ERROR "purrc ran and wrote the same pack: the stamp stays (${stamped}, then ${still})\n${same}")
endif()
file(WRITE "${project}/rules.txt" "the rules of the game, again\n")
run(other "${CMAKE_COMMAND}" --build "${build}" --target "${stamp}")
file(READ "${stamp}" now)
if(now STREQUAL said)
    message(FATAL_ERROR "another pack, another stamp: '${now}'")
endif()
message(STATUS "a purrc run that writes the same C compiles nothing, one with a new identity compiles that alone, "
               "and the program says the identity purrc wrote")
