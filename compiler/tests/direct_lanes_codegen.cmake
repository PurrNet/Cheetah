# Direct-lane in-place systems emit lane-array signatures without an apart (_1) rows variant,
# while unsafe or compact SIMD systems stay on their gather/scatter path, and no rows function
# casts restrict read-only lane pointers through uintptr_t.
#
# cmake -DGAME_C=<generated game.c> -P direct_lanes_codegen.cmake
cmake_minimum_required(VERSION 3.25)
file(READ "${GAME_C}" code)

foreach(system IN ITEMS DirectScalarBoolEntity DirectWithQuery DirectWorldOther DirectBoolBeside)
    if(NOT code MATCHES "void purr_system_${system}\\(purr_world \\*purr_w, const purr_entity \\*restrict purr_ent, const uint32_t purr_i,")
        message(FATAL_ERROR "${system} did not emit direct-lane signature (system_direct_lanes)")
    endif()
    if(code MATCHES "void purr_rows_${system}_1\\(")
        message(FATAL_ERROR "${system} emitted an apart rows variant (_1) despite using direct lanes")
    endif()
endforeach()

foreach(system IN ITEMS RefuseQueryReadsMut RefuseWorldReadsMut RefuseWorldWritesRead RefuseWholeStructCopy RefuseCompactSimd RefuseUnconditional RefuseBoolMutArg)
    if(NOT code MATCHES "void purr_system_${system}\\(purr_world \\*purr_w, purr_entity purr_this,")
        message(FATAL_ERROR "${system} must NOT use direct-lane access (system_direct_lanes)")
    endif()
endforeach()

if(code MATCHES "\\(uint8_t \\*\\)\\(uintptr_t\\)purr_r")
    message(FATAL_ERROR "gen_rows_columns emitted uintptr_t cast on restrict lane pointer")
endif()

if(NOT code MATCHES "if \\(!purr_skip_Seed\\(w\\)\\) purr_run_serial_system\\(")
    message(FATAL_ERROR "direct serial dispatch did not inline purr_skip_Seed before purr_run_serial_system")
endif()

if(NOT code MATCHES "if \\(!purr_skip_SoloOnceSpawn\\(w\\)\\) purr_run_serial_system\\(")
    message(FATAL_ERROR "direct serial dispatch did not inline purr_skip_SoloOnceSpawn before purr_run_serial_system")
endif()

if(NOT code MATCHES "purr_guard_SoloOnceSpawn\\(")
    message(FATAL_ERROR "mut-singleton guarded per-entity system SoloOnceSpawn must retain its per-row guard")
endif()

if(NOT code MATCHES "purr_one_key")
    message(FATAL_ERROR "single-archetype canonical system SoloStep did not emit <= 1 row fast path")
endif()
