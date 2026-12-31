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

# Partial prediction (RANGE and OWNED) on the same 256 kinds of entity must stay driven by tables rather than
# emitting one block per kind in purr_game_near_same, purr_beyond_slot, purr_predict_select or purr_game_predict_far.
if(DEFINED PURRC AND DEFINED SOURCE AND DEFINED OUT)
    file(READ "${SOURCE}" base_src)
    string(REPLACE "component Unit\n{\n" "component Unit\n{\n    [Position] float3 at;\n" pred_src "${base_src}")
    if(pred_src STREQUAL base_src)
        message(FATAL_ERROR "many_kinds_codegen: failed to add [Position] to Unit in ${SOURCE}")
    endif()
    string(APPEND pred_src "\ninput Controls { float2 move; }\n"
        "component Hero { int steps; }\n"
        "event(PlayerJoined joined) Joins() { Spawn(Unit { id = 90000 }, Twin { }, Hero { }, Owner { player = joined.player }); }\n"
        "system Drive(Controls input, mut Unit unit, mut Hero hero, with Owner) { unit.at.x += input.move.x; hero.steps += 1; }\n")
    set(head_ALL "")
    set(head_RANGE "settings { predictionRange = 25; }\n")
    set(head_OWNED "settings { prediction = Prediction.Owned; }\n")
    foreach(mode IN ITEMS ALL RANGE OWNED)
        set(dir "${OUT}/${mode}")
        file(REMOVE_RECURSE "${dir}")
        file(MAKE_DIRECTORY "${dir}")
        set(purr_file "${dir}/game.purr")
        file(WRITE "${purr_file}" "${head_${mode}}${pred_src}")
        execute_process(
            COMMAND "${PURRC}" "${purr_file}" -o "${dir}" --name game
            RESULT_VARIABLE rc
            OUTPUT_VARIABLE out_log
            ERROR_VARIABLE err_log
        )
        if(NOT rc EQUAL 0)
            message(FATAL_ERROR "many_kinds_codegen: purrc failed for ${mode} (${rc}):\n${out_log}\n${err_log}")
        endif()
        file(GLOB c_files "${dir}/game*.c")
        set(bytes_${mode} 0)
        set(near_same_${mode} 0)
        foreach(file IN LISTS c_files)
            file(SIZE "${file}" sz)
            math(EXPR bytes_${mode} "${bytes_${mode}} + ${sz}")
            if(NOT mode STREQUAL "ALL")
                file(READ "${file}" txt)
                string(FIND "${txt}" "static bool purr_game_near_same(" ns_pos)
                if(NOT ns_pos EQUAL -1)
                    string(SUBSTRING "${txt}" ${ns_pos} -1 tail)
                    string(FIND "${tail}" "\n}\n" ns_end)
                    if(NOT ns_end EQUAL -1)
                        math(EXPR near_same_${mode} "${ns_end} + 3")
                    endif()
                endif()
            endif()
        endforeach()
    endforeach()
    foreach(mode IN ITEMS RANGE OWNED)
        math(EXPR added "${bytes_${mode}} - ${bytes_ALL}")
        # On c4eb6bb1f6 (per-kind near_same/beyond_slot/predict_select/predict_far): +3.90 MB (RANGE) / +3.64 MB (OWNED).
        # With tables: ~0.85 MB / ~0.84 MB (most of which is the separate per-kind purr_task_Wake/WakeTwin growth).
        if(added GREATER 1200000)
            message(FATAL_ERROR "many_kinds_codegen: ${mode} adds ${added} bytes of C over ALL for 256 kinds "
                "(ALL=${bytes_ALL}, ${mode}=${bytes_${mode}}), and should add under 1200000. "
                "Per-kind prediction code grew back: check ${OUT}/${mode}")
        endif()
        if(near_same_${mode} GREATER 100000)
            message(FATAL_ERROR "many_kinds_codegen: ${mode} purr_game_near_same is ${near_same_${mode}} bytes for 256 kinds, "
                "and should be under 100000 (table-driven in compiler/src/predict_far_codegen.inc)")
        endif()
    endforeach()
endif()
