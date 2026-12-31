# The generated code of a game with a few hundred kinds of entity has one loop for a system, whatever its kinds
# (e2e/many_kinds.purr, 256 of them): as a player's build and as Play in an engine's editor. A system that marked the
# rows its first test lets through had its loop written once for each kind: 16 MB of C here, and in a Unity project
# with 424 kinds a first Play that compiled for minutes.
#
#   cmake -DRELEASE=<folder of the release build's C> -DPLAY=<folder of the Play build's C> -P many_kinds_codegen.cmake
foreach(build IN ITEMS RELEASE PLAY)
    file(GLOB files "${${build}}/game*.c")
    if(NOT files)
        message(FATAL_ERROR "many_kinds_codegen: no generated C in ${build}='${${build}}'")
    endif()
    set(code "")
    set(bytes 0)
    foreach(file IN LISTS files)
        file(SIZE "${file}" size)
        math(EXPR bytes "${bytes} + ${size}")
        file(STRINGS "${file}" lines REGEX "purr_(rows|live)_[A-Z][A-Za-z]*_[0-9]+[(]purr_w|purr_live_[A-Z][A-Za-z]*_[0-9]+[(][(]purr_world")
        string(APPEND code "${lines}\n")
    endforeach()
    # 1.1 MB (release) and 1.3 MB (Play) when this was written, most of it tables with a line for each kind
    if(bytes GREATER 2500000)
        message(FATAL_ERROR "many_kinds_codegen: ${build} has ${bytes} bytes of C for 256 kinds of entity, and should have "
            "under 2500000. Something is written once for each kind that one loop over a table could do: look for the "
            "biggest functions in ${${build}}")
    endif()
    foreach(system IN ITEMS Mark Wake Name Heat Turn)
        string(REGEX MATCHALL "purr_live_${system}_[0-9]+[(][(]purr_world" marks "${code}")
        string(REGEX MATCHALL "purr_rows_${system}_[0-9]+[(]purr_w" calls "${code}")
        list(LENGTH marks mark_count)
        list(LENGTH calls call_count)
        if(mark_count LESS 1 OR mark_count GREATER 4)
            message(FATAL_ERROR "many_kinds_codegen: ${build}'s ${system} marks its rows in ${mark_count} places, and should in 1 to 4: "
                "one for its task and one for what goes before its tasks, for all kinds together")
        endif()
        if(call_count LESS 1 OR call_count GREATER 40)
            message(FATAL_ERROR "many_kinds_codegen: ${build}'s ${system} calls its loops in ${call_count} places for 256 kinds of "
                "entity, and should in 40 at most (sys_arch_table in compiler/src/codegen.c)")
        endif()
    endforeach()
endforeach()
