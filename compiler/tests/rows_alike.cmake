# A system's loops are written once for all the kinds of entity that are alike to it (row_kind in
# compiler/src/codegen.c), and the C is what it is where each kind's are written anew (`--rows-apart`). Programs whose
# systems tell kinds apart by what they ask: an Owner, a sparse component, being under a Transform, and by the range
# of partial prediction; and with objects that are made in runs, of kinds that have objects and of ones that don't.
#
#   cmake -DPURRC=<purrc> -DPROGRAMS=<folder of the .purr files> -DOUT=<folder> -P rows_alike.cmake
set(compared 0)
foreach(program IN ITEMS rows input devices position_kept predict_rests predict_hierarchy_parity visibility_projection
                         visibility_inputs many_kinds guarded_rows objects_made_by_kind)
    file(READ "${PROGRAMS}/${program}.purr" source)
    foreach(mode IN ITEMS ALL RANGE)
        set(folder "${OUT}/${program}_${mode}")
        file(REMOVE_RECURSE "${folder}")
        set(settings "")
        if(mode STREQUAL "RANGE")
            set(settings "settings { predictionRange = 25; }\n")
        endif()
        file(WRITE "${folder}/${program}.purr" "${settings}${source}")
        set(refused 0)
        foreach(way IN ITEMS shared apart)
            set(flag "")
            if(way STREQUAL "apart")
                set(flag --rows-apart)
            endif()
            file(MAKE_DIRECTORY "${folder}/c") # One folder for both, as its name is in the C
            execute_process(COMMAND "${PURRC}" "${folder}/${program}.purr" -o "${folder}/c" --name game --embed ${flag}
                RESULT_VARIABLE code OUTPUT_VARIABLE said ERROR_VARIABLE said)
            if(NOT code EQUAL 0)
                math(EXPR refused "${refused} + 1")
            endif()
            file(RENAME "${folder}/c" "${folder}/${way}")
        endforeach()
        if(refused AND mode STREQUAL "RANGE" AND refused EQUAL 2) # (It has nothing with a position, or settings of its own)
            continue()
        elseif(refused)
            message(FATAL_ERROR "rows_alike: purrc fails for ${program} (${mode}):\n${said}")
        endif()
        file(GLOB files RELATIVE "${folder}/shared" "${folder}/shared/*")
        list(FIND files game.c at)
        if(at LESS 0)
            message(FATAL_ERROR "rows_alike: no C of ${program} (${mode}) in ${folder}/shared")
        endif()
        foreach(file IN LISTS files)
            execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${folder}/shared/${file}" "${folder}/apart/${file}"
                RESULT_VARIABLE differs)
            if(differs)
                message(FATAL_ERROR "rows_alike: ${program}'s ${file} (${mode}) is another one where each kind's loops are "
                    "written anew. A system's loops ask something of a kind of entity that row_kind in "
                    "compiler/src/codegen.c doesn't have: add it there")
            endif()
        endforeach()
        math(EXPR compared "${compared} + 1")
    endforeach()
endforeach()
if(compared LESS 15)
    message(FATAL_ERROR "rows_alike: only ${compared} programs were compared, and should be 15 or more")
endif()
message(STATUS "rows_alike: ${compared} programs, each the same")
