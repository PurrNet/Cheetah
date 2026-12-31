# purr_add_game(<target> [SOURCES <file.purr|file.c|file.cpp>...] [HOST <file.c>...] [NAME <name>]
#               [TITLE <title>] [LAYOUT] [EMBED] [LIBRARY] [VISUALIZERS] [SPLIT_PLUMBING] [SPLIT_CODE] [ENGINE_DEV]
#               [WARNINGS <text>...]
#               [PACKAGES <Name> <file.purr>... [<Name> <file.purr>...]]
#               [DEFINES <SYMBOL>[=<value>]...] [SHELL <page.html>])
#
# Builds a Purr game as the program <target>. The game is every .purr file
# in the current source folder and its subfolders (new ones are picked up by
# the next build), or only the files listed after SOURCES. Its C files, which
# define its extern functions, compile with it: every .c file in the folder
# but the HOST ones, or the .c files listed after SOURCES. So do its C++
# files (.cpp, .cc and .cxx), with no C++ runtime (PURR_CPP_FLAGS).
#
# PACKAGES lists files of packages the game builds with, each package's after
# its name (which is its namespace): what isn't a .purr file is a name. They
# compile before the game's, in the order the packages are named, as purr
# builds a game with what its purr.packages lists. It's for tests of what
# packages do to a game: this doesn't read purr.packages, and a game with real
# packages builds with purr.
#
# DEFINES lists symbols the game's #if lines read as defined, as purr's
# --define does, each one SYMBOL or
# SYMBOL=value, which the game's define(SYMBOL, default) reads. DEBUG is
# defined in a Debug build (unless DEFINES names it: DEBUG=2 keeps its value),
# and PACKAGE_<NAME> for each package after PACKAGES.
#
# Without HOST, the game is the whole program, under the standard host (see
# platform/include/purr/run.h): a run with no window, of a number of frames
# or a script's, named TITLE, or the game's title setting, or <target>. On the
# web it's <target>.html, the page SHELL makes around it (see purr_web_page).
#
# With HOST, those C files are the program instead, for tests and custom hosts.
# They include the game's generated header, <name>.h (NAME defaults to
# <target>), and drive the game through its API. LAYOUT also
# describes the game's data layout, as purr run does for hot reloading
# (purr_game_layout, see engine/include/purr/layout.h). EMBED adds what
# another program needs to run it (purr_game_embed, purr/embed_game.h, which
# purr/run.h's table then has: PURR_HAS_EMBED is defined for the HOST files),
# and the layout with it. LIBRARY makes the HOST files and the game a shared
# library instead, as purr makes the builds an editor loads.
#
# VISUALIZERS writes how debuggers show the game's values beside its generated
# files, as purr's debug builds do: <name>.natvis, which a Windows program's
# .pdb carries, and <name>_lldb.py for LLDB (`command script import` it).
# The PURR_VISUALIZERS option gives every native game it.
#
# SPLIT_PLUMBING compiles the game's generated C as purr's debug builds do: the
# game's own code (<name>.c) with the target's flags, and the rest, the
# generated plumbing (<name>_plumbing.c), optimized (-O2).
# SPLIT_CODE partitions generated C into four stable files of code and one of its
# large constants (<name>_data.c), compiled/linked with ThinLTO.
# With SPLIT_PLUMBING it partitions the optimized plumbing and leaves game code debuggable.
# ENGINE_DEV compiles the game as Play in an engine's editor does: both of those, with the game's code optimized
# too, each source file's in a file of its own, and nothing linked with ThinLTO.
#
# The generated files land in the build tree and are regenerated whenever a
# .purr file or purrc changes. Every game is also listed in
# PURR_GAMES_MANIFEST, so editors know which files belong together.
#
# A game's assets (its `asset` declarations) are packed
# by purrc beside the generated files, <name>.pack, which the files they name
# regenerate too. A game that's the whole program gets it beside its program, as
# <target>.pack (purr/run.h loads it), and inside its web page. A
# HOST program gets it as C instead (<name>_pack.c: purr_game_pack and
# purr_game_pack_size), to hand purr_assets_load itself; a game with no assets
# has an empty one.
#
# purrc's warnings are errors here (cmake/run_purrc.cmake), as the compiler's
# are. WARNINGS lists the ones a game means to have, such as tests of what
# purrc generates for programs it warns about: each is part of a warning's
# text, and has to be there.

set(PURR_GAMES_MANIFEST "${PROJECT_SOURCE_DIR}/build/tools/games.txt")
set(PURR_RUN_PURRC "${CMAKE_CURRENT_LIST_DIR}/run_purrc.cmake")
# Build code: purrc compiles the program that runs a game's build code with the machine's
# own clang (the one the toolchain found, which a cross build's target flags don't reach) and the engine's sources.
if(PURR_CLANG)
    set(PURR_BUILD_CC "${PURR_CLANG}")
else()
    set(PURR_BUILD_CC "${CMAKE_C_COMPILER}")
endif()
get_filename_component(_purr_engine_dir "${CMAKE_CURRENT_LIST_DIR}/../engine" ABSOLUTE)
set(PURR_BUILD_CODE_FLAGS --build-cc "${PURR_BUILD_CC}" --build-include "${_purr_engine_dir}/include"
    --build-engine "${_purr_engine_dir}/src")

# A game's C++ is the language alone, as purr builds it (cpp_flags in
# compiler/cli/build.c): no standard library, exceptions or RTTI, since purr
# brings no C++ runtime. This project is C, so the C
# compiler compiles those files, and programs link as C: -x c++ and -std=c++20
# go over what CMake says for a C file, which comes before them.
set(PURR_CPP_FLAGS -x c++ -std=c++20 -nostdinc++ -fno-exceptions -fno-rtti -fno-threadsafe-statics)

# purr_web_page(<target> [SHELL <page.html>] [PACK <game.pack>])
#
# Web builds: makes <target>.html next to <target>.wasm, one self-contained
# page with the program and platform/web/purr.js inside, which opens straight
# from disk. SHELL is the page around it (default platform/web/shell.html;
# tests use platform/web/test_shell.html). PACK is the game's pack of assets
# (purr_add_game), which goes inside the page when there is one. Does nothing
# in native builds, so it can be called unconditionally. Here, beside
# purr_add_game, which pages the games it builds with it, so any folder's CMake
# can page a host of its own.
set(PURR_WEB_SHELL "${PROJECT_SOURCE_DIR}/platform/web/shell.html" CACHE INTERNAL "")
set(PURR_WEB_SCRIPT "${PROJECT_SOURCE_DIR}/platform/web/purr.js" CACHE INTERNAL "")
set(PURR_WEB_RELEASE_SCRIPT "${PROJECT_SOURCE_DIR}/platform/web/purr.release.js" CACHE INTERNAL "")
include("${PROJECT_SOURCE_DIR}/cmake/WebRuntime.cmake")
function(purr_web_page target)
    if(NOT PURR_WEB)
        return()
    endif()
    cmake_parse_arguments(ARG "" "SHELL;PACK" "" ${ARGN})
    if(ARG_SHELL)
        get_filename_component(shell "${ARG_SHELL}" ABSOLUTE)
    else()
        set(shell "${PURR_WEB_SHELL}")
    endif()
    set(release "$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>")
    set(script "$<IF:${release},${PURR_WEB_RELEASE_SCRIPT},${PURR_WEB_SCRIPT}>")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/cmake/web_page.mjs"
            "$<TARGET_FILE:${target}>" "${shell}" "${script}"
            "$<TARGET_FILE_DIR:${target}>/${target}.html" ${ARG_PACK} "$<${release}:--release>"
        COMMENT "Web page for ${target}"
        VERBATIM)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${shell}" "${PURR_WEB_SCRIPT}"
        "${PURR_WEB_RELEASE_SCRIPT}" "${PROJECT_SOURCE_DIR}/cmake/web_page.mjs")
endfunction()

function(purr_add_game target)
    cmake_parse_arguments(ARG "DEV;LAYOUT;EMBED;LIBRARY;SERVER;STRIP_SERVER_ASSETS;VISUALIZERS;STRIP_NAMES;SPLIT_PLUMBING;SPLIT_CODE;ENGINE_DEV;NO_LOOP_INDEXES;NO_CALL_MERGING;NO_CACHED;KEEP_TRANSFORMS;OBJECTS_STORED" "NAME;TITLE;SHELL;SCENE" "SOURCES;HOST;WARNINGS;PACKAGES;DEFINES" ${ARGN})
    if(ARG_SERVER AND (PURR_WEB OR PURR_ANDROID OR ARG_HOST OR ARG_LAYOUT))
        message(FATAL_ERROR "purr_add_game(${target} SERVER) is only for native desktop builds")
    endif()
    if(ARG_STRIP_SERVER_ASSETS AND NOT ARG_SERVER)
        message(FATAL_ERROR "STRIP_SERVER_ASSETS needs SERVER")
    endif()
    if("SOURCES" IN_LIST ARG_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "purr_add_game(${target}): list the game's .purr files after SOURCES, or leave "
                            "SOURCES out to use every .purr file in ${CMAKE_CURRENT_SOURCE_DIR} and its subfolders")
    endif()
    set(name "${target}")
    if(ARG_NAME)
        set(name "${ARG_NAME}")
    endif()
    # TITLE goes over the game's title setting; the target's name only stands in for it
    set(title_field "game_name")
    set(title "${target}")
    if(ARG_TITLE)
        set(title_field "title")
        set(title "${ARG_TITLE}")
    endif()

    set(sources "")
    set(c_sources "")
    if(ARG_SOURCES)
        foreach(file IN LISTS ARG_SOURCES)
            get_filename_component(path "${file}" ABSOLUTE)
            if(path MATCHES "\\.(c|cpp|cc|cxx)$")
                list(APPEND c_sources "${path}")
            else()
                list(APPEND sources "${path}")
            endif()
        endforeach()
        set(manifest_paths ${sources})
    else()
        # CONFIGURE_DEPENDS: every build checks for new or deleted files first.
        # Not in hidden folders, like .purr/ and .build/, where purr keeps what it makes.
        file(GLOB_RECURSE found CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.purr" "${CMAKE_CURRENT_SOURCE_DIR}/*.purrgraph"
            "${CMAKE_CURRENT_SOURCE_DIR}/*.purrbake" "${CMAKE_CURRENT_SOURCE_DIR}/*.tprefab")
        set(sources "")
        foreach(path IN LISTS found)
            file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}" "${path}")
            if(NOT relative MATCHES "(^|/)\\.")
                list(APPEND sources "${path}")
            endif()
        endforeach()
        if(NOT sources)
            message(FATAL_ERROR "purr_add_game(${target}): there are no .purr files in ${CMAKE_CURRENT_SOURCE_DIR} "
                                "or its subfolders. Add one, or list the game's files after SOURCES")
        endif()
        # Nor C, generated C included.
        file(GLOB_RECURSE found CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.cc" "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx")
        foreach(path IN LISTS found)
            file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}" "${path}")
            if(NOT relative MATCHES "(^|/)\\.")
                list(APPEND c_sources "${path}")
            endif()
        endforeach()
        foreach(file IN LISTS ARG_HOST)
            get_filename_component(path "${file}" ABSOLUTE)
            list(REMOVE_ITEM c_sources "${path}")
        endforeach()
        # The folder rather than its files, so editors see new files before the next build.
        set(manifest_paths "${CMAKE_CURRENT_SOURCE_DIR}/")
    endif()

    # The packages' files, as purrc's list says them: `--package <Name>`, then its files
    set(package_lines "")
    set(package_sources "")
    set(manifest_packages "")
    set(package "")
    foreach(item IN LISTS ARG_PACKAGES)
        if(item MATCHES "\\.(purr|purrgraph|purrbake|tprefab)$")
            if(package STREQUAL "")
                message(FATAL_ERROR "purr_add_game(${target}): name the package before its files, after PACKAGES")
            endif()
            get_filename_component(path "${item}" ABSOLUTE)
            list(APPEND package_lines "${path}")
            list(APPEND package_sources "${path}")
            list(APPEND manifest_packages "${path}\t${package}")
        else()
            set(package "${item}")
            list(APPEND package_lines "--package ${item}")
        endif()
    endforeach()

    foreach(path IN LISTS c_sources)
        if(path MATCHES "\\.(cpp|cc|cxx)$")
            set_source_files_properties("${path}" PROPERTIES LANGUAGE C COMPILE_OPTIONS "${PURR_CPP_FLAGS}")
        endif()
    endforeach()

    set(layout "")
    if(ARG_EMBED)
        set(layout --embed)
    elseif(ARG_LAYOUT)
        set(layout --layout)
    endif()
    # The symbols the game's #if lines read as defined: DEFINES', and DEBUG in a Debug build, as purr
    # defines it without --release, unless DEFINES says DEBUG itself (DEBUG=3 keeps its value)
    set(defines "")
    set(debug_said OFF)
    foreach(symbol IN LISTS ARG_DEFINES)
        list(APPEND defines --define "${symbol}")
        if(symbol MATCHES "^DEBUG(=|$)")
            set(debug_said ON)
        endif()
    endforeach()
    if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT debug_said)
        list(APPEND defines --define DEBUG)
    endif()

    set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}")
    set(out_c "${out_dir}/${name}.c")
    set(out_h "${out_dir}/${name}.h")
    set(out_pack "${out_dir}/${name}.pack")
    set(out_pack_c "${out_dir}/${name}_pack.c")
    # The simulation's identity, alone in its file: what an edit of the compiler or the engine changes where the
    # game's C doesn't, so that compiles this and nothing else
    set(out_identity "${out_dir}/${name}_identity.c")
    set(out_depfile "${out_dir}/${name}.d")
    set(split "")
    set(split_c "")
    if(ARG_SPLIT_PLUMBING)
        set(split --split-plumbing)
        set(split_c "${out_dir}/${name}_plumbing.c")
        set_source_files_properties("${split_c}" PROPERTIES COMPILE_OPTIONS -O2)
    endif()
    if(ARG_SPLIT_CODE)
        list(APPEND split --split-code)
        foreach(part _part1 _part2 _part3 _data)
            if(ARG_SPLIT_PLUMBING)
                list(APPEND split_c "${out_dir}/${name}_plumbing${part}.c")
                set_property(SOURCE "${out_dir}/${name}_plumbing${part}.c" APPEND PROPERTY COMPILE_OPTIONS -O2)
            else()
                list(APPEND split_c "${out_dir}/${name}${part}.c")
            endif()
        endforeach()
        set(thin_sources ${split_c})
        if(NOT ARG_SPLIT_PLUMBING)
            list(APPEND thin_sources "${out_c}")
        endif()
        set_property(SOURCE ${thin_sources} APPEND PROPERTY COMPILE_OPTIONS -flto=thin)
    endif()
    if(ARG_ENGINE_DEV)
        if(ARG_SPLIT_PLUMBING OR ARG_SPLIT_CODE)
            message(FATAL_ERROR "purr_add_game(${target}): ENGINE_DEV is SPLIT_PLUMBING and SPLIT_CODE already")
        endif()
        set(split --split-plumbing --code-optimized --split-code)
        foreach(part _lines _plumbing _plumbing_part1 _plumbing_part2 _plumbing_part3 _plumbing_data
                _plumbing_code1 _plumbing_code2 _plumbing_code3 _plumbing_code4)
            list(APPEND split_c "${out_dir}/${name}${part}.c")
        endforeach()
        set_source_files_properties(${split_c} PROPERTIES COMPILE_OPTIONS -O2)
    endif()
    # NO_LOOP_INDEXES: every loop goes through all of its rows, none through an index,
    # for tests and benchmarks that compare the two
    set(loop_indexes "")
    if(ARG_NO_LOOP_INDEXES)
        set(loop_indexes --no-loop-indexes)
    endif()
    # NO_CALL_MERGING: a pure function's repeated calls each run, as written; NO_CACHED: `cached` functions remember
    # nothing. For the tests that compare a game with and without
    if(ARG_NO_CALL_MERGING)
        list(APPEND loop_indexes --no-call-merging)
    endif()
    if(ARG_NO_CACHED)
        list(APPEND loop_indexes --no-cached)
    endif()
    # KEEP_TRANSFORMS: every Transform a prefab offers is kept, reached or not, for the test that
    # compares a game with and without
    if(ARG_KEEP_TRANSFORMS)
        list(APPEND loop_indexes --keep-transforms)
    endif()
    # OBJECTS_STORED: every object of the game's language is in the store, needed or not, for the test that compares
    if(ARG_OBJECTS_STORED)
        list(APPEND loop_indexes --objects-stored)
    endif()
    set(pack_c "")
    set(pack_outputs "")
    set(pack_stamp "")
    if(ARG_HOST)
        set(pack_c --pack-c)
        set(pack_outputs "${out_pack_c}")
    else()
        # The pack goes beside the program and into its page as it's linked (copy_pack.cmake, web_page.mjs). purrc
        # leaves alone a file it would write the same, so a pack that changed with C that didn't would be linked by
        # nothing: run_purrc.cmake keeps this stamp of which pack there is, written only when that changes, and the
        # program's link depends on it
        set(pack_stamp "${out_dir}/${name}_pack.stamp")
        set(pack_outputs "${pack_stamp}")
    endif()
    # The files its assets name: a change to one regenerates the pack. They're
    # found when the game is configured, as its .purr files are with no SOURCES.
    set(asset_files "")
    foreach(path IN LISTS sources package_sources)
        # A graph's assets, authored content's, and those of a file the build makes, are in purrc's depfile from the first build on
        if(path MATCHES "\\.(purrgraph|purrbake)$" OR NOT EXISTS "${path}")
            continue()
        endif()
        file(STRINGS "${path}" asset_lines REGEX "^asset ")
        foreach(line IN LISTS asset_lines)
            if(line MATCHES "= *\"([^\"]*)\"")
                set(asset_path "${CMAKE_MATCH_1}")
                if(NOT asset_path MATCHES "^https?://")
                    get_filename_component(asset_dir "${path}" DIRECTORY)
                    if(asset_path MATCHES "[*?]")
                        string(REGEX REPLACE "/[^/]*[*?].*$" "" asset_base "${asset_path}")
                        if(asset_base STREQUAL asset_path)
                            set(asset_base ".")
                        endif()
                        file(GLOB_RECURSE matched CONFIGURE_DEPENDS "${asset_dir}/${asset_base}/*")
                        list(APPEND asset_files ${matched})
                    else()
                        list(APPEND asset_files "${asset_dir}/${asset_path}")
                    endif()
                endif()
            endif()
        endforeach()
    endforeach()
    # The files themselves are in DEPENDS, but Ninja never runs a command
    # again because a dependency went away: a file deleted from a glob's
    # folder would stay packed. Their list, written only when it changes, is a
    # dependency too, so a file gone (CONFIGURE_DEPENDS globs configure again)
    # or added changes it and the pack is made again, as for the sources.
    set(asset_list "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}.assets")
    list(REMOVE_DUPLICATES asset_files)
    list(JOIN asset_files "\n" asset_lines)
    set(written "-")
    if(EXISTS "${asset_list}")
        file(READ "${asset_list}" written)
    endif()
    if(NOT written STREQUAL asset_lines)
        file(WRITE "${asset_list}" "${asset_lines}")
    endif()
    # The warnings it means to have, written only when they change, so purrc
    # runs again when they do.
    set(expected "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}.warnings")
    list(JOIN ARG_WARNINGS "\n" warnings)
    set(written "-")
    if(EXISTS "${expected}")
        file(READ "${expected}" written)
    endif()
    if(NOT written STREQUAL warnings)
        file(WRITE "${expected}" "${warnings}")
    endif()
    # The game's files go to purrc as a list in a file (@list), written only
    # when it changes: a big game's are more than a command line holds
    # (32,767 characters on Windows).
    set(listed "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}.sources")
    list(JOIN sources "\n" source_lines)
    if(package_lines)
        list(JOIN package_lines "\n" more_lines)
        string(APPEND source_lines "\n${more_lines}")
    endif()
    set(written "-")
    if(EXISTS "${listed}")
        file(READ "${listed}" written)
    endif()
    if(NOT written STREQUAL source_lines)
        file(WRITE "${listed}" "${source_lines}")
    endif()
    # Custom C and hosts may find assets by name through the C API, which
    # Purr expressions cannot describe. Keep their declarations, and layouts
    # used for reloading; prune only ordinary standalone optimized games.
    set(strip_assets OFF)
    set(server_flags)
    if(ARG_DEV) # A dev build: the game's `dev` declarations are in it
        list(APPEND server_flags --dev)
    endif()
    if(ARG_SCENE) # What it starts in, over its startScene: a name, or a scene with its fields, "Battle { side = 50 }"
        list(APPEND server_flags --scene "${ARG_SCENE}")
    endif()
    if(ARG_SERVER)
        list(APPEND server_flags --server)
        if(NOT c_sources OR ARG_STRIP_SERVER_ASSETS)
            list(APPEND server_flags --strip-server-assets)
        endif()
    endif()
    if(NOT ARG_HOST AND NOT c_sources AND NOT ARG_LAYOUT AND NOT ARG_EMBED)
        set(strip_assets "$<CONFIG:Release,RelWithDebInfo,MinSizeRel>")
    endif()
    set(strip_names OFF)
    # RelWithDebInfo and explicit visualizers are developer/profiling builds.
    if(NOT ARG_HOST AND NOT ARG_LAYOUT AND NOT ARG_EMBED AND NOT ARG_VISUALIZERS AND NOT PURR_VISUALIZERS)
        set(strip_names "$<CONFIG:Release,MinSizeRel>")
    endif()
    if(ARG_STRIP_NAMES)
        set(strip_names ON)
    endif()
    # VISUALIZERS: how debuggers show the game's values, <name>.natvis (in a Windows program's .pdb) and
    # <name>_lldb.py, as purr's debug builds have them (compiler/src/debug_views_codegen.inc)
    set(visualizers "")
    set(visualizer_outputs "")
    if((ARG_VISUALIZERS OR PURR_VISUALIZERS) AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
        set(visualizers --visualizers)
        set(visualizer_outputs "${out_dir}/${name}.natvis" "${out_dir}/${name}_lldb.py")
    endif()
    # CMake's Ninja depfile transformation drops Make escapes for '$' and '#'.
    # Give Ninja the compiler's correctly escaped file directly. Its output
    # target is relative to the top build directory, as Ninja's target is.
    set(purrc_out_dir "${out_dir}")
    set(purrc_working_dir "${CMAKE_CURRENT_BINARY_DIR}")
    set(paths_from "")
    cmake_policy(PUSH)
    if(CMAKE_GENERATOR MATCHES "^Ninja")
        # Until CMake preserves these escapes, NEW produces invalid dependencies.
        # Suppress only this workaround's policy deprecation, restoring the
        # caller's warning setting immediately afterward.
        set(purrc_warn_deprecated YES)
        if(DEFINED CMAKE_WARN_DEPRECATED)
            set(purrc_warn_deprecated "${CMAKE_WARN_DEPRECATED}")
        endif()
        set(CMAKE_WARN_DEPRECATED NO)
        cmake_policy(SET CMP0116 OLD)
        set(CMAKE_WARN_DEPRECATED "${purrc_warn_deprecated}")
        file(RELATIVE_PATH purrc_out_dir "${CMAKE_BINARY_DIR}" "${out_dir}")
        # The depfile too: Ninja's `depfile =` line takes the path unescaped, and a build folder with a '$' in it
        # broke it where CMake wrote the path whole (Linux)
        file(RELATIVE_PATH out_depfile "${CMAKE_BINARY_DIR}" "${out_depfile}")
        set(purrc_working_dir "${CMAKE_BINARY_DIR}")
        # A build with a compile cache (CMAKE_C_COMPILER_LAUNCHER): the game's C names its .purr
        # files by their path from the build folder, which Ninja compiles in, so every checkout's build of the game
        # writes the same C and one compile serves them all. Without one, absolute paths, as a debugger was given
        if(CMAKE_C_COMPILER_LAUNCHER)
            set(paths_from --paths-from "${CMAKE_BINARY_DIR}")
        endif()
    endif()
    add_custom_command(
        OUTPUT "${out_c}" "${out_h}" "${out_identity}" ${split_c} ${pack_outputs} ${visualizer_outputs}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${out_dir}"
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DEXPECTED=${expected}" "-DSTRIP_UNUSED_ASSETS=${strip_assets}" "-DSTRIP_NAMES=${strip_names}"
            "-DPACK=${out_pack}" "-DPACK_STAMP=${pack_stamp}" -P "${PURR_RUN_PURRC}"
            -- "@${listed}" -o "${purrc_out_dir}" --name "${name}" --depfile "${out_depfile}" ${layout} ${pack_c} ${defines} ${server_flags} ${visualizers}
               ${split} ${loop_indexes} ${paths_from} ${PURR_BUILD_CODE_FLAGS}
        DEPENDS ${PURRC_DEPENDS} ${sources} ${package_sources} ${asset_files} "${asset_list}" "${expected}" "${listed}" "${PURR_RUN_PURRC}"
        DEPFILE "${out_depfile}"
        WORKING_DIRECTORY "${purrc_working_dir}"
        COMMENT "purrc ${target}"
        VERBATIM)
    cmake_policy(POP)

    if(ARG_HOST)
        if(ARG_LIBRARY)
            add_library(${target} SHARED)
        else()
            add_executable(${target})
        endif()
        target_sources(${target} PRIVATE ${ARG_HOST} "${out_c}" "${out_identity}" ${split_c} "${out_h}" "${out_pack_c}" ${c_sources})
        if(ARG_EMBED)
            target_compile_definitions(${target} PRIVATE PURR_HAS_EMBED=1)
        endif()
        target_link_libraries(${target} PRIVATE purr)
    else()
        if(NOT TARGET purr_platform)
            message(FATAL_ERROR "purr_add_game(${target}): a game without HOST needs the platform layer. Set PURR_PLATFORM=ON and add "
                                "platform/ before this directory")
        endif()
        set(main "${out_dir}/main.c")
        if(ARG_SERVER)
            file(CONFIGURE OUTPUT "${main}" @ONLY CONTENT [[
// Generated by purr_add_game. Do not edit.
#include "@name@.h"
#include "purr/server_run.h"
int main(int argc, char **argv) { return purr_server_run(argc, argv, "@target@"); }
]])
        else()
        file(CONFIGURE OUTPUT "${main}" @ONLY CONTENT [[
// Generated by purr_add_game for @target@. Do not edit.
#include "@name@.h"
#include "purr/run.h"

int main(int argc, char **argv)
{
    purr_run(&(purr_run_desc){.@title_field@ = "@title@", .argc = argc, .argv = argv});
}
]])
        endif()
        add_executable(${target} "${main}" "${out_c}" "${out_identity}" ${split_c} "${out_h}" ${c_sources})
        if(ARG_SERVER AND ARG_DEV)
            target_compile_definitions(${target} PRIVATE PURR_SERVER_CONSOLE=1)
        endif()
        target_link_libraries(${target} PRIVATE purr_platform)
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${pack_stamp}") # Its pack changed (above)
        # Its assets beside it, as <target>.pack, when it has any (purr/run.h loads it)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" "-DFROM=${out_pack}" "-DTO=$<TARGET_FILE_DIR:${target}>/${target}.pack"
                -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/copy_pack.cmake"
            VERBATIM)
        if(ARG_SHELL)
            get_filename_component(shell "${ARG_SHELL}" ABSOLUTE)
            purr_web_page(${target} SHELL "${shell}" PACK "${out_pack}")
        else()
            purr_web_page(${target} PACK "${out_pack}")
        endif()
    endif()
    if(ARG_SPLIT_CODE)
        target_link_options(${target} PRIVATE -flto=thin)
        if(NOT APPLE AND NOT PURR_WEB)
            target_link_options(${target} PRIVATE -fuse-ld=lld)
        endif()
    endif()
    if(NOT ARG_HOST)
        # Keep profiling information in RelWithDebInfo. Shipped Release and
        # MinSizeRel executables also omit linker symbol/debug tables.
        if(PURR_WEB)
            target_link_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:LINKER:-s>")
        elseif(APPLE)
            target_link_options(${target} PRIVATE "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:LINKER:-dead_strip>"
                "$<$<CONFIG:Release,MinSizeRel>:LINKER:-S,-x,-no_exported_symbols>")
        elseif(WIN32 AND NOT MINGW)
            target_link_options(${target} PRIVATE "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:LINKER:/OPT:REF>")
        else()
            target_link_options(${target} PRIVATE "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:LINKER:--gc-sections>"
                "$<$<CONFIG:Release,MinSizeRel>:LINKER:-s>")
        endif()
    endif()
    target_include_directories(${target} PRIVATE "${out_dir}")
    if(visualizers)
        target_sources(${target} PRIVATE ${visualizer_outputs})
        # Every type the game declares: one only the generated plumbing names (a list's element, a map's
        # entry) would otherwise be left out with the plumbing's debug info, as purr's debug builds keep it;
        # and no columns, as generated C's would point into .purr lines at places that mean nothing there. Where
        # the build has debug info: a Release build has none, and clang refuses the flags there as unused
        target_compile_options(${target} PRIVATE
            "$<$<NOT:$<CONFIG:Release,MinSizeRel>>:-fno-eliminate-unused-debug-types;-gno-column-info>")
        if(MINGW)
            target_link_options(${target} PRIVATE "LINKER:-Xlink=-natvis:${out_dir}/${name}.natvis")
        elseif(WIN32)
            target_link_options(${target} PRIVATE "LINKER:/NATVIS:${out_dir}/${name}.natvis")
        endif()
        if(WIN32)
            # The .pdb takes it as the program links: views that changed with C that didn't link it again
            set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${out_dir}/${name}.natvis")
        endif()
    endif()
    if(ARG_SERVER)
        target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
        if(APPLE)
            target_link_options(${target} PRIVATE "LINKER:-dead_strip")
        elseif(WIN32 AND NOT MINGW)
            target_link_options(${target} PRIVATE "LINKER:/OPT:REF")
        else()
            target_link_options(${target} PRIVATE "LINKER:--gc-sections")
        endif()
    endif()

    # `cmake --build --preset <preset> --target <target>_schedule` prints which
    # systems can run at the same time, and why the others wait: the program
    # the target builds, so with its DEFINES, which can change stages' offsets
    add_custom_target(${target}_schedule
        COMMAND ${PURRC_COMMAND} "@${listed}" --schedule ${layout} --name "${name}" ${defines}
        DEPENDS ${PURRC_DEPENDS}
        VERBATIM
        USES_TERMINAL)

    foreach(path IN LISTS manifest_paths)
        set_property(GLOBAL APPEND PROPERTY PURR_GAME_LINES "${target}\t${path}")
    endforeach()
    foreach(line IN LISTS manifest_packages)
        set_property(GLOBAL APPEND PROPERTY PURR_GAME_LINES "${target}\t${line}")
    endforeach()
    get_property(scheduled GLOBAL PROPERTY PURR_GAMES_MANIFEST_SCHEDULED)
    if(NOT scheduled)
        set_property(GLOBAL PROPERTY PURR_GAMES_MANIFEST_SCHEDULED TRUE)
        cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL purr_write_games_manifest)
    endif()
endfunction()

# How the sanitize preset compiles the test games whose C is long: the optimizer takes half a minute to seven minutes
# over what the sanitizers put in it. Every other preset compiles them as it does the rest.
#   UNOPTIMIZED: games whose test takes seconds, with every check and no optimizing.
#   NO_POINTER_OVERFLOW: games whose test runs long and would run up to ten times as long unoptimized. They stay
#   optimized, without the check that takes up to half of that time. AddressSanitizer still finds what reads or
#   writes through such a pointer, and every other game and the engine keep the check.
function(purr_long_test_games)
    cmake_parse_arguments(ARG "" "" "UNOPTIMIZED;NO_POINTER_OVERFLOW" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "purr_long_test_games: list the games after UNOPTIMIZED or NO_POINTER_OVERFLOW")
    endif()
    if(NOT PURR_SANITIZE)
        return()
    endif()
    foreach(target IN LISTS ARG_UNOPTIMIZED ARG_NO_POINTER_OVERFLOW)
        if(NOT TARGET ${target}) # One that this build has no platform layer for
            continue()
        endif()
        set(option -O0)
        if(target IN_LIST ARG_NO_POINTER_OVERFLOW)
            set(option -fno-sanitize=pointer-overflow)
        endif()
        get_target_property(sources ${target} SOURCES)
        list(FILTER sources INCLUDE REGEX "/purr/${target}/[^/]+\\.c$")
        if(NOT sources)
            message(FATAL_ERROR "purr_long_test_games: ${target} has no C that purrc wrote")
        endif()
        set_property(SOURCE ${sources} APPEND PROPERTY COMPILE_OPTIONS ${option})
    endforeach()
endfunction()

# Lists every game and its files, one "<game>\t<path>" per line, once all the
# games are known. A path ending in '/' is a folder: every .purr file in it and
# its subfolders. A file of a package the game is built with (PACKAGES) has the
# package's name after it: "<game>\t<path>\t<package>". purrls reads it to
# analyze a game's files together.
function(purr_write_games_manifest)
    get_property(lines GLOBAL PROPERTY PURR_GAME_LINES)
    list(JOIN lines "\n" content)
    file(CONFIGURE OUTPUT "${PURR_GAMES_MANIFEST}" CONTENT "${content}\n" @ONLY)
endfunction()
