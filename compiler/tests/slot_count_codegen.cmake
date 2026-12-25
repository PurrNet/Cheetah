# Generated C reads the entity table's slot count through purr_entity_slots_used alone (purr/entity.h): a system's
# settling adds entities on another thread while other systems' rows run, so a plain read of the field is a data
# race wherever a row reads it. The games below have, between them,
# every place purrc writes that reads it; none may read the field itself.
#   cmake -DPURRC=<purrc> -DE2E=<compiler/tests/e2e> -DOUT=<work folder> -P slot_count_codegen.cmake
cmake_minimum_required(VERSION 3.25)
file(REMOVE_RECURSE "${OUT}")
# Each game, and the functions of its C that read the count
set(entity_of_parents_reads
    "purr_transform_chain(" "purr_hierarchy_destroy(" "purr_set_parent_now(" "purr_world_placed("
    "purr_attached *a = &l->purr_corrections_")
set(position_roots_hidden_reads
    "purr_client_visible_sibling(" "purr_client_hierarchy_needs_anchor(" "purr_client_parent_transform(")
set(changed_events_reads "purr_changes_begin(")
set(slot_count_shards_reads
    "purr_shard_put_tree(" "purr_shard_remove_tree(" "purr_shard_mark_tree(" "purr_shard_dying_tree("
    "purr_shard_in_tree(")
set(reads 0)
foreach(game entity_of_parents position_roots_hidden changed_events slot_count_shards)
    file(MAKE_DIRECTORY "${OUT}/${game}")
    execute_process(COMMAND "${PURRC}" "${E2E}/${game}.purr" -o "${OUT}/${game}" --name game
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purrc ${game}.purr (${code}): ${out}${err}")
    endif()
    file(GLOB written "${OUT}/${game}/*.c" "${OUT}/${game}/*.h")
    set(all "")
    foreach(file IN LISTS written)
        file(READ "${file}" text)
        string(APPEND all "${text}")
        string(FIND "${text}" "next_unused" at)
        if(NOT at EQUAL -1)
            math(EXPR from "${at} - 120")
            if(from LESS 0)
                set(from 0)
            endif()
            string(SUBSTRING "${text}" ${from} 240 around)
            message(FATAL_ERROR "${file} reads the entity table's slot count itself, not through "
                "purr_entity_slots_used (purr/entity.h):\n${around}")
        endif()
    endforeach()
    # The places are still there to check: each function that reads the count is written, and reads it so
    foreach(function IN LISTS ${game}_reads)
        string(FIND "${all}" "${function}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${game}'s C has no ${function} any more: give this check a game that has it")
        endif()
    endforeach()
    string(REGEX MATCHALL "purr_entity_slots_used\\(" found "${all}")
    list(LENGTH found count)
    list(LENGTH ${game}_reads functions)
    if(count LESS functions)
        message(FATAL_ERROR "${game}'s C reads the slot count ${count} times, in ${functions} functions that read it")
    endif()
    math(EXPR reads "${reads} + ${count}")
endforeach()
message(STATUS "no plain read of the slot count; ${reads} through purr_entity_slots_used")
