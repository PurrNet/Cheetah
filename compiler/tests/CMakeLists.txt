# End-to-end tests: e2e/<name>.purr (or the SOURCES given) is transpiled and
# compiled together with e2e/<name>_test.c and the shared test harness, then run.
# WARNINGS are the ones purrc has to give, and PACKAGES the files of packages
# the game builds with, each after its package's name, as for purr_add_game.
# NO_TEST: the program is built and run by a test that holds it against another build of the same game (a `_same`
# test, which fails where either program fails its own checks), and isn't a test of its own: it would run twice.
function(purr_e2e_test name)
    cmake_parse_arguments(ARG "LAYOUT;NO_TEST" "" "SOURCES;WARNINGS;PACKAGES;DEFINES" ${ARGN})
    set(sources "e2e/${name}.purr")
    if(ARG_SOURCES)
        set(sources ${ARG_SOURCES})
    endif()
    set(target purrc_e2e_${name})
    set(layout)
    if(ARG_LAYOUT)
        set(layout LAYOUT)
    endif()
    purr_add_game(${target} ${layout} SOURCES ${sources} NAME game WARNINGS ${ARG_WARNINGS} PACKAGES ${ARG_PACKAGES} DEFINES ${ARG_DEFINES}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}_test.c")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(NOT ARG_NO_TEST)
        add_test(NAME ${target} COMMAND ${target})
    endif()
endfunction()

# purr_test_parallel_work(<target> <work>): a test's program whose ticks go to the pool past <work> of purrc's units
# rather than past the engine's PARALLEL_WORK (engine/src/jobs.c), so that a small world's systems run on threads
# side by side. The program compiles jobs.c itself, with PURR_TEST_PARALLEL_WORK, and that copy is the one it links:
# the library's defines nothing it lacks, so nothing pulls it in. For a test's program alone, never a game's
function(purr_test_parallel_work target work)
    target_sources(${target} PRIVATE "${PROJECT_SOURCE_DIR}/engine/src/jobs.c")
    target_compile_definitions(${target} PRIVATE PURR_TEST_PARALLEL_WORK=${work})
endfunction()

# purr_test_object_runs(<target> <work>): ...and whose systems that make objects go in runs on threads (purr/store.h) past
# <work> of them. What goes at their end does too, from two objects on
function(purr_test_object_runs target work)
    purr_test_parallel_work(${target} 1u)
    target_sources(${target} PRIVATE "${PROJECT_SOURCE_DIR}/engine/src/store.c")
    target_compile_definitions(${target} PRIVATE PURR_TEST_PIECE_WORK=1u PURR_OBJECT_RUNS_WORK=${work} PURR_OBJECTS_GONE_RUNS=2u PURR_OBJECTS_GONE_COST=100000u)
endfunction()

purr_e2e_test(asset_sharing SOURCES e2e/asset_sharing.purr e2e/asset_sharing_c.c)
purr_e2e_test(hosting)
purr_e2e_test(scene_preparation)
purr_e2e_test(scene_preparation_visibility)
purr_e2e_test(scene_preparation_empty)
purr_e2e_test(scene_preparation_assets)
purr_add_game(purrc_e2e_scene_readiness SOURCES e2e/scene_preparation_empty.purr NAME game DEFINES READINESS_ONLY
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/scene_preparation_empty_test.c")
target_include_directories(purrc_e2e_scene_readiness PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_scene_readiness COMMAND purrc_e2e_scene_readiness)
purr_e2e_test(move_clamp)
purr_e2e_test(entity_order)
purr_e2e_test(map_iteration)
purr_e2e_test(structural)
purr_e2e_test(reach)
purr_e2e_test(sparse)
purr_e2e_test(tag_moves) # Toggled tags move entities between archetypes; [Sparse] ones stay presence bits
purr_e2e_test(tag_fallback) # Tags that would pass the archetype limit become presence bits
purr_e2e_test(loop_kinds) # Loops over many kinds of entity share one body: the rows, their order and what is changed in them
add_test(NAME purrc_archetype_tables_codegen
    COMMAND "${CMAKE_COMMAND}"
        "-DTAG_MOVES_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_tag_moves/game.c"
        "-DKEPT_LANES_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_kept_lanes/game.c"
        "-DTAG_FALLBACK_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_tag_fallback/game.c"
        "-DLOOP_KINDS_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_loop_kinds/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/archetype_tables_codegen.cmake")
if(TARGET purrc) # (A build with a purrc made elsewhere has none)
    add_test(NAME purrc_nested_calls
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=$<TARGET_FILE:purrc>" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/nested_calls"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/nested_calls.cmake")
    if(PURR_NODE)
        add_test(NAME purrc_constant_reads # Which constants a game only reads (compiler/src/constant_reads.h), and that none is named unseen
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/constant_reads.mjs" --purrc "$<TARGET_FILE:purrc>")
        set_tests_properties(purrc_constant_reads PROPERTIES PROCESSORS 4 TIMEOUT 300)
        add_test(NAME purrc_stays # Which lists never leave the code that made them (compiler/src/stays.h), and that no name of one is unseen
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/stays.mjs" --purrc "$<TARGET_FILE:purrc>")
        set_tests_properties(purrc_stays PROPERTIES PROCESSORS 4 TIMEOUT 300)
    endif()
endif()
purr_e2e_test(changes_reached) # An Add, a Remove and a SetParent in a function, by what its calls hand it: the kinds of entity it can make
target_compile_definitions(purrc_e2e_changes_reached PRIVATE PURR_PARENT_CHECKS=1)
purr_e2e_test(remove_unadded) # A Remove of a component no entity can have compiles (no unused world in its C) and does nothing
purr_e2e_test(rows) # A system's loop over a chunk's rows: pages shared with a snapshot or not, rows left out, chunks in pieces
purr_e2e_test(sparse_rows) # Mixed sparse/scene filters preserve row order, block bounds and snapshot writes
purr_e2e_test(sparse_masks) # Rare sparse intersections preserve short allocations, mask/chunk/piece tails and snapshots
add_test(NAME purrc_sparse_masks_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_sparse_masks/game.c"
        "-DSCENE_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_sparse_rows/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/sparse_masks_codegen.cmake")
purr_e2e_test(sparse_search) # A search for each entity of a system that keeps which of them pass its filter
purr_test_parallel_work(purrc_e2e_sparse_search 1u)
purr_e2e_test(sparse_cache) # Cached sparse selections invalidate after deferred structural changes and world restores
set(PURR_SPARSE_CACHE_DIR "${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_sparse_cache")
# The private tests include generated game.c in their one test translation
# unit so they can inspect cache keys without adding a generated/public API.
add_executable(purrc_sparse_cache_private e2e/sparse_cache_private.c
    "${PURR_SPARSE_CACHE_DIR}/game_pack.c" "${PURR_SPARSE_CACHE_DIR}/game_identity.c" "${PROJECT_SOURCE_DIR}/tests/test_main.c")
add_dependencies(purrc_sparse_cache_private purrc_e2e_sparse_cache)
target_include_directories(purrc_sparse_cache_private PRIVATE "${PURR_SPARSE_CACHE_DIR}" "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purrc_sparse_cache_private PRIVATE purr)
add_test(NAME purrc_sparse_cache_private COMMAND purrc_sparse_cache_private)
add_test(NAME purrc_sparse_cache_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${PURR_SPARSE_CACHE_DIR}/game.c" "-DGAME_H=${PURR_SPARSE_CACHE_DIR}/game.h"
        "-DREAD_LANES_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_match_clock_kept/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/sparse_cache_codegen.cmake")
purr_e2e_test(wide_lanes) # Lanes a system can't write past 64; text passed whole to a helper that changes none of it
add_test(NAME purrc_wide_lanes_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_wide_lanes/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/wide_lanes_codegen.cmake")
purr_e2e_test(row_blocks) # Loops that put a wide component's rows back sixteen at a time, against ones that go a row at a time
add_test(NAME purrc_row_blocks_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_blocks/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_blocks_codegen.cmake")
purr_e2e_test(row_edits) # Edits of the row in a list's loop, in another Edit's block and in a query within: each finds the row as it is
purr_e2e_test(row_blocks_cond) # Loops with a conditional observation or break still write in blocks, flushing only on the taken path
add_test(NAME purrc_row_blocks_cond_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_blocks_cond/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_blocks_cond_codegen.cmake")
purr_e2e_test(row_get) # world.Get<T>(row.entity) reads the query row's lanes or just-closed Edit directly
add_test(NAME purrc_row_get_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_get/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_get_codegen.cmake")
purr_e2e_test(inplace_elem) # mut var a = list[i]; ... list[i] = a; updates flat list elements in place when sound
add_test(NAME purrc_inplace_elem_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_inplace_elem/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/inplace_elem_codegen.cmake")
purr_e2e_test(flat_equal_groups) # Flat loop views share one length check for lists indexed by the same variable
add_test(NAME purrc_flat_equal_groups_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_flat_equal_groups/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/flat_equal_groups_codegen.cmake")
purr_e2e_test(tag_search) # Loops over queries that bind nothing, over many archetypes
add_test(NAME purrc_tag_search_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_tag_search/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tag_search_codegen.cmake")
purr_e2e_test(kept_lanes) # Systems in entity order find a chunk's lanes once for the chunk, over two archetypes and several chunks
purr_e2e_test(row_lanes) # Rows copy the lanes their system reads or writes, after its leading tests; views make their rows when named
add_test(NAME purrc_row_lanes_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_lanes/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_lanes_codegen.cmake")
# ...and as a debugger's build has them (purr's debug builds, SPLIT_PLUMBING): rows copied whole, a wide component's
# columns from a loop, and its lanes handed to the rows functions as arrays
foreach(wide kept_lanes wide_lanes row_lanes row_blocks row_blocks_cond row_get)
    purr_add_game(purrc_e2e_${wide}_debug SPLIT_PLUMBING SOURCES e2e/${wide}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/${wide}_test.c)
    target_include_directories(purrc_e2e_${wide}_debug PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${wide}_debug COMMAND purrc_e2e_${wide}_debug)
endforeach()
# ...and as Play in an engine's editor has them (ENGINE_DEV): a wide component's columns from a loop, of rows copied in part
foreach(wide kept_lanes wide_lanes row_lanes row_blocks row_blocks_cond row_get)
    purr_add_game(purrc_e2e_${wide}_play ENGINE_DEV SOURCES e2e/${wide}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/${wide}_test.c)
    target_include_directories(purrc_e2e_${wide}_play PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${wide}_play COMMAND purrc_e2e_${wide}_play)
endforeach()
purr_e2e_test(view_reads) # Views copy and blend only the lanes they read; helpers read other singletons' lists uncopied
add_test(NAME purrc_view_reads_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_view_reads/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/view_reads_codegen.cmake")
add_test(NAME purrc_reads_some_codegen
    COMMAND "${CMAKE_COMMAND}"
        "-DNO_VIEWS_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_rows/game.c"
        "-DWITH_VIEWS_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_view_reads/game.c"
        "-DPURRC=${PURRC_PATH}"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/reads_some_codegen"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/reads_some_codegen.cmake")
purr_e2e_test(view_guard) # A per-entity view's tests of local state run before its rows are copied
add_test(NAME purrc_view_guard_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_view_guard/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/view_guard_codegen.cmake")
purr_e2e_test(destroy_rows) # Pure updates and deferred self-destroys preserve math, order, handles and snapshots
add_test(NAME purrc_destroy_rows_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_destroy_rows/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/destroy_rows_codegen.cmake")
purr_e2e_test(direct_lanes) # Direct-lane in-place systems match across snapshots, rollback and threads
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_direct_lanes PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_direct_lanes PRIVATE PURR_DIRECT_LANES_THREADS=1)
endif()
add_test(NAME purrc_direct_lanes_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_direct_lanes/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/direct_lanes_codegen.cmake")
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_rows PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_rows PRIVATE PURR_ROWS_THREADS=1)
endif()
purr_e2e_test(world) # Other entities' components through the World
purr_e2e_test(component_loads) # Fixed-size entity loads preserve full layouts, current pages and absence on both worlds
add_test(NAME purrc_component_loads_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_component_loads/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/component_loads_codegen.cmake")
purr_e2e_test(world_set_own) # ...and this entity's own, beside a parameter that reads it

purr_e2e_test(world_set_read) # Read parameters follow preceding cross-entity Set writes and snapshot page replacement
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_set_read PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_set_read PRIVATE PURR_SET_READ_THREADS=1)
endif()
purr_e2e_test(world_set_mut) # Self Set replaces active mutable bindings through helper chains and task resumes
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_set_mut PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_set_mut PRIVATE PURR_SET_MUT_THREADS=1)
endif()
purr_e2e_test(world_get_held) # A Get, a TryGet and where an entity is, of one whose component the running code has changed: its copy
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_get_held PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_get_held PRIVATE PURR_GET_HELD_THREADS=1)
endif()
purr_e2e_test(world_rows_held # A loop over a query, whose rows are what the running code has just changed of its own entity's component
    WARNINGS "system 'Haunts' never runs" "event handler 'Spooked' never runs" "event handler 'Fades' never runs")
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_rows_held PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_rows_held PRIVATE PURR_ROWS_HELD_THREADS=1)
endif()
# Edits, systems, handlers, queries, views and a prefab of components that no entity ever has. Also as an engine's build has it
foreach(name unstored unstored_embed)
    set(embed)
    if(name STREQUAL "unstored_embed")
        set(embed EMBED)
    endif()
    purr_add_game(purrc_e2e_${name} ${embed} SOURCES e2e/unstored.purr NAME game
        WARNINGS "system 'Steps' never runs: no entity matches its parameters"
            "system 'Hands' never runs: no entity matches its parameters"
            "system 'Packs' never runs: no entity matches its parameters"
            "view 'Draw' never runs: no entity matches its parameters"
            "view 'Confirms' never runs: no entity matches its parameters"
            "event handler 'WhenPoked' never runs: no entity matches its parameters"
            "event handler 'Slowly' never runs: no entity matches its parameters"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/unstored_test.c")
    target_include_directories(purrc_e2e_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${name} COMMAND purrc_e2e_${name})
endforeach()
purr_e2e_test(world_edit) # world.Edit<T>(e, name) { ... }: in place, put back however the block is left; Get/Set's results
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_edit PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_edit PRIVATE PURR_EDIT_THREADS=1)
endif()
purr_e2e_test(world_functions) # ...and through functions and methods the World is passed on to
# Entity<T>: the handle, and no entity to what reads it through the reference once its entity has no T
purr_e2e_test(entity_of)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_entity_of PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_entity_of PRIVATE PURR_ENTITY_OF_THREADS=1)
endif()
# SetParent through Entity<T> children and parents where systems read `position`: the links are the ones purrc reckoned
purr_e2e_test(entity_of_parents)
# What a game reads through an Entity<T> is the same with every offered Transform kept: an entity with no T is no
# entity through the reference, which is what lets purrc make it without the Transform no such reference can read
purr_e2e_test(entity_of_kept)
purr_add_game(purrc_e2e_entity_of_kept_all KEEP_TRANSFORMS SOURCES e2e/entity_of_kept.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/entity_of_kept_test.c")
target_include_directories(purrc_e2e_entity_of_kept_all PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_entity_of_kept_all PRIVATE PURR_ENTITY_OF_KEPT_ALL=1)
add_test(NAME purrc_e2e_entity_of_kept_all COMMAND purrc_e2e_entity_of_kept_all)
# A prefab as a value: a Prefab<T> a command chose is what Spawn makes, and one past its set makes nothing
purr_e2e_test(prefab_value)
# ...and in a game with no prefab it can name: it makes nothing, and its components are checked and passed
purr_e2e_test(prefab_value_none)
purr_e2e_test(prefab_if_present)
purr_e2e_test(prefab_value_alias)
# Data rows read through a value of their type, and the same game written by hand as an enum and functions: one hash
set(PURR_DATA_ROWS_HASH 234471794609232356ull)
purr_e2e_test(data_rows)
target_compile_definitions(purrc_e2e_data_rows PRIVATE DATA_ROWS_HASH=${PURR_DATA_ROWS_HASH})
purr_add_game(purrc_e2e_data_rows_twin SOURCES e2e/data_rows_twin.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/data_rows_test.c")
target_include_directories(purrc_e2e_data_rows_twin PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_data_rows_twin PRIVATE DATA_ROWS_HASH=${PURR_DATA_ROWS_HASH})
add_test(NAME purrc_e2e_data_rows_twin COMMAND purrc_e2e_data_rows_twin)
# A row's list of plain values read element by element, with no list made
purr_e2e_test(data_row_lists)
purr_e2e_test(data_rows_ahead)
# Code as deep as generated code comes: 400 'else if' branches, and a sum of 300 parts
set(deep_chain "")
foreach(branch RANGE 399)
    string(APPEND deep_chain "if (k == ${branch}) { return ${branch}; }\n    else ")
endforeach()
string(REPEAT "one + " 299 deep_sum)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/deep_code/game.purr" CONTENT "scene Main { }
singleton Took { int first; int last; int none; int sum; }
int Take(int k)
{
    ${deep_chain}{ return -1; }
}
int Sum(int one) { return ${deep_sum}one; }
event(EarlySpawned) Go(with Main, mut Took took)
{
    took.first = Take(7);
    took.last = Take(399);
    took.none = Take(400);
    took.sum = Sum(1);
}
" @ONLY)
purr_e2e_test(deep_code SOURCES "${CMAKE_CURRENT_BINARY_DIR}/deep_code/game.purr")
# A flags enum: an input's and a command's value is any of its members together, held to the bits they have
purr_e2e_test(flags)
purr_e2e_test(properties)
purr_e2e_test(transforms) # Shared component placement, checked parenting and hierarchy state
# Where an entity is, asked for alone: the bits its matrix has, with no matrix made for it
purr_e2e_test(world_points)
add_test(NAME purrc_world_points_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_world_points/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/world_points_codegen.cmake")
purr_e2e_test(children) # What is under an entity, in the order its children were given their parent
purr_e2e_test(parent_refused) # A SetParent the match can't do: said once as an error, and nothing changes
purr_e2e_test(destroy_alone) # What is under an entity as it is destroyed: who has the component stays, where it is
# Whether an entity is there (world.Exists), of one spawned in the same tick by a row on a thread too
purr_e2e_test(exists)
purr_test_parallel_work(purrc_e2e_exists 1u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_exists PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_exists PRIVATE PURR_EXISTS_THREADS=1)
endif()
# Code reads and changes what it has just spawned, for the rest of its run (compiler/src/made.h), on a thread too
purr_e2e_test(made)
purr_test_parallel_work(purrc_e2e_made 1u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_made PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_made PRIVATE PURR_MADE_THREADS=1)
endif()
# ...and the components it has just added
purr_e2e_test(added)
purr_test_parallel_work(purrc_e2e_added 1u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_added PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_added PRIVATE PURR_ADDED_THREADS=1)
endif()
# ...in random runs held against a model, and what such runs see above and under what they move
purr_e2e_test(added_random)
purr_e2e_test(under_random)
purr_e2e_test(parent_made) # ...and that a parent it has just spawned is one it can read and change
purr_e2e_test(position_made) # ...with everything under it where it is then
# ...in loops over a query's rows, which still go at once on the tick's threads
purr_e2e_test(added_rows)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_added_rows PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_added_rows PRIVATE PURR_ADDED_ROWS_THREADS=1)
endif()
# Transform.position reads its entity's ancestors' Transform: the schedule counts it, and the world on threads is one thread's
purr_e2e_test(position_roots SOURCES e2e/position_roots.purr e2e/position_roots.tprefab)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_roots PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_roots PRIVATE PURR_POSITION_ROOTS_THREADS=1)
endif()
purr_e2e_test(position_roots_hidden) # ...and a recipient who can't see an entity's parent reads its position as the server does
# ...and a build says in its header which entities its code can put under a Transform, where it compiles position by that
add_test(NAME purrc_position_roots_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_roots_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/position_roots_layout.cmake")
# ...and a for's variable, which its step sets, parents and adds to any entity, not only the Spawn it began as
purr_e2e_test(position_roots_for)
# ...and a world from bytes is held against the build's parents through its own heap, whatever the thread ran last
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    foreach(build TAKER DIRECT CHAIN)
        string(TOLOWER "${build}" lower)
        purr_add_game(purrc_position_roots_transfer_${lower} SOURCES e2e/position_roots_transfer.purr NAME game DEFINES ${build}
            HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_roots_transfer_host.c")
    endforeach()
    add_test(NAME purrc_position_roots_transfer
        COMMAND "${CMAKE_COMMAND}"
            "-DTAKER=$<TARGET_FILE:purrc_position_roots_transfer_taker>"
            "-DDIRECT=$<TARGET_FILE:purrc_position_roots_transfer_direct>"
            "-DCHAIN=$<TARGET_FILE:purrc_position_roots_transfer_chain>"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_roots_transfer"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/position_roots_transfer.cmake")
endif()
# A system that reads and sets position of its own entities waits for the systems that write the Transforms above
# them and no others, and its rows are on threads where none of its entities can be above another: turrets under
# hulls, barrels two links under them, boats under piers nothing moves, links under links, drones given parents
# while the match runs. One thread, the pool and a rollback give one world, and each read is the chain as it was left
purr_e2e_test(position_above SOURCES e2e/position_above.purr e2e/position_above.tprefab)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_above PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_above PRIVATE PURR_POSITION_ABOVE_THREADS=1)
endif()
# ...and a world from bytes is held against who can be under whom: a link whose child can be under a Transform and
# whose parent holds one is refused where this build's code never puts the one under the other
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    foreach(build TAKER DIRECT CHAIN)
        string(TOLOWER "${build}" lower)
        purr_add_game(purrc_position_above_transfer_${lower} SOURCES e2e/position_above_transfer.purr NAME game DEFINES ${build}
            HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_roots_transfer_host.c")
    endforeach()
    add_test(NAME purrc_position_above_transfer
        COMMAND "${CMAKE_COMMAND}"
            "-DTAKER=$<TARGET_FILE:purrc_position_above_transfer_taker>"
            "-DDIRECT=$<TARGET_FILE:purrc_position_above_transfer_direct>"
            "-DCHAIN=$<TARGET_FILE:purrc_position_above_transfer_chain>"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_above_transfer"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/position_roots_transfer.cmake")
endif()
# ...and a world taken as a delta is held by what the delta changed (purr_parents_fit_from): a link made, a link's
# child or its parent moved to an archetype the reckoning keeps apart, a link to an entity the world never made, and
# a delta from nothing, which is held whole. The takers count the links they looked up, which their own delta's
# moves, spawns and cut link leave at the one link it made. One of the takers holds its links for nothing but a
# call through a reference that says what its entity has (TYPED)
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    foreach(build ABOVE ROOTS TYPED MAKER)
        string(TOLOWER "${build}" lower)
        purr_add_game(purrc_position_held_${lower} SOURCES e2e/position_held.purr NAME game DEFINES ${build}
            HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_held_host.c")
    endforeach()
    target_compile_definitions(purrc_position_held_above PRIVATE PURR_PARENT_STATS=1)
    target_compile_definitions(purrc_position_held_roots PRIVATE PURR_PARENT_STATS=1)
    target_compile_definitions(purrc_position_held_typed PRIVATE PURR_PARENT_STATS=1)
    add_test(NAME purrc_position_held
        COMMAND "${CMAKE_COMMAND}"
            "-DABOVE=$<TARGET_FILE:purrc_position_held_above>"
            "-DROOTS=$<TARGET_FILE:purrc_position_held_roots>"
            "-DTYPED=$<TARGET_FILE:purrc_position_held_typed>"
            "-DMAKER=$<TARGET_FILE:purrc_position_held_maker>"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_held"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/position_held.cmake")
endif()
# ...and so does one that asks its World what is above the entity it runs for (world.ParentToWorld(this), which the
# C# front end writes for `transform.position += transform.forward * speed * Time.deltaTime`, and world.Parent(this)):
# gunners under hulls, riders under piers, walkers under nothing, links under links, cabs under trucks in one system,
# drones and tags given and taken from parents while the match runs. The world is the one the compiler gave when
# each such system ran on one thread after every writer of a Transform (the hashes in the test are that compiler's)
purr_e2e_test(position_own SOURCES e2e/position_own.purr e2e/position_own.tprefab)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_own PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_own PRIVATE PURR_POSITION_OWN_THREADS=1)
endif()
# ...where what is above an entity nothing can put under a Transform is the identity, with no lookup
add_test(NAME purrc_position_own_codegen
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_position_own/game.c"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_own.purr" "-DPREFABS=${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_own.tprefab"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_own_codegen"
        "-DTYPED_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_position_typed/game.c"
        "-DKEPT_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_position_kept/game.c"
        "-DKEPT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_kept.purr"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/position_own_codegen.cmake")
# ...and a system that asks which ways what is above its entities is flipped (world.ParentFlips(this), for a script's
# `transform.Rotate(axis, angle)`), and writes no scale, runs across threads with its entities under one another
purr_e2e_test(turned_above SOURCES e2e/turned_above.purr)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_turned_above PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_turned_above PRIVATE PURR_TURNED_ABOVE_THREADS=1)
endif()
# ...and what a run of rows keeps of what is above them, with the rows that ask nothing: crates under carts, side by
# side, read and set through the matrix the first of them walked up to and its inverse, crates under pallets (which
# have no Transform, so nothing is above them and their zeros keep their signs), loose crates' rows run by the
# system's root form, and nodes whose rows come child, parent, child and set their own place, so that their run
# keeps nothing. Each records what it read and left, and the test works the same out from the world
purr_e2e_test(position_kept)
# ...and another entity's place through a reference that says what the entity has (world.LocalToWorld(target) through
# an Entity<Enemy>, which the C# front end writes for `target.transform.position`): towers and hunters wait for the
# enemies' and the carriers' systems alone, hunters split, references to entities that are gone or enemies no more
# read nothing, and a leaf that moves its branch between two reads of where it is walks up for each. The world is
# the one the compiler gave when every such call was any entity's
purr_e2e_test(position_typed)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_typed PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_typed PRIVATE PURR_POSITION_TYPED_THREADS=1)
endif()
# ...what a function's root form makes, by itself or through another, is what the function as it's written makes
purr_e2e_test(position_makes)
# ...and position in the functions and the method a system hands its own Transform is that entity's, to the schedule
# and to the code: turrets under hulls wait for the hulls' system alone and split, buoys under nothing call the
# functions' root forms, links under links stay on one thread, and a function that also writes through the World has
# a root form of the form that logs
purr_e2e_test(position_helpers)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_helpers PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_helpers PRIVATE PURR_POSITION_HELPERS_THREADS=1)
endif()
# ...where a function is written again only for systems none of whose entities is ever under a Transform
add_test(NAME purrc_position_helpers_codegen
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_position_helpers/game.c"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_helpers.purr" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_helpers_codegen"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/position_helpers_codegen.cmake")
# ...and as several files of code (a real ThinLTO link), where a function's root form and the rows that call it are
# in files apart
purr_add_game(purrc_e2e_position_helpers_split SPLIT_CODE SOURCES e2e/position_helpers.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/position_helpers_test.c)
target_include_directories(purrc_e2e_position_helpers_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_position_helpers_split PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_position_helpers_split PRIVATE PURR_POSITION_HELPERS_THREADS=1)
endif()
add_test(NAME purrc_e2e_position_helpers_split COMMAND purrc_e2e_position_helpers_split)
set_tests_properties(purrc_e2e_position_helpers_split PROPERTIES TIMEOUT 300)
# ...and in an event handler that runs for an entity:
# no wait and no thread to give it, and the field in place of the lookup where its entities are never under a
# Transform and a system of the build already holds its worlds to that; in a build with no such system (BARE) the
# handler asks, and nothing checks a world for its sake
purr_e2e_test(position_handlers)
purr_add_game(purrc_e2e_position_handlers_bare SOURCES e2e/position_handlers.purr NAME game DEFINES BARE
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/position_handlers_test.c)
target_include_directories(purrc_e2e_position_handlers_bare PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_position_handlers_bare COMMAND purrc_e2e_position_handlers_bare)
add_test(NAME purrc_position_handlers_codegen
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_position_handlers/game.c"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/position_handlers.purr" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/position_handlers_codegen"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/position_handlers_codegen.cmake")
# An entity keeps the Transform its prefab offers (a Unity GameObject's own, `offered` in prefab text) only where code
# can reach it: one game as purrc makes it and with every one kept (KEEP_TRANSFORMS), which print the same of every
# other component of every entity, tick by tick, on one thread and on the pool; and the mark alone changes no C. The
# build as purrc makes it describes its layout, which says which entities it makes with their Transform and without:
# its world carries over to a build that says the same, and to none whose code reaches other ones
purr_e2e_test(transform_kept LAYOUT SOURCES e2e/transform_kept.purr e2e/transform_kept.tprefab)
purr_add_game(purrc_e2e_transform_kept_all KEEP_TRANSFORMS SOURCES e2e/transform_kept.purr e2e/transform_kept.tprefab NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_kept_test.c")
target_include_directories(purrc_e2e_transform_kept_all PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_transform_kept_all PRIVATE PURR_TRANSFORM_KEPT_ALL=1)
add_test(NAME purrc_e2e_transform_kept_all COMMAND purrc_e2e_transform_kept_all)
foreach(target purrc_e2e_transform_kept purrc_e2e_transform_kept_all)
    set_tests_properties(${target} PROPERTIES TIMEOUT 300)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_TRANSFORM_KEPT_THREADS=1)
    endif()
endforeach()
string(REPLACE ";" "|" PURR_TRANSFORM_KEPT_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_transform_kept_same
    COMMAND "${CMAKE_COMMAND}" "-DKEPT=$<TARGET_FILE:purrc_e2e_transform_kept>"
        "-DALL=$<TARGET_FILE:purrc_e2e_transform_kept_all>" "-DEMULATOR=${PURR_TRANSFORM_KEPT_EMULATOR}"
        "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_kept.purr"
        "-DPREFABS=${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_kept.tprefab"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/transform_kept_same"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/transform_kept_same.cmake")
set_tests_properties(purrc_transform_kept_same PROPERTIES TIMEOUT 600)
if(PURR_PLATFORM)
    purr_threads_test(purrc_transform_kept_same purrc_e2e_transform_kept purrc_e2e_transform_kept_all)
endif()
# ...and whose Transform a World call reaches is followed back to where its handle comes from, through locals,
# parameters and what a prefab's text names in a field no code writes: every place read is the same in both builds
purr_e2e_test(transform_named SOURCES e2e/transform_named.purr e2e/transform_named.tprefab)
purr_add_game(purrc_e2e_transform_named_all KEEP_TRANSFORMS SOURCES e2e/transform_named.purr e2e/transform_named.tprefab NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_named_test.c")
target_include_directories(purrc_e2e_transform_named_all PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_transform_named_all PRIVATE PURR_TRANSFORM_NAMED_ALL=1)
add_test(NAME purrc_e2e_transform_named_all COMMAND purrc_e2e_transform_named_all)
# ...and a debugger of another program's puts no entity without a place in such a field (Unity's Inspector in Play)
purr_add_game(purrc_e2e_transform_named_embed EMBED SOURCES e2e/transform_named.purr e2e/transform_named.tprefab NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_named_embed_test.c")
target_include_directories(purrc_e2e_transform_named_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_transform_named_embed COMMAND purrc_e2e_transform_named_embed)
purr_add_game(purrc_e2e_transform_named_embed_stored EMBED OBJECTS_STORED SOURCES e2e/transform_named.purr e2e/transform_named.tprefab NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/transform_named_embed_test.c")
target_include_directories(purrc_e2e_transform_named_embed_stored PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_transform_named_embed_stored PRIVATE PURR_TRANSFORM_NAMED_STORED=1)
add_test(NAME purrc_e2e_transform_named_embed_stored COMMAND purrc_e2e_transform_named_embed_stored)
# ...where any code that writes the field makes it name any entity, and keeps every one
add_test(NAME purrc_transform_kept_written
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/transform_kept_written"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/transform_kept_written.cmake")
# ...and a build that makes other entities without their Transform is another layout, which names them for a reload
add_test(NAME purrc_transform_kept_reload
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/transform_kept_reload"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/transform_kept_reload.cmake")
# ...and games lowered from C# identities: one whose code names `transform` keeps the row, one whose code never does has none
add_test(NAME purrc_transform_kept_identities
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DFIXTURES=${PROJECT_SOURCE_DIR}/compiler/csharp/tests"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/transform_kept_identities"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/transform_kept_identities.cmake")
# A game lowered from C# identities, run: what each member of Unity's Transform leaves, in the world's space, of an
# entity under a turned and scaled parent and of one with none, against Unity's numbers for the same scene. Its Purr
# is what compiler/csharp/tests/identity-places-run lowers to (the .purr.expected purr_csharp holds its C# to), the
# parents its entities are given too: `transform.SetParent`, read back as `transform.parent` and `transform.root`
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-places-run/identity-places-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_places_run/game.purr" COPYONLY)
purr_e2e_test(identity_places_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_places_run/game.purr")
# ...and the same under parents that mirror and are unevenly scaled, in every way there is to change a Transform there
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-places-flipped/identity-places-flipped.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_places_flipped/game.purr" COPYONLY)
purr_e2e_test(identity_places_flipped SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_places_flipped/game.purr")
# ...and IK a simulated class sets in a tick, with the Animator package: goals in the world reached in the world, on
# an entity turned and scaled. Its Purr is what compiler/csharp/tests/identity-purr-animator-ik lowers to; the
# humanoid, its place and its goals are e2e/identity_purr_animator_ik.purr's
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-purr-animator-ik/identity-purr-animator-ik.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_purr_animator_ik/game.purr" COPYONLY)
purr_e2e_test(identity_purr_animator_ik SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_purr_animator_ik/game.purr"
    e2e/identity_purr_animator_ik.purr "${PROJECT_SOURCE_DIR}/packages/animator/animator_bridge.c"
    PACKAGES Animator "${PROJECT_SOURCE_DIR}/packages/animator/animator.purr")
# ...and a root's script that drives the PurrAnimator of the model under it
# (compiler/csharp/tests/identity-kept-animators)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-kept-animators/identity-kept-animators.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_animators/game.purr" COPYONLY)
purr_e2e_test(identity_kept_animators SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_animators/game.purr"
    e2e/identity_kept_animators.purr "${PROJECT_SOURCE_DIR}/packages/animator/animator_bridge.c"
    PACKAGES Animator "${PROJECT_SOURCE_DIR}/packages/animator/animator.purr" "${PROJECT_SOURCE_DIR}/packages/animator/root_motion.purr")
# The `machine` statement Unreal's State Machine node lowers to, run: each state's enter, simulate and exit at the
# machine's run, a restart from an event
purr_e2e_test(state_machines_run SOURCES e2e/state_machines_run.purr
    PACKAGES StateMachines "${PROJECT_SOURCE_DIR}/packages/statemachines/statemachines.purr")
# Two behavior trees on one class, as C#, GDScript and TypeScript are lowered: each goes on from its own place
set(PURR_TWO_TREES_csharp "compiler/csharp/tests/behavior-trees-two/behavior-trees-two.purr.expected")
set(PURR_TWO_TREES_godot "godot/tests/lower/behavior_trees_two.purr")
set(PURR_TWO_TREES_web "web/tests/lower/behavior-trees-two/expected.purr")
foreach(host IN ITEMS csharp godot web)
    configure_file("${PROJECT_SOURCE_DIR}/${PURR_TWO_TREES_${host}}" "${CMAKE_CURRENT_BINARY_DIR}/two_trees_${host}/game.purr" COPYONLY)
    set(rig)
    if(host STREQUAL "godot")
        set(rig e2e/two_trees_godot.purr)
    endif()
    purr_e2e_test(two_trees_${host} SOURCES "${CMAKE_CURRENT_BINARY_DIR}/two_trees_${host}/game.purr" ${rig}
        PACKAGES BehaviorTrees "${PROJECT_SOURCE_DIR}/packages/behaviortrees/behaviortrees.purr")
endforeach()
# ...and a tree of a class others are under: each step runs as the class of the entity has it
set(PURR_TREES_INHERIT_csharp "compiler/csharp/tests/behavior-trees-inherit/behavior-trees-inherit.purr.expected")
set(PURR_TREES_INHERIT_godot "godot/tests/lower/behavior_trees_inherit.purr")
set(PURR_TREES_INHERIT_web "web/tests/lower/behavior-trees-inherit/expected.purr")
foreach(host IN ITEMS csharp godot web)
    configure_file("${PROJECT_SOURCE_DIR}/${PURR_TREES_INHERIT_${host}}" "${CMAKE_CURRENT_BINARY_DIR}/trees_inherit_${host}/game.purr" COPYONLY)
    set(rig)
    if(host STREQUAL "godot")
        set(rig e2e/trees_inherit_godot.purr)
    endif()
    purr_e2e_test(trees_inherit_${host} SOURCES "${CMAKE_CURRENT_BINARY_DIR}/trees_inherit_${host}/game.purr" ${rig}
        PACKAGES BehaviorTrees "${PROJECT_SOURCE_DIR}/packages/behaviortrees/behaviortrees.purr")
endforeach()
# A list's methods that take a block
purr_e2e_test(list_blocks)
# Loops in loops over long lists, which are in pieces, and short ones, which aren't
purr_e2e_test(loops_in_loops)
# The `machine` and `tree` statements those are lowered to
purr_e2e_test(machines_and_trees
    PACKAGES BehaviorTrees "${PROJECT_SOURCE_DIR}/packages/behaviortrees/behaviortrees.purr"
        StateMachines "${PROJECT_SOURCE_DIR}/packages/statemachines/statemachines.purr")
# Identities that hear the match's own events (`[On] void Join(PlayerJoined joined)`): every entity that has the class,
# in the entities' order, with its filters, what it changes and this machine's ([Local]) handlers
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-heard/identity-heard.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_heard_run/game.purr" COPYONLY)
purr_e2e_test(identity_heard_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_heard_run/game.purr")
# A player's object by the player who owns it: a command's sender, Player.TryGetPlayer and Player.allPlayers
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-player-objects/identity-player-objects.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_player_objects_run/game.purr" COPYONLY)
purr_e2e_test(identity_player_objects_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_player_objects_run/game.purr")
# A class given to an entity later, by AddComponent<T>(): its handler of EarlySpawned runs for an entity made with it,
# not as it is given later (compiler/csharp/tests/identity-added)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-added/identity-added.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_added_run/game.purr" COPYONLY)
purr_e2e_test(identity_added_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_added_run/game.purr")
# The order of the simulation's methods between files: the files by their paths from the project's folder, then a
# file's methods as written (compiler/csharp/Lowering/Lowerer.Order.cs), seen in the order they run in
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-order/identity-order.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_order_run/game.purr" COPYONLY)
purr_e2e_test(identity_order_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_order_run/game.purr")
# Reads of another entity through a reference, made once where nothing between them can change what they read: the
# values are what the C# says either way. With PURR_IDENTITY_READS_TIME=<count>, from a release build, it times them
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-reads/identity-reads.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_reads_run/game.purr" COPYONLY)
purr_e2e_test(identity_reads_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_reads_run/game.purr")
# Statics of simulated classes: the match's (a singleton made for the class), a registry (every entity that has the
# class) and `Instance` (a reference the match keeps). With PURR_IDENTITY_STATICS_TIME=<count>, from a release build,
# it times a read through `Instance` beside the same read of a singleton written by hand
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-statics/identity-statics.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_statics_run/game.purr" COPYONLY)
purr_e2e_test(identity_statics_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_statics_run/game.purr")
# Unity's `Input` and the Input System's devices in simulated code: a read is a read of the simulation's devices, the
# owner's for an object a player owns and the host's for one nobody owns; Unity's default axes and buttons by their
# names, a press counted once, a key worked out from a number, a view's own frame, and an input that sends what the
# code reads and nothing else
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-input/identity-input.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_input_run/game.purr" COPYONLY)
purr_e2e_test(identity_input_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_input_run/game.purr")
# What the simulation's code asks of the player's camera and screen (`Camera.main.ScreenPointToRay(Input.mousePosition)`):
# a field of the player's input, set here as Unity's sampler sets it, read from the owner's input, the host's for an
# object nobody owns, and an input that sends what the code asks and nothing else
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-screen/identity-screen.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_run/game.purr" COPYONLY)
purr_e2e_test(identity_screen_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_run/game.purr")
# The Input System's callbacks in simulated C# (compiler/csharp/tests/identity-actions-callbacks)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-actions-callbacks/identity-actions-callbacks.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_actions_run/game.purr" COPYONLY)
purr_e2e_test(identity_actions_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_actions_run/game.purr")
# ...and held to what their bindings give, the limits a Unity project's build writes (compiler/cli/unity_actions.inc)
file(READ "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-actions-callbacks/identity-actions-callbacks.purr.expected" PURR_ACTIONS_LIMITED)
string(REPLACE "340282346638528859811704183484516925440.0" "1.0" PURR_ACTIONS_LIMITED "${PURR_ACTIONS_LIMITED}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/identity_actions_limited_run/game.purr" CONTENT "${PURR_ACTIONS_LIMITED}" @ONLY)
purr_e2e_test(identity_actions_limited_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_actions_limited_run/game.purr")
# ...and of the camera itself (`Camera.main.transform.forward`): its angles, sent once however many ways they're read
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-screen-camera/identity-screen-camera.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_camera_run/game.purr" COPYONLY)
purr_e2e_test(identity_screen_camera_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_camera_run/game.purr")
# A key set in the Inspector (`public KeyCode useKey = KeyCode.E;`): the keys the field is given by name, read through
# a function of its own, and an input that sends those keys and no other
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-keys/identity-keys.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_keys_run/game.purr" COPYONLY)
purr_e2e_test(identity_keys_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_keys_run/game.purr")
# A tag set in the Inspector (`public string targetTag = "Enemy";`): the tags the field is given by name, asked and set
# through functions of its own
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-tag-fields/identity-tag-fields.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_tag_fields_run/game.purr" COPYONLY)
purr_e2e_test(identity_tag_fields_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_tag_fields_run/game.purr")
# A search by the tag a field holds (`GameObject.FindGameObjectsWithTag(enemyTag)`): the field a number of the game's
# tags, and a query of each tag the code names, picked by the field
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-tag-search/identity-tag-search.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_tag_search_run/game.purr" COPYONLY)
purr_e2e_test(identity_tag_search_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_tag_search_run/game.purr")
# A `Start` sees what the `Awake` of an entity made after its own changed (a tag given), in a game whose `Awake`
# changes what the queue puts off: the start waits one more turn of the queue
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-awake-tags/identity-awake-tags.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_awake_tags_run/game.purr" COPYONLY)
purr_e2e_test(identity_awake_tags_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_awake_tags_run/game.purr")
# `Instance = this;` in an unmarked `Awake`, before the class's own [On] methods of its making, and every `Start` after
# it and after a singleton an [On] method keeps
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-instance-order/identity-instance-order.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_instance_order_run/game.purr" COPYONLY)
purr_e2e_test(identity_instance_order_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_instance_order_run/game.purr")
# The project's own Input Manager (ProjectSettings/InputManager.asset): a name the C# reads is read from every entry the
# project gives it, by its buttons, its axis, its dead zone, its sensitivity and whether it is inverted
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-axes/identity-axes.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_axes_run/game.purr" COPYONLY)
purr_e2e_test(identity_axes_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_axes_run/game.purr")
# The screen's fingers (`Input.GetTouch(0).phase`, `Touchscreen.current.primaryTouch`): the owner's touch screen, the
# fingers in the order they touched, and a finger's place asked of the camera a field of the player's input
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-fingers/identity-fingers.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_fingers_run/game.purr" COPYONLY)
purr_e2e_test(identity_fingers_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_fingers_run/game.purr")
# The game's own data classes (`[Serializable] public class Wave`): values where the simulation keeps them, with an
# object's meaning. One nothing changes is its value; a change of one reaches the one that is kept: through a local
# that names an element, a `foreach`, a method handed it, a list in an element, another entity's through a reference
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-data/identity-data.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_data_run/game.purr" COPYONLY)
purr_e2e_test(identity_data_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_data_run/game.purr")
# A closed hierarchy of the game's data (an interface, an abstract class, the classes under it) as one tagged value:
# each class runs its own body through the interface, null is kind 0 and runs nothing, a value is the same bytes
# however it was made, and a kind no class has does nothing
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-orders/identity-orders.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_orders_run/game.purr" COPYONLY)
purr_e2e_test(identity_orders_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_orders_run/game.purr")
# Arrays, as a Unity script has them (`public Wave[] waves;`, `new int[n]`, `Array.Resize`): lists where the
# simulation keeps them, with an array's meaning. An element is the element itself, a new array is that many zeros,
# `ref` is the caller's own, a copy is its own, and an array of references reaches the other objects
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-arrays/identity-arrays.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_arrays_run/game.purr" COPYONLY)
purr_e2e_test(identity_arrays_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_arrays_run/game.purr")
# Unity's tags and its searches of the scene (`CompareTag("Enemy")`, `tag = "Dead"`, `FindGameObjectsWithTag`,
# `FindObjectOfType<T>()`): a tag is a component an entity has, given and taken at a tick's end, and a search is a
# query, the first of one the first in the simulation's own order
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-tags/identity-tags.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_tags_run/game.purr" COPYONLY)
purr_e2e_test(identity_tags_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_tags_run/game.purr")
# A number's format in the simulation's text (`time.ToString("00.000")`, `score.ToString("N0")`, `$"{share:P1}"`):
# written as Unity writes it with the invariant culture, tick by tick
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-number-formats/identity-number-formats.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_number_formats_run/game.purr" COPYONLY)
purr_e2e_test(identity_number_formats_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_number_formats_run/game.purr")
# `SendMessage("Heal", amount)` by a constant name: each class of the game with the method hears it, in the order of
# the classes' files, as the calls written by hand
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-messages-sent/identity-messages-sent.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_messages_sent_run/game.purr" COPYONLY)
purr_e2e_test(identity_messages_sent_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_messages_sent_run/game.purr")
# `if (TryGetComponent(out Shield a)) Take(a);` where `Take` changes it: changed where its test is, in its block and in
# the rest past a test that returns (compiler/csharp/tests/identity-lookups-handed)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-lookups-handed/identity-lookups-handed.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_lookups_handed_run/game.purr" COPYONLY)
purr_e2e_test(identity_lookups_handed_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_lookups_handed_run/game.purr")
# `new Pose(transform)`, `new Report(post, 2)`: a value whose constructor reads the object it is handed, as that object is
# where the `new` stands (compiler/csharp/tests/identity-made-from)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-made-from/identity-made-from.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_made_from_run/game.purr" COPYONLY)
purr_e2e_test(identity_made_from_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_made_from_run/game.purr")
# `new Foo()` and `default` of a struct whose fields have starting values, as .NET has them (compiler/csharp/tests/identity-defaults)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-defaults/identity-defaults.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_defaults_run/game.purr" COPYONLY)
purr_e2e_test(identity_defaults_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_defaults_run/game.purr")
# `BroadcastMessage` and `SendMessageUpwards` by a name (compiler/csharp/tests/identity-messages-broadcast): each class
# of the game with the method, on each object under the sender or above it that is on, in Unity's order of them, the
# classes in the order of their files
foreach(file identity-messages-broadcast.purr.expected objects.tprefab)
    string(REPLACE "identity-messages-broadcast.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-messages-broadcast/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_messages_broadcast_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_messages_broadcast_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_messages_broadcast_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_messages_broadcast_run/objects.tprefab" e2e/identity_messages_broadcast_run_scene.purr)
# The package's Player Spawner (compiler/csharp/tests/identity-player-spawner): who comes back goes on in the body they
# still have, and somebody new given their number gets one of their own
foreach(file identity-player-spawner.purr.expected objects.tprefab)
    string(REPLACE "identity-player-spawner.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-player-spawner/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_player_spawner_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_player_spawner_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_player_spawner_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_player_spawner_run/objects.tprefab" e2e/identity_player_spawner_run_scene.purr)
# ...and Unreal's (compiler/unreal/tests/spawner), by the same test
configure_file("${PROJECT_SOURCE_DIR}/compiler/unreal/tests/spawner/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/unreal_player_spawner_run/game.purr" COPYONLY)
purr_e2e_test(unreal_player_spawner_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/unreal_player_spawner_run/game.purr" e2e/unreal_player_spawner_run_scene.purr)
# References that say their class (`public Enemy target;` is an `Entity<Enemy>`): what is read, changed and destroyed
# through one whose entity never was, or stopped being, an Enemy, and through a GameObject of the same entity
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-typed-run/identity-typed-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_typed_run/game.purr" COPYONLY)
purr_e2e_test(identity_typed_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_typed_run/game.purr")
# The name a test gives what it tested (`last is Truck truck`): that one, whatever `last` is by the time it is used
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-tested-names/identity-tested-names.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_tested_names/game.purr" COPYONLY)
purr_e2e_test(identity_tested_names SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_tested_names/game.purr")
# ...and the same game as Godot's C#, whose tests lower their own way: the same checks
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot/tested-names/game.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/godot_tested_names/game.purr" COPYONLY)
purr_add_game(purrc_e2e_godot_tested_names SOURCES "${CMAKE_CURRENT_BINARY_DIR}/godot_tested_names/game.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_tested_names_test.c")
target_include_directories(purrc_e2e_godot_tested_names PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_godot_tested_names COMMAND purrc_e2e_godot_tested_names)
# Classes under classes: an override's base call, a method of the base's run for each class under it, a call through
# a reference that runs the entity's class's body, `is` and `as`, an abstract class's system for each class under it
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-inherit/identity-inherit.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_inherit/game.purr" COPYONLY)
purr_e2e_test(identity_inherit SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_inherit/game.purr")
# ...and its twin, the same game by hand in static methods: the same checks, and the same world hash at the end
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/inherit/inherit.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/inherit_twin/game.purr" COPYONLY)
purr_add_game(purrc_e2e_inherit_twin SOURCES "${CMAKE_CURRENT_BINARY_DIR}/inherit_twin/game.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_inherit_test.c")
target_include_directories(purrc_e2e_inherit_twin PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_inherit_twin COMMAND purrc_e2e_inherit_twin)
# Interfaces on simulated classes: fields, a list and a parameter of one, `?.`, `is`, `as`, GetComponent and
# TryGetComponent of one, calls and properties through it that run the entity's class's
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-interfaces/identity-interfaces.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_interfaces/game.purr" COPYONLY)
purr_e2e_test(identity_interfaces SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_interfaces/game.purr")
# ...and its twin, the same game by hand in static methods: the same checks, and the same world hash at the end
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/interfaces/interfaces.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/interfaces_twin/game.purr" COPYONLY)
purr_add_game(purrc_e2e_interfaces_twin SOURCES "${CMAKE_CURRENT_BINARY_DIR}/interfaces_twin/game.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_interfaces_test.c")
target_include_directories(purrc_e2e_interfaces_twin PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_interfaces_twin COMMAND purrc_e2e_interfaces_twin)
# Prefabs (`public Enemy enemyPrefab;` handed to Instantiate is a `Prefab<Enemy>`): what each form of Instantiate
# makes from the prefabs a Spawner's fields hold, with the values set over the prefab's, a parent, a list, a struct's
# field, a field left empty; the prefabs as Unity's bake writes them, and a scene that holds the Spawner
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-prefabs-run/identity-prefabs-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_prefabs_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-prefabs-run/objects.tprefab"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_prefabs_run/objects.tprefab" COPYONLY)
purr_e2e_test(identity_prefabs_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_prefabs_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_prefabs_run/objects.tprefab" e2e/identity_prefabs_run_scene.purr)
# A prefab the Inspector decides (`public GameObject shot;`, what Instantiate makes of it asked nothing but Unity's
# Destroy after a time): the line written both ways, and three Guns of one class each doing what its field holds, a
# prefab of the simulation's (a Bullet made, destroyed after its time), the bake's mark of an effect's (its line heard,
# nothing made) or none (nothing); the prefabs as Unity's bake writes them, and a scene that holds the three
foreach(file identity-either.purr.expected objects.tprefab)
    string(REPLACE "identity-either.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-either/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_either/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_either SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_either/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_either/objects.tprefab" e2e/identity_either_scene.purr e2e/identity_either_heard.purr)
# A pool and a line the Inspector decides in one class: what Instantiate made and turned off is an entity made off,
# kept or not, and what it made and destroyed after a time is written both ways, Dock's (the bake's mark of an
# effect's prefab) heard and Yard's (a prefab of the simulation's) an entity, destroyed after its time; the prefabs as
# Unity's bake writes them, and a scene that holds the two
foreach(file identity-either-pool.purr.expected objects.tprefab)
    string(REPLACE "identity-either-pool.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-either-pool/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_either_pool/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_either_pool SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_either_pool/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_either_pool/objects.tprefab" e2e/identity_either_pool_scene.purr e2e/identity_either_pool_heard.purr)
# A method of the new object's called where it is made (`if (shot != null) shot.Seek(this, ticks);`,
# `unit.MoveTo(rally);`): its sets made with the object,
# the prefabs as Unity's bake writes them, and a scene that holds the Launcher
foreach(file identity-made-calls.purr.expected objects.tprefab)
    string(REPLACE "identity-made-calls.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-made-calls/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_made_calls/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_made_calls SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_made_calls/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_made_calls/objects.tprefab" e2e/identity_made_calls_scene.purr)
# ...and of what the new object's class has from the one above it: a field set, a method called, one overridden
foreach(file identity-made-inherited.purr.expected objects.tprefab)
    string(REPLACE "identity-made-inherited.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-made-inherited/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_made_inherited/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_made_inherited SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_made_inherited/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_made_inherited/objects.tprefab" e2e/identity_made_inherited_scene.purr)
# Small forms C# takes, each a line or two (compiler/csharp/tests/small-forms)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/small-forms/small-forms.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/small_forms/game.purr" COPYONLY)
purr_e2e_test(small_forms SOURCES "${CMAKE_CURRENT_BINARY_DIR}/small_forms/game.purr")
# The corpus's TowerDefense path (compiler/csharp/tests/identity-waypoints): a static array of the Waypoints object's
# children, empty objects with no script, filled in its Awake by childCount and GetChild, and a creep that walks them
foreach(file identity-waypoints.purr.expected objects.tprefab)
    string(REPLACE "identity-waypoints.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-waypoints/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_waypoints/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_waypoints SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_waypoints/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_waypoints/objects.tprefab" e2e/identity_waypoints_scene.purr)
# Unity's searches of what is under an object and above it (compiler/csharp/tests/identity-under-run):
# GetComponentInChildren, GetComponentsInChildren and GetComponentsInParent, as objects are turned off, every child of
# one is destroyed in a loop, a parent is destroyed and a prefab is made under an object
foreach(file identity-under-run.purr.expected objects.tprefab)
    string(REPLACE "identity-under-run.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-under-run/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_under_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_under_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_under_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_under_run/objects.tprefab" e2e/identity_under_run_scene.purr)
# Objects their own code keeps across scene loads from under a parent (compiler/csharp/tests/identity-keep-nested):
# transform.SetParent(null), then DontDestroyOnLoad(gameObject), as the scene that made them goes
foreach(file identity-keep-nested.purr.expected objects.tprefab)
    string(REPLACE "identity-keep-nested.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-keep-nested/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_keep_nested_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_keep_nested_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_keep_nested_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_keep_nested_run/objects.tprefab" e2e/identity_keep_nested_run_scene.purr)
# Unity's objects in the simulation's collections (compiler/csharp/tests/identity-pool): the corpus's ObjectPool, a
# queue of GameObjects for each kind in a dictionary, taken from and given back to by a User
foreach(file identity-pool.purr.expected objects.tprefab)
    string(REPLACE "identity-pool.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-pool/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_pool/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_pool SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_pool/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_pool/objects.tprefab" e2e/identity_pool_scene.purr)
# ...and kept in the other collections (compiler/csharp/tests/identity-kept): a static dictionary of lists, a list of
# lists, a dictionary by a Transform and its keys, a set, a property that hands on a Transform[], a method called for
# a child, and a prefab made under the object
foreach(file identity-kept.purr.expected objects.tprefab)
    string(REPLACE "identity-kept.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-kept/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_kept/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_kept SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_kept/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_kept/objects.tprefab" e2e/identity_kept_scene.purr)
# Unity's objects found by their names: what
# compiler/csharp/tests/identity-names lowers to, with its objects.tprefab for what Unity's bake writes of the objects
foreach(file identity-names.purr.expected objects.tprefab)
    string(REPLACE "identity-names.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-names/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_names/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_names SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_names/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_names/objects.tprefab" e2e/identity_names_scene.purr)
# A pool that fills itself (`var made = Instantiate(shotPrefab); made.SetActive(false);`, then sets under a test of
# whether it has its Shot): each object made off, with what it is set to, and turned on later (compiler/csharp/tests/
# identity-active-pool), the prefabs as Unity's bake writes them, and a scene that holds the Armory
foreach(file identity-active-pool.purr.expected objects.tprefab)
    string(REPLACE "identity-active-pool.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-active-pool/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_pool/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_active_pool SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_pool/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_active_pool/objects.tprefab" e2e/identity_active_pool_scene.purr
    PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
target_link_libraries(purrc_e2e_identity_active_pool PRIVATE purr_box3d)
# Objects that are off and what is under them: a turn goes down and stops at an object off by itself, a change of
# parent under an object that is off, a turn and a change of parent or a destroy in one tick, the children of an
# object saved off and of one made off (compiler/csharp/tests/identity-active-children), the tree as Unity's bake
# writes it, and a scene that holds the Level that makes it
foreach(file identity-active-children.purr.expected objects.tprefab)
    string(REPLACE "identity-active-children.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-active-children/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_children/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_active_children SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_active_children/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_active_children/objects.tprefab" e2e/identity_active_children_scene.purr)
# ...and turned by nothing but a change of parent: rounds taken out from under a holder saved off and put back, in a game
# with no SetActive (compiler/csharp/tests/identity-active-moved), with what Unity's build declares in bake.purr
foreach(file identity-active-moved.purr.expected bake.purr objects.tprefab)
    string(REPLACE "identity-active-moved.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-active-moved/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_moved/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_active_moved SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_active_moved/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_active_moved/bake.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_moved/objects.tprefab"
    e2e/identity_active_moved_scene.purr)
# ...and by a clip of its animator's, in a game whose code turns nothing (compiler/csharp/tests/identity-active-clips)
foreach(file identity-active-clips.purr.expected bake.purr objects.tprefab)
    string(REPLACE "identity-active-clips.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-active-clips/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_clips/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_active_clips SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_active_clips/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_active_clips/bake.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_clips/objects.tprefab"
    e2e/identity_active_moved_scene.purr)
# What is above the objects at the top of a Unity scene, which the match has under the scene's own entity
# (compiler/csharp/tests/identity-scene-top), with what Unity's build declares: its own, and identity-active-moved's
foreach(file identity-scene-top.purr.expected bake.purr objects.tprefab)
    string(REPLACE "identity-scene-top.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-scene-top/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_scene_top/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_scene_top SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_scene_top/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_scene_top/bake.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_active_moved/bake.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_scene_top/objects.tprefab" e2e/identity_scene_top_scene.purr)
# A game's ScriptableObjects as the build's data: what
# compiler/csharp/tests/identity-assets lowers to, with its rows.tprefab for what Unity's bake writes of the assets
foreach(file identity-assets.purr.expected rows.tprefab objects.tprefab)
    string(REPLACE "identity-assets.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-assets/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_assets_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_assets_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_assets_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_assets_run/rows.tprefab" "${CMAKE_CURRENT_BINARY_DIR}/identity_assets_run/objects.tprefab"
    e2e/identity_assets_run_scene.purr)
# Unity's AnimationCurve and Gradient: what
# compiler/csharp/tests/identity-curves lowers to, with its rows.tprefab and objects.tprefab for what Unity's bake writes
foreach(file identity-curves.purr.expected rows.tprefab objects.tprefab)
    string(REPLACE "identity-curves.purr.expected" "game.purr" to "${file}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-curves/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_curves_run/${to}" COPYONLY)
endforeach()
purr_e2e_test(identity_curves_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_curves_run/game.purr"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_curves_run/rows.tprefab" "${CMAKE_CURRENT_BINARY_DIR}/identity_curves_run/objects.tprefab"
    e2e/identity_curves_run_scene.purr)
# The package's PurrRigidbody in simulated code (`GetComponent<PurrRigidbody>()` is the entity's Box3D.Body): each ForceMode,
# the pushes along a body's own axes, a torque's, kinematic, gravity, sleep and drag set and read, with the Box3D
# package as purr builds a game that has it. Its Purr is what compiler/csharp/tests/identity-rigidbody lowers to. A
# build of the tools alone has no packages (CMakeLists.txt, PURR_TOOLS_ONLY)
if(NOT PURR_TOOLS_ONLY)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-rigidbody/identity-rigidbody.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_rigidbody_run/game.purr" COPYONLY)
    purr_e2e_test(identity_rigidbody_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_rigidbody_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_rigidbody_run PRIVATE purr_box3d)
    # ...and `?.`, `??`, `??=` and `== null` of what names another entity without being its class: a body, a wheel, a
    # Transform and a GameObject, null once the object is destroyed (compiler/csharp/tests/identity-nulls-reached)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-nulls-reached/identity-nulls-reached.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_nulls_reached_run/game.purr" COPYONLY)
    purr_e2e_test(identity_nulls_reached_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_nulls_reached_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_nulls_reached_run PRIVATE purr_box3d)
    # ...and whether an object has a PurrRigidbody of its own, asked by its class and by another's: not scenery's Body nor a
    # character's (compiler/csharp/tests/identity-own-body)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-own-body/identity-own-body.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_own_body_run/game.purr" COPYONLY)
    purr_e2e_test(identity_own_body_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_own_body_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_own_body_run PRIVATE purr_box3d)
    # ...and a PurrRigidbody kept in a field from the object's own GetComponent (the entity's own Body), and another
    # entity's: a field code fills, `GetComponentInParent<PurrRigidbody>()` of a collider, `collision.gameObject.GetComponent<PurrRigidbody>()`, `hit.transform.GetComponent<PurrRigidbody>()` and GetComponent of
    # another object, each the entity that has the body and none for scenery, whose place is its body's
    # (compiler/csharp/tests/identity-kept-bodies)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-kept-bodies/identity-kept-bodies.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_bodies_run/game.purr" COPYONLY)
    purr_e2e_test(identity_kept_bodies_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_bodies_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_kept_bodies_run PRIVATE purr_box3d)
    # ...and that of an object the same tick made, kept on the line after its Instantiate: there from that line on, and
    # none for a prefab with no body (compiler/csharp/tests/identity-made-bodies)
    foreach(file identity-made-bodies.purr.expected objects.tprefab)
        string(REPLACE "identity-made-bodies.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-made-bodies/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_made_bodies_run/${to}" COPYONLY)
    endforeach()
    purr_e2e_test(identity_made_bodies_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_made_bodies_run/game.purr"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_made_bodies_run/objects.tprefab" e2e/identity_made_bodies_run_scene.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_made_bodies_run PRIVATE purr_box3d)
    # ...and a method of another object that uses that object's own PurrRigidbody (kept in a field, or asked with
    # GetComponent), called through a reference and through an interface: each handed that entity's Box3D.Body
    # (compiler/csharp/tests/identity-reach-bodies)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-reach-bodies/identity-reach-bodies.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_reach_bodies_run/game.purr" COPYONLY)
    purr_e2e_test(identity_reach_bodies_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_reach_bodies_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_reach_bodies_run PRIVATE purr_box3d)
    # ...and what a state of a class a state asks of its object: the clock, a ray, a search, its place, another of its
    # components, and what a function handed another object reads and changes of the class above that object's
    # (compiler/csharp/tests/data-states-reach)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-states-reach/data-states-reach.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/data_states_reach_run/game.purr" COPYONLY)
    purr_e2e_test(data_states_reach_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/data_states_reach_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_data_states_reach_run PRIVATE purr_box3d)
    # ...and `gameObject.layer` set from code: the object and its collider on the layer, which a query's mask finds it
    # by (compiler/csharp/tests/identity-layers-set)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-layers-set/identity-layers-set.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_set_run/game.purr" COPYONLY)
    purr_e2e_test(identity_layers_set_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_set_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_layers_set_run PRIVATE purr_box3d)
    # ...and on a 2D object, whose collider on Default had no filter (compiler/csharp/tests/identity-layers-set2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-layers-set2d/identity-layers-set2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_set2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_layers_set2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_set2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_layers_set2d_run PRIVATE purr_box2d)
    # What a game of Godot's is compiled with (packages/godot)
    file(GLOB godot_package CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/packages/godot/*.purr")
    # A Godot C# game's MoveAndSlide in 2D, by the character's shape: a floor, a wall, a one-way ledge and its mask
    # (compiler/csharp/tests-godot/character2d; the scene is e2e/godot_character2d.purr's)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot/character2d/game.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_character2d/game.purr" COPYONLY)
    purr_e2e_test(godot_character2d SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_character2d/game.purr" e2e/godot_character2d.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr"
            Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_character2d PRIVATE purr_box2d)
    # A Godot C# game's Mathf and vector methods, each with Godot's answer (compiler/csharp/tests-godot/math)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot/math/game.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_math/game.purr" COPYONLY)
    purr_e2e_test(godot_math SOURCES "${CMAKE_CURRENT_BINARY_DIR}/godot_math/game.purr" PACKAGES Godot ${godot_package})
    # GDScript's randi_range at int's ends and either way round, its lowered Purr run (godot/tests/lower/rand_range_ends.gd)
    purr_e2e_test(godot_rand_ends SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/rand_range_ends.purr" e2e/godot_rand_ends.purr
        PACKAGES Godot ${godot_package})
    # GDScript as it is written every day, each answer Godot's own (godot/tests/lower/everyday.gd and .answers)
    purr_e2e_test(godot_everyday SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/everyday.purr" e2e/godot_everyday.purr
        PACKAGES Godot ${godot_package})
    # A script's own data classes, `class Slot:`, each answer Godot's own (godot/tests/lower/data.gd and .answers)
    purr_e2e_test(godot_data SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/data.purr" e2e/godot_data.purr
        PACKAGES Godot ${godot_package})
    # Constant dictionaries and text, each answer Godot's own (godot/tests/lower/tables.gd and .answers)
    purr_e2e_test(godot_tables SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/tables.purr" e2e/godot_tables.purr
        PACKAGES Godot ${godot_package})
    # Rect2, Rect2i and AABB, each answer Godot's own (godot/tests/lower/rects.gd and .answers)
    purr_e2e_test(godot_rects SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/rects.purr" e2e/godot_rects.purr
        PACKAGES Godot ${godot_package})
    # Colors, rects and stripped strings as text, each answer Godot's own (godot/tests/lower/written.gd and .answers)
    purr_e2e_test(godot_written SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/written.purr" e2e/godot_written.purr
        PACKAGES Godot ${godot_package})
    # Colors from text or another color, turns between two directions, vectors by their order (godot/tests/lower/made_values.gd)
    purr_e2e_test(godot_made_values SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/made_values.purr" e2e/godot_made_values.purr
        PACKAGES Godot ${godot_package})
    # What a dictionary or an array gives where it has none, asked if it's null (godot/tests/lower/none_given.gd)
    purr_e2e_test(godot_none_given SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/none_given.purr" e2e/godot_none_given.purr
        PACKAGES Godot ${godot_package})
    # Functions a local keeps, each answer Godot's own (godot/tests/lower/kept.gd and .answers)
    purr_e2e_test(godot_kept SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/kept.purr" e2e/godot_kept.purr
        PACKAGES Godot ${godot_package})
    purr_e2e_test(godot_everyday_lists SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/everyday_lists.purr"
        e2e/godot_everyday_lists.purr)
    # Lists read where they're written, each answer Godot's own (godot/tests/lower/lists_in_place.gd and .answers)
    purr_e2e_test(godot_lists_in_place SOURCES "${PROJECT_SOURCE_DIR}/godot/tests/lower/lists_in_place.purr"
        e2e/godot_lists_in_place.purr)
    # A Godot C# game's MoveAndSlide in 3D: carried by a platform with a speed and by one that code places and turns
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot/character3d/game.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_character3d/game.purr" COPYONLY)
    purr_e2e_test(godot_character3d SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_character3d/game.purr" e2e/godot_character3d.purr e2e/godot_bar.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr"
            Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_character3d PRIVATE purr_box3d)
    # GDScript's MoveAndSlide across the seam between a lift and a rotating hull.
    purr_e2e_test(godot_bridge SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${PROJECT_SOURCE_DIR}/godot/tests/lower/character3d.purr" e2e/godot_bridge.purr e2e/godot_bar.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_bridge PRIVATE purr_box3d)
    # move_and_collide in a match whose code slows it, alone and beside move_and_slide: GDScript's in 2D, C#'s in 3D
    purr_e2e_test(godot_slowed_moves SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${PROJECT_SOURCE_DIR}/godot/tests/lower/slowed_moves.purr" e2e/godot_slowed_moves.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_slowed_moves PRIVATE purr_box2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot/character-slowed/game.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_slowed_moves3d/game.purr" COPYONLY)
    purr_e2e_test(godot_slowed_moves3d SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/godot_slowed_moves3d/game.purr" e2e/godot_slowed_moves3d.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_slowed_moves3d PRIVATE purr_box3d)
    # GDScript's test_move, and move_and_collide with test_only, of a RigidBody3D, a RigidBody2D and a CharacterBody3D
    purr_e2e_test(godot_test_moves SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${PROJECT_SOURCE_DIR}/godot/tests/lower/test_moves3d.purr" e2e/godot_test_moves.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_test_moves PRIVATE purr_box3d)
    purr_e2e_test(godot_test_moves2d SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${PROJECT_SOURCE_DIR}/godot/tests/lower/test_moves2d.purr" e2e/godot_test_moves2d.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_test_moves2d PRIVATE purr_box2d)
    purr_e2e_test(godot_test_moves_character SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${PROJECT_SOURCE_DIR}/godot/tests/lower/test_moves_character.purr" e2e/godot_test_moves_character.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr" Godot ${godot_package})
    target_link_libraries(purrc_e2e_godot_test_moves_character PRIVATE purr_box3d)
    # The web's Physics3D.sweep and Physics2D.sweep, and sweepAll (web/tests/lower/sweeps, sweeps2d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/sweeps/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_sweeps_run/game.purr" COPYONLY)
    purr_e2e_test(web_sweeps_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_sweeps_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_sweeps_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/sweeps2d/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_sweeps2d_run/game.purr" COPYONLY)
    purr_e2e_test(web_sweeps2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_sweeps2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_web_sweeps2d_run PRIVATE purr_box2d)
    # ...what a method does with an entity it has just spawned (web/tests/lower/made)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/made/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_made_run/game.purr" COPYONLY)
    purr_e2e_test(web_made_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_made_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_made_run PRIVATE purr_box3d)
    # ...what the constructors of its classes do as it's made (web/tests/lower/constructors)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/constructors/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_constructors_run/game.purr" COPYONLY)
    purr_e2e_test(web_constructors_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_constructors_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_constructors_run PRIVATE purr_box3d)
    # ...and a class whose objects have a body, all or some of them (web/tests/lower/body-under-base, body-on-some)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/body-under-base/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_body_under_base_run/game.purr" COPYONLY)
    purr_e2e_test(web_body_under_base_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_body_under_base_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_body_under_base_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/body-on-some/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_body_on_some_run/game.purr" COPYONLY)
    purr_e2e_test(web_body_on_some_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_body_on_some_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_body_on_some_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/physics-names/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_physics_names_run/game.purr" COPYONLY)
    purr_e2e_test(web_physics_names_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_physics_names_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_physics_names_run PRIVATE purr_box3d)
    # ...and its other queries (web/tests/lower/queries, queries2d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/queries/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_queries_run/game.purr" COPYONLY)
    purr_e2e_test(web_queries_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_queries_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_web_queries_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/queries2d/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_queries2d_run/game.purr" COPYONLY)
    purr_e2e_test(web_queries2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_queries2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_web_queries2d_run PRIVATE purr_box2d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/tilemap-seams/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_seams_run/game.purr" COPYONLY)
    purr_e2e_test(web_tilemap_seams_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_seams_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_web_tilemap_seams_run PRIVATE purr_box2d)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/tilemap-once/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_once_run/game.purr" COPYONLY)
    purr_e2e_test(web_tilemap_once_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_once_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_web_tilemap_once_run PRIVATE purr_box2d)
    # ...and one whose tiles the match changes, with the Tiles package (web/tests/lower/tilemap-dug)
    configure_file("${PROJECT_SOURCE_DIR}/web/tests/lower/tilemap-dug/expected.purr" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_dug_run/game.purr" COPYONLY)
    purr_e2e_test(web_tilemap_dug_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/web_tilemap_dug_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr" Tiles "${PROJECT_SOURCE_DIR}/packages/tiles/tiles.purr"
        "${PROJECT_SOURCE_DIR}/packages/tiles/layout.purr" "${PROJECT_SOURCE_DIR}/packages/tiles/places.purr"
        "${PROJECT_SOURCE_DIR}/packages/tiles/colliders.purr")
    target_link_libraries(purrc_e2e_web_tilemap_dug_run PRIVATE purr_box2d)
    # Physics2D.IgnoreCollision from code, in Unity: a pair ignored falls through, and one said to meet again is pushed out
    # (compiler/csharp/tests/identity-ignore2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-ignore2d/identity-ignore2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_ignore2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_ignore2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_ignore2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_ignore2d_run PRIVATE purr_box2d)
    # ...and Physics 2D's Layer Collision Matrix changed from code: layers set apart fall through, a row set back is
    # pushed out, and a pair of layers nothing changes stays (compiler/csharp/tests/identity-layers-live2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-layers-live2d/identity-layers-live2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_live2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_layers_live2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_layers_live2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_layers_live2d_run PRIVATE purr_box2d)
    # ...and a PurrRigidbody2D's mass and inertia read and set, its own and another's: Unity's numbers in the tick it starts
    # and after, and what's set moving it in that tick's step (compiler/csharp/tests/identity-weight2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-weight2d/identity-weight2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_weight2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_weight2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_weight2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_weight2d_run PRIVATE purr_box2d)
    # ...and a collider turned off and on from code: nothing meets it and no query finds it while it's off, a layer set
    # then leaves it off, and it comes back on on that layer (compiler/csharp/tests/identity-colliders-enabled)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-enabled/identity-colliders-enabled.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_enabled_run/game.purr" COPYONLY)
    purr_e2e_test(identity_colliders_enabled_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_enabled_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_colliders_enabled_run PRIVATE purr_box3d)
    # ...and one kept in a field, made a trigger from code: what rests on it falls through and is heard coming in and
    # going out, solid again, and off and on through the field (compiler/csharp/tests/identity-colliders-kept)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-kept/identity-colliders-kept.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_kept_run/game.purr" COPYONLY)
    purr_e2e_test(identity_colliders_kept_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_kept_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_colliders_kept_run PRIVATE purr_box3d)
    # ...and another object's, one at a time where it has several, by a field, a search and a query's hit
    # (compiler/csharp/tests/identity-colliders-others)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-others/identity-colliders-others.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others_run/game.purr" COPYONLY)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-others/yard.tprefab" "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others_run/yard.tprefab" COPYONLY)
    purr_e2e_test(identity_colliders_others_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others_run/game.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others_run/yard.tprefab"
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_colliders_others_run PRIVATE purr_box3d)
    # ...and moved by its object's Transform, as a collider under one is (compiler/csharp/tests/identity-moved), on what the
    # bake writes of a Unity prefab, with what it adds to a game whose code moves any (packages/CMakeLists.txt)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moved/identity-moved.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moved_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moved_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moved_run/game.purr" e2e/identity_moved_run_yard.tprefab
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr"
            "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box3D.purr" "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box3D.moved.purr")
    target_link_libraries(purrc_e2e_identity_moved_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moved2d/identity-moved2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moved2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moved2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moved2d_run/game.purr" e2e/identity_moved2d_run_yard.tprefab
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr"
            "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box2D.purr" "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box2D.moved.purr")
    target_link_libraries(purrc_e2e_identity_moved2d_run PRIVATE purr_box2d)
    # ...and colliders whose own size code sets (compiler/csharp/tests/identity-sizes-run)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-sizes-run/identity-sizes-run.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sizes_run/game.purr" COPYONLY)
    purr_e2e_test(identity_sizes_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sizes_run/game.purr" e2e/identity_sizes_run_yard.tprefab
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr"
            "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box3D.purr" "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box3D.sized.purr")
    target_link_libraries(purrc_e2e_identity_sizes_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-sizes-run2d/identity-sizes-run2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sizes2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_sizes2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sizes2d_run/game.purr" e2e/identity_sizes2d_run_yard.tprefab
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr"
            "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box2D.purr" "${PROJECT_BINARY_DIR}/packages/unity_glue/Unity.Box2D.sized.purr")
    target_link_libraries(purrc_e2e_identity_sizes2d_run PRIVATE purr_box2d)
    # ...and a PurrRigidbody sent to a place over a step (MovePosition, MoveRotation, Move): a kinematic one there to the bit
    # and still, carrying what rides it, and a dynamic one put there (compiler/csharp/tests/identity-moves)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moves/identity-moves.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moves_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_moves_run PRIVATE purr_box3d)
    # ...and another object's, sent and held by its constraints, and the own one looked up in the middle of a method
    # (compiler/csharp/tests/identity-moves-others)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moves-others/identity-moves-others.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_others_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moves_others_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_others_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_moves_others_run PRIVATE purr_box3d)
    # ...and a PurrRigidbody's constraints and freezeRotation set and read: the locks held from the step of the tick they're
    # set in, read back as Unity's numbers, any number the locks it has (compiler/csharp/tests/identity-constraints)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-constraints/identity-constraints.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_constraints_run/game.purr" COPYONLY)
    purr_e2e_test(identity_constraints_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_constraints_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_constraints_run PRIVATE purr_box3d)
    # ...and Unity's CharacterController moved by code (Move, isGrounded): the brief's walker held to a floor, walking,
    # jumping and landing, and predicted, set back and ticked again to the truth's hashes
    # (compiler/csharp/tests/identity-controller, with the glue unity.json adds a Unity project's game)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller/identity-controller.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_controller_run/game.purr" COPYONLY)
    purr_e2e_test(identity_controller_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_controller_run/game.purr"
        "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller/glue.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_controller_run PRIVATE purr_box3d)
    # ...and walked by SimpleMove, through a trigger and up a step, turned off, letting bodies through, a box on its
    # head (compiler/csharp/tests/identity-controller-meets)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller-meets/identity-controller-meets.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_controller_meets_run/game.purr" COPYONLY)
    purr_e2e_test(identity_controller_meets_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_controller_meets_run/game.purr"
        "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller/glue.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_controller_meets_run PRIVATE purr_box3d)
    # ...and walked by SimpleMove beside a trigger's Stays as the match is paused and slowed (identity-time-scale-held)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-time-scale-held/identity-time-scale-held.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_time_scale_held_run/game.purr" COPYONLY)
    purr_e2e_test(identity_time_scale_held_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_time_scale_held_run/game.purr"
        "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller/glue.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_time_scale_held_run PRIVATE purr_box3d)
    # ...and moved, set and read from a script on another object (compiler/csharp/tests/identity-kept-controllers)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-kept-controllers/identity-kept-controllers.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_controllers_run/game.purr" COPYONLY)
    purr_e2e_test(identity_kept_controllers_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_controllers_run/game.purr"
        "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-controller/glue.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_kept_controllers_run PRIVATE purr_box3d)
    # ...and a PurrRigidbody blown up (AddExplosionForce, from an overlap, as Unity 6 gives it), pushed at a point of its own
    # in each mode, how fast its points go, where its weight is centered and the nearest point of its bounds
    # (compiler/csharp/tests/identity-explosions)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-explosions/identity-explosions.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_explosions_run/game.purr" COPYONLY)
    purr_e2e_test(identity_explosions_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_explosions_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_explosions_run PRIVATE purr_box3d)
    # ...and PurrRigidbodies kept in a list: the corpus's magnet, which keeps what FindObjectsOfType<PurrRigidbody>() finds with
    # its tag and drops what's gone, a trigger's list of what is in it, and Unity's searches counting bodies
    # (compiler/csharp/tests/identity-body-lists)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-body-lists/identity-body-lists.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_body_lists_run/game.purr" COPYONLY)
    purr_e2e_test(identity_body_lists_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_body_lists_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_body_lists_run PRIVATE purr_box3d)
    # ...and a car driven through its PurrWheelColliders: a driver whose wheels are on objects of their own, every member
    # of a wheel through its own object's class and through a reference, on an object of another size, and what a wheel
    # is under and stands on (compiler/csharp/tests/identity-wheels)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-wheels/identity-wheels.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_wheels_run/game.purr" COPYONLY)
    purr_e2e_test(identity_wheels_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_wheels_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_wheels_run PRIVATE purr_box3d)
    # ...and cars driven by their pedals through PurrCar: by a class on the car, and by another object's references
    # (compiler/csharp/tests/identity-car)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-car/identity-car.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_car_run/game.purr" COPYONLY)
    purr_e2e_test(identity_car_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_car_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_car_run PRIVATE purr_box3d)
    # ...and 2D characters run through PurrCharacterController2D (compiler/csharp/tests/identity-character2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-character2d/identity-character2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_character2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_character2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_character2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_character2d_run PRIVATE purr_box2d)
    # ...and the package's PurrNavMeshAgent: one that chases by its own object's class, one its class moves, three another
    # object sends through its references, and one whose maker keeps it in the tick that makes it, on ground the game's code makes (compiler/csharp/tests/identity-agent)
    foreach(file identity-agent.purr.expected objects.tprefab)
        string(REPLACE "identity-agent.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-agent/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_agent_run/${to}" COPYONLY)
    endforeach()
    purr_e2e_test(identity_agent_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_agent_run/game.purr"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_agent_run/objects.tprefab" e2e/identity_agent_run_scene.purr
        PACKAGES Navigation "${PROJECT_SOURCE_DIR}/packages/navigation/navigation.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/walker.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/avoidance.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/agent.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/follower.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/cut.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/obstacle.purr"
        Geometry "${PROJECT_SOURCE_DIR}/packages/geometry/geometry.purr")
    # ...and Unity's NavMeshObstacle: a door that's shut and opened, one who goes through it and around a crate, one whose
    # Auto Repath is off, and the obstacles code gives objects and turns on (compiler/csharp/tests/identity-obstacle)
    foreach(file identity-obstacle.purr.expected objects.tprefab)
        string(REPLACE "identity-obstacle.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-obstacle/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_obstacle_run/${to}" COPYONLY)
    endforeach()
    purr_e2e_test(identity_obstacle_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_obstacle_run/game.purr"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_obstacle_run/objects.tprefab" e2e/identity_obstacle_run_scene.purr
        PACKAGES Navigation "${PROJECT_SOURCE_DIR}/packages/navigation/navigation.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/walker.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/avoidance.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/agent.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/follower.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/cut.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/obstacle.purr"
        Geometry "${PROJECT_SOURCE_DIR}/packages/geometry/geometry.purr")
    # ...and its NavMeshLink: a ladder over a gap, one who crosses by itself and one who leaps, the ladder pulled up, and the links
    # code gives objects (compiler/csharp/tests/identity-link)
    foreach(file identity-link.purr.expected objects.tprefab)
        string(REPLACE "identity-link.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-link/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_link_run/${to}" COPYONLY)
    endforeach()
    purr_e2e_test(identity_link_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_link_run/game.purr"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_link_run/objects.tprefab" e2e/identity_link_run_scene.purr
        PACKAGES Navigation "${PROJECT_SOURCE_DIR}/packages/navigation/navigation.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/walker.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/avoidance.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/agent.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/follower.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/cut.purr" "${PROJECT_SOURCE_DIR}/packages/navigation/obstacle.purr"
        "${PROJECT_SOURCE_DIR}/packages/navigation/link.purr"
        Geometry "${PROJECT_SOURCE_DIR}/packages/geometry/geometry.purr")
    # ...and Unity's Tilemap, with the Tiles package: tiles dug from under a crate, a class of tiles of the game's own, blocks and
    # boxes of them, and a cell's own color, matrix and collider (compiler/csharp/tests/identity-tilemap)
    foreach(file identity-tilemap.purr.expected objects.tprefab)
        string(REPLACE "identity-tilemap.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-tilemap/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_tilemap_run/${to}" COPYONLY)
    endforeach()
    purr_e2e_test(identity_tilemap_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/identity_tilemap_run/game.purr"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_tilemap_run/objects.tprefab" e2e/identity_tilemap_run_scene.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr" Tiles "${PROJECT_SOURCE_DIR}/packages/tiles/tiles.purr"
        "${PROJECT_SOURCE_DIR}/packages/tiles/layout.purr" "${PROJECT_SOURCE_DIR}/packages/tiles/places.purr"
        "${PROJECT_SOURCE_DIR}/packages/tiles/colliders.purr")
    target_link_libraries(purrc_e2e_identity_tilemap_run PRIVATE purr_box2d)
    # ...and Unity's NonAlloc queries into an array the class keeps: the corpus's separation, read to the count the call
    # returns, a ray into an array as long as what it meets and one shorter, and the other forms
    # (compiler/csharp/tests/identity-query-buffers)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-query-buffers/identity-query-buffers.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_query_buffers_run/game.purr" COPYONLY)
    purr_e2e_test(identity_query_buffers_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_query_buffers_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_query_buffers_run PRIVATE purr_box3d)
    # ...and the package's PurrRigidbody2D, the same way with the Box2D package (`GetComponent<PurrRigidbody2D>()` is the entity's
    # Box2D.Body): each ForceMode2D, the pushes along a body's own axes, a torque's, degrees as the Body's radians,
    # Kinematic, gravity, damping, sleep and the modes set and read. Its Purr is what
    # compiler/csharp/tests/identity-rigidbody2d lowers to
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-rigidbody2d/identity-rigidbody2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_rigidbody2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_rigidbody2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_rigidbody2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_rigidbody2d_run PRIVATE purr_box2d)
    # ...and an object turned off and on with its body, each package's way (compiler/csharp/tests/
    # identity-active-physics and -physics2d): out of the physics while off, no exit for it on Box3D as Unity's 3D
    # physics sends none, both exits on Box2D as Unity's 2D physics sends both, and the enter again as it's back; and a
    # child whose collider is part of a body above it (identity-active-parts): out of that body while it's off
    foreach(name IN ITEMS identity_active_physics identity_active_physics2d identity_active_parts)
        string(REPLACE "_" "-" folder "${name}")
        set(package Box3D)
        set(dir box3d)
        if(name MATCHES "2d$")
            set(package Box2D)
            set(dir box2d)
        endif()
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/${folder}/${folder}.purr.expected"
            "${CMAKE_CURRENT_BINARY_DIR}/${name}/game.purr" COPYONLY)
        purr_e2e_test(${name} SOURCES "${PROJECT_SOURCE_DIR}/packages/${dir}/bridge.c" "${CMAKE_CURRENT_BINARY_DIR}/${name}/game.purr"
            PACKAGES ${package} "${PROJECT_SOURCE_DIR}/packages/${dir}/${dir}.purr")
        target_link_libraries(purrc_e2e_${name} PRIVATE purr_${dir})
    endforeach()
    # ...and a PurrRigidbody2D sent to a place over a step (MovePosition, MoveRotation, MovePositionAndRotation), as Unity's
    # 2D sends one: a kinematic one there to the bit with the speed it had, carrying what rides it, and a dynamic one
    # where the step took it with gravity (compiler/csharp/tests/identity-moves2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moves2d/identity-moves2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moves2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_moves2d_run PRIVATE purr_box2d)
    # ...and another object's, and the own one looked up (compiler/csharp/tests/identity-moves-others2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-moves-others2d/identity-moves-others2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_others2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_moves_others2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_moves_others2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_moves_others2d_run PRIVATE purr_box2d)
    # ...and a PurrRigidbody2D pushed at a point (AddForceAtPosition), a point's speed (GetPointVelocity,
    # GetRelativePointVelocity) and its center of mass read, as Unity's 2D has them: the turn about the center over the
    # inertia, of the object's own body and another's (compiler/csharp/tests/identity-points2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-points2d/identity-points2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_points2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_points2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_points2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_points2d_run PRIVATE purr_box2d)
    # ...and the ground check and its family (IsTouching, IsTouchingLayers, GetContacts of a body, a collider and
    # Physics2D), as Unity's 2D answers them: a trigger from both sides, by layer (compiler/csharp/tests/identity-ground2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-ground2d/identity-ground2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_ground2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_ground2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_ground2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_ground2d_run PRIVATE purr_box2d)
    # ...and the same and a body's casts with a ContactFilter2D, which keeps what Unity's keeps: triggers, layers and the
    # normal's angle (compiler/csharp/tests/identity-filters2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-filters2d/identity-filters2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_filters2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_filters2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_filters2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_filters2d_run PRIVATE purr_box2d)
    # ...and the questions of a shape (OverlapPoint, ClosestPoint, Distance of a body, a collider and Physics2D), as
    # Unity's 2D answers them: no skin in a point, Unity's on polygons in the rest (compiler/csharp/tests/identity-shapes2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-shapes2d/identity-shapes2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_shapes2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_shapes2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_shapes2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_shapes2d_run PRIVATE purr_box2d)
    # ...and the casts of a collider's own shape (Cast of a collider and a body, a collider's Raycast), as Unity's 2D
    # answers them (compiler/csharp/tests/identity-casts2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-casts2d/identity-casts2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_casts2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_casts2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_casts2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_casts2d_run PRIVATE purr_box2d)
    # ...and a PurrRigidbody2D kept in a field (the entity's own Box2D.Body), and another entity's, as 3D's above
    # (compiler/csharp/tests/identity-kept-bodies2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-kept-bodies2d/identity-kept-bodies2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_bodies2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_kept_bodies2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_kept_bodies2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_kept_bodies2d_run PRIVATE purr_box2d)
    # ...and whether an object has a PurrRigidbody2D of its own, a Static one told from scenery's Body
    # (compiler/csharp/tests/identity-own-body2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-own-body2d/identity-own-body2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_own_body2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_own_body2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_own_body2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_own_body2d_run PRIVATE purr_box2d)
    # ...and a method of another object that uses that object's own PurrRigidbody2D, as 3D's above: each handed that
    # entity's Box2D.Body (compiler/csharp/tests/identity-reach-bodies2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-reach-bodies2d/identity-reach-bodies2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_reach_bodies2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_reach_bodies2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_reach_bodies2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_reach_bodies2d_run PRIVATE purr_box2d)
    # ...and a method and a lambda subscribed to a C# event that use their own object's PurrRigidbody2D, each handed the
    # subscriber's Box2D.Body by the raise (compiler/csharp/tests/identity-events-bodies2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-events-bodies2d/identity-events-bodies2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_events_bodies2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_events_bodies2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_events_bodies2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_events_bodies2d_run PRIVATE purr_box2d)
    # ...and Unity's Collider2D turned off and on, the object's CollisionFilter, and made a trigger or solid
    # (compiler/csharp/tests/identity-colliders2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders2d/identity-colliders2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_colliders2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_colliders2d_run PRIVATE purr_box2d)
    # ...and a Collider2D's PhysicsMaterial2D and offset set from code (compiler/csharp/tests/identity-materials2d);
    # e2e/identity_materials2d_shape.purr gives each object the UnityCollider2DShape a Unity project's build would
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-materials2d/identity-materials2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_materials2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_materials2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_materials2d_run/game.purr"
        "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_materials2d_shape.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_materials2d_run PRIVATE purr_box2d)
    # ...and a PlatformEffector2D's Rotational Offset set from code, Unity's drop-through
    # (compiler/csharp/tests/identity-platform-turned); e2e/identity_platform_turned_effector.purr gives the Ledge the
    # UnityPlatformEffector2D a Unity project's build would
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-platform-turned/identity-platform-turned.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_platform_turned_run/game.purr" COPYONLY)
    purr_e2e_test(identity_platform_turned_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_platform_turned_run/game.purr"
        "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_platform_turned_effector.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_platform_turned_run PRIVATE purr_box2d)
    # ...and each other member of one set from code (compiler/csharp/tests/identity-platform-members)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-platform-members/identity-platform-members.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_platform_members_run/game.purr" COPYONLY)
    purr_e2e_test(identity_platform_members_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_platform_members_run/game.purr"
        "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_platform_members_effector.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_platform_members_run PRIVATE purr_box2d)
    # ...and another object's, moved and given a material too, a polygon of two pieces as one, and another's platform
    # turned over (compiler/csharp/tests/identity-colliders-others2d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-others2d/identity-colliders-others2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others2d_run/game.purr" COPYONLY)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-colliders-others2d/yard.tprefab" "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others2d_run/yard.tprefab" COPYONLY)
    purr_e2e_test(identity_colliders_others2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others2d_run/game.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_colliders_others2d_run/yard.tprefab"
        e2e/identity_purr_joints2d_run_scene.purr
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_colliders_others2d_run PRIVATE purr_box2d)
    # ...and Unity's Physics queries, the same way (compiler/csharp/tests/identity-queries): a ground check, triggers,
    # the casts, the overlaps and the layers, each answer worked out by hand from the scene; e2e/identity_queries_layer.purr
    # puts the ledge on its layer, as a Unity project's build would
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-queries/identity-queries.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_queries_run/game.purr" COPYONLY)
    purr_e2e_test(identity_queries_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_queries_run/game.purr" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_queries_layer.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_queries_run PRIVATE purr_box3d)
    # ...and the sweeps of a Rigidbody (SweepTest, SweepTestAll), as Unity's answers them (compiler/csharp/tests/identity-sweeps)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-sweeps/identity-sweeps.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sweeps_run/game.purr" COPYONLY)
    purr_e2e_test(identity_sweeps_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_sweeps_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_sweeps_run PRIVATE purr_box3d)
    # ...and Unity's Physics2D queries, the same way with the Box2D package (compiler/csharp/tests/identity-queries2d):
    # a ground check of a layer, triggers, a ray that starts in one, the casts, the overlaps and gravity. The ledge is
    # on its layer in the scene itself, its filter as the build bakes one
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-queries2d/identity-queries2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_queries2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_queries2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_queries2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_queries2d_run PRIVATE purr_box2d)
    # ...and Unity's collision and trigger messages (compiler/csharp/tests/identity-touches): a crate that lands, a
    # ball through a coin's trigger, each message heard once, with what Unity hands it
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-touches/identity-touches.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touches_run/game.purr" COPYONLY)
    purr_e2e_test(identity_touches_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touches_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_touches_run PRIVATE purr_box3d)
    # ...and Unity's Stay messages (compiler/csharp/tests/identity-stays): when each runs, a tick at a time, against
    # when Unity's PhysX sends them
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-stays/identity-stays.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_stays_run/game.purr" COPYONLY)
    purr_e2e_test(identity_stays_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_stays_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_stays_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-stays2d/identity-stays2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_stays2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_stays2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_stays2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_stays2d_run PRIVATE purr_box2d)
    # What a Stay costs a pair a tick, 3D and 2D (identity-stays-cost and -cost2d)
    foreach(d "" "2d")
        set(box box3d)
        set(Box Box3D)
        if(d STREQUAL "2d")
            set(box box2d)
            set(Box Box2D)
        endif()
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-stays-cost${d}/identity-stays-cost${d}.purr.expected"
            "${CMAKE_CURRENT_BINARY_DIR}/identity_stays_cost${d}/game.purr" COPYONLY)
        purr_e2e_test(identity_stays_cost${d} SOURCES "${PROJECT_SOURCE_DIR}/packages/${box}/bridge.c"
            "${CMAKE_CURRENT_BINARY_DIR}/identity_stays_cost${d}/game.purr"
            PACKAGES ${Box} "${PROJECT_SOURCE_DIR}/packages/${box}/${box}.purr")
        target_link_libraries(purrc_e2e_identity_stays_cost${d} PRIVATE purr_${box})
        set_tests_properties(purrc_e2e_identity_stays_cost${d} PROPERTIES TIMEOUT 300)
    endforeach()
    # ...and a script on a child collider's object (compiler/csharp/tests/identity-hits, -hits2d): a hitbox that
    # damages, a ground sensor that counts, a child's solid box that hears a trigger's touch and no collision in 3D and
    # both in 2D. With what the bake writes on such a part (e2e/identity_hits*_marks.purr) and the glue unity.json adds a
    # game that has one, its "partsSource" taken from the file as it is (compiler/cli/unity_physics.inc, parts_glue)
    foreach(dimension 2 3)
        set(parts_json "${PROJECT_SOURCE_DIR}/packages/box${dimension}d/unity.json")
        set(parts_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.parts.purr")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${parts_json}")
        file(READ "${parts_json}" parts_rules)
        set(parts_text "// From packages/box${dimension}d/unity.json's partsSource: what a Unity project's game with such a part has\n")
        string(JSON parts_lines LENGTH "${parts_rules}" partsSource)
        math(EXPR parts_last "${parts_lines} - 1")
        foreach(parts_line RANGE ${parts_last})
            string(JSON parts_said GET "${parts_rules}" partsSource ${parts_line})
            string(APPEND parts_text "${parts_said}\n")
        endforeach()
        # Written when it changed alone, so a configure that changed nothing compiles nothing again
        set(parts_was "")
        if(EXISTS "${parts_glue}")
            file(READ "${parts_glue}" parts_was)
        endif()
        if(NOT parts_was STREQUAL parts_text)
            file(WRITE "${parts_glue}" "${parts_text}")
        endif()
        set(parts_name identity_hits_run)
        set(parts_folder identity-hits)
        set(parts_marks identity_hits_marks)
        if(dimension EQUAL 2)
            set(parts_name identity_hits2d_run)
            set(parts_folder identity-hits2d)
            set(parts_marks identity_hits2d_marks)
        endif()
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/${parts_folder}/${parts_folder}.purr.expected"
            "${CMAKE_CURRENT_BINARY_DIR}/${parts_name}/game.purr" COPYONLY)
        purr_e2e_test(${parts_name} SOURCES "${PROJECT_SOURCE_DIR}/packages/box${dimension}d/bridge.c"
            "${CMAKE_CURRENT_BINARY_DIR}/${parts_name}/game.purr" "${parts_glue}"
            "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${parts_marks}.purr"
            PACKAGES Box${dimension}D "${PROJECT_SOURCE_DIR}/packages/box${dimension}d/box${dimension}d.purr")
        target_link_libraries(purrc_e2e_${parts_name} PRIVATE purr_box${dimension}d)
    endforeach()
    # ...and one whose collider the game's code makes a trigger and solid again (compiler/csharp/tests/identity-hits-switched),
    # with what the bake writes on it (e2e/identity_hits_switched_marks.purr) and unity.json's "partsSwitchedSource"
    set(parts_json "${PROJECT_SOURCE_DIR}/packages/box3d/unity.json")
    set(parts_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.switched.purr")
    file(READ "${parts_json}" parts_rules)
    set(parts_text "// From packages/box3d/unity.json's partsSwitchedSource\n")
    string(JSON parts_lines LENGTH "${parts_rules}" partsSwitchedSource)
    math(EXPR parts_last "${parts_lines} - 1")
    foreach(parts_line RANGE ${parts_last})
        string(JSON parts_said GET "${parts_rules}" partsSwitchedSource ${parts_line})
        string(APPEND parts_text "${parts_said}\n")
    endforeach()
    file(CONFIGURE OUTPUT "${parts_glue}" CONTENT "${parts_text}" @ONLY)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-hits-switched/identity-hits-switched.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_hits_switched_run/game.purr" COPYONLY)
    purr_e2e_test(identity_hits_switched_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_hits_switched_run/game.purr" "${parts_glue}"
        "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_hits_switched_marks.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_hits_switched_run PRIVATE purr_box3d)
    # ...and Unity's OnJointBreak (compiler/csharp/tests/identity-joint-breaks): welds that break under their boxes,
    # each heard once by the box's object, with the force the weld held
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-joint-breaks/identity-joint-breaks.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joint_breaks_run/game.purr" COPYONLY)
    purr_e2e_test(identity_joint_breaks_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joint_breaks_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_joint_breaks_run PRIVATE purr_box3d)
    # ...and the package's 2D joints from code (compiler/csharp/tests/identity-purr-joints2d): found by GetComponent,
    # read, changed, broken and destroyed, on rigs as the bake writes them (rigs.tprefab)
    foreach(file identity-purr-joints2d.purr.expected rigs.tprefab)
        string(REPLACE "identity-purr-joints2d.purr.expected" "game.purr" to "${file}")
        configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-purr-joints2d/${file}" "${CMAKE_CURRENT_BINARY_DIR}/identity_purr_joints2d_run/${to}" COPYONLY)
    endforeach()
    # ...with the glue unity.json adds every Unity project's game with Box2D (its "source", taken from the file as it
    # is), which starts a body where its Transform is, and a joint's own static body turned as the object is
    set(glue2d_json "${PROJECT_SOURCE_DIR}/packages/box2d/unity.json")
    set(glue2d "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box2D.purr")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${glue2d_json}")
    file(READ "${glue2d_json}" glue2d_rules)
    set(glue2d_text "// From packages/box2d/unity.json's source: what a Unity project's game with Box2D has\n")
    string(JSON glue2d_lines LENGTH "${glue2d_rules}" source)
    math(EXPR glue2d_last "${glue2d_lines} - 1")
    foreach(glue2d_line RANGE ${glue2d_last})
        string(JSON glue2d_said GET "${glue2d_rules}" source ${glue2d_line})
        string(APPEND glue2d_text "${glue2d_said}\n")
    endforeach()
    set(glue2d_was "")
    if(EXISTS "${glue2d}")
        file(READ "${glue2d}" glue2d_was)
    endif()
    if(NOT glue2d_was STREQUAL glue2d_text)
        file(WRITE "${glue2d}" "${glue2d_text}")
    endif()
    purr_e2e_test(identity_purr_joints2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_purr_joints2d_run/game.purr" "${CMAKE_CURRENT_BINARY_DIR}/identity_purr_joints2d_run/rigs.tprefab"
        "${glue2d}" e2e/identity_purr_joints2d_run_scene.purr
        WARNINGS "system 'PartOfTheBodyAbove' never runs: no entity matches its parameters"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_purr_joints2d_run PRIVATE purr_box2d)
    # ...and Unity's joints from code (compiler/csharp/tests/identity-joints-code): made by AddComponent, found by
    # GetComponent, read, changed, connected and destroyed, the same from a snapshot and from the match's bytes
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-joints-code/identity-joints-code.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_code_run/game.purr" COPYONLY)
    purr_e2e_test(identity_joints_code_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_code_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_joints_code_run PRIVATE purr_box3d)
    # ...and their springs (compiler/csharp/tests/identity-joints-springs): a hinge's and a SpringJoint's, made, read
    # and changed, each the package's drive beside the joint
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-joints-springs/identity-joints-springs.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_springs_run/game.purr" COPYONLY)
    purr_e2e_test(identity_joints_springs_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_springs_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_joints_springs_run PRIVATE purr_box3d)
    # ...and a ConfigurableJoint's drives (compiler/csharp/tests/identity-joints-drives): set and read, each the package's
    # drive beside the joint, each box's joint given as the build would (e2e/identity_joints_drives_joints.purr)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-joints-drives/identity-joints-drives.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_drives_run/game.purr" COPYONLY)
    purr_e2e_test(identity_joints_drives_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_joints_drives_run/game.purr"
        "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_joints_drives_joints.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_joints_drives_run PRIVATE purr_box3d)

    # ...and the package's Touched, Parted and Hit heard by a simulated class in our own terms: by interface
    # (IOnTouched) and under a name of its own (compiler/csharp/tests/identity-touched-faces)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-touched-faces/identity-touched-faces.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched_faces_run/game.purr" COPYONLY)
    purr_e2e_test(identity_touched_faces_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched_faces_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_touched_faces_run PRIVATE purr_box3d)
    # ...and Unity's 2D collision and trigger messages (compiler/csharp/tests/identity-touches2d), the same with Box2D
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-touches2d/identity-touches2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touches2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_touches2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touches2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_touches2d_run PRIVATE purr_box2d)
    # ...and the physics' events in Unity's words (compiler/csharp/tests/identity-touched, -touched2d): `Touched`'s
    # `other` a GameObject, its colliders Colliders, `relativeVelocity` and `contacts` worked out where read
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-touched/identity-touched.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched_run/game.purr" COPYONLY)
    purr_e2e_test(identity_touched_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_touched_run PRIVATE purr_box3d)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-touched2d/identity-touched2d.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched2d_run/game.purr" COPYONLY)
    purr_e2e_test(identity_touched2d_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box2d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_touched2d_run/game.purr"
        PACKAGES Box2D "${PROJECT_SOURCE_DIR}/packages/box2d/box2d.purr")
    target_link_libraries(purrc_e2e_identity_touched2d_run PRIVATE purr_box2d)
    # ...and a ray through the player's pointer, the ray the owner's input, the query the simulation's
    # (compiler/csharp/tests/identity-screen-physics)
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-screen-physics/identity-screen-physics.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_physics_run/game.purr" COPYONLY)
    purr_e2e_test(identity_screen_physics_run SOURCES "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c"
        "${CMAKE_CURRENT_BINARY_DIR}/identity_screen_physics_run/game.purr"
        PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
    target_link_libraries(purrc_e2e_identity_screen_physics_run PRIVATE purr_box3d)
endif()
# [Flags] enums (Purr's `flags enum`): every operator, test, cast and text of one, tick by tick against what C# itself
# gives for the same files: identity-flags.csharp.expected, a C header that purr-cs writes by running the C# as plain
# C# and that its tests hold to it (compiler/csharp/Cli/PlainRun.cs)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-flags/identity-flags.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_flags/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-flags/identity-flags.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_flags/identity_flags_csharp.h" COPYONLY)
purr_e2e_test(identity_flags SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_flags/game.purr")
target_include_directories(purrc_e2e_identity_flags PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/identity_flags")
# C#'s own statements and forms in a simulated class (`do ... while`, patterns, switch expressions, tuples,
# deconstruction, local functions, `ref` locals), held tick by tick to what C# gives for the same files, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/forms-run/forms-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/forms_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/forms-run/forms-run.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/forms_run/forms_run_csharp.h" COPYONLY)
purr_e2e_test(forms_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/forms_run/game.purr")
target_include_directories(purrc_e2e_forms_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/forms_run")
# The code gameplay scripts are mostly made of (an inventory, a flood fill, sorting by hand, helpers, text, movement, a
# state machine), held tick by tick to what C# gives for the same files, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/idioms-run/idioms-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/idioms_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/idioms-run/idioms-run.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/idioms_run/idioms_run_csharp.h" COPYONLY)
purr_e2e_test(idioms_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/idioms_run/game.purr")
target_include_directories(purrc_e2e_idioms_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/idioms_run")
# ...and more of it, with .NET's own for tables, whole arrays and the values of an enum
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/idioms-more/idioms-more.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/idioms_more/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/idioms-more/idioms-more.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/idioms_more/idioms_more_csharp.h" COPYONLY)
purr_e2e_test(idioms_more SOURCES "${CMAKE_CURRENT_BINARY_DIR}/idioms_more/game.purr")
target_include_directories(purrc_e2e_idioms_more PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/idioms_more")
# ...and arrays of two and three dimensions
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/arrays-many/arrays-many.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/arrays_many/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/arrays-many/arrays-many.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/arrays_many/arrays_many_csharp.h" COPYONLY)
purr_e2e_test(arrays_many SOURCES "${CMAKE_CURRENT_BINARY_DIR}/arrays_many/game.purr")
target_include_directories(purrc_e2e_arrays_many PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/arrays_many")
# ...and the calls of .NET's own that gameplay code makes
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-calls/dotnet-calls.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_calls/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-calls/dotnet-calls.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_calls/dotnet_calls_csharp.h" COPYONLY)
purr_e2e_test(dotnet_calls SOURCES "${CMAKE_CURRENT_BINARY_DIR}/dotnet_calls/game.purr")
target_include_directories(purrc_e2e_dotnet_calls PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/dotnet_calls")
# ...and everyday C# over what a class keeps: filtered loops that change it, get-or-add, an enum's names, a wait in a field
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-kept/dotnet-kept.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_kept/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-kept/dotnet-kept.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_kept/dotnet_kept_csharp.h" COPYONLY)
purr_e2e_test(dotnet_kept SOURCES "${CMAKE_CURRENT_BINARY_DIR}/dotnet_kept/game.purr")
target_include_directories(purrc_e2e_dotnet_kept PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/dotnet_kept")

# Everyday C# that stands for longer C# (a method named for a lambda, `goto case`, a local function of the class's)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-longer/dotnet-longer.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_longer/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/dotnet-longer/dotnet-longer.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/dotnet_longer/dotnet_longer_csharp.h" COPYONLY)
purr_e2e_test(dotnet_longer SOURCES "${CMAKE_CURRENT_BINARY_DIR}/dotnet_longer/game.purr")
target_include_directories(purrc_e2e_dotnet_longer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/dotnet_longer")
# ...and a local that names one of a list's elements or none: the best so far, a search, `null`
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-found/data-found.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_found/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-found/data-found.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_found/data_found_csharp.h" COPYONLY)
purr_e2e_test(data_found SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_found/game.purr")
target_include_directories(purrc_e2e_data_found PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_found")
# ...and a list picked from a list, whose elements are changed through it
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-picked/data-picked.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_picked/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-picked/data-picked.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_picked/data_picked_csharp.h" COPYONLY)
purr_e2e_test(data_picked SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_picked/game.purr")
target_include_directories(purrc_e2e_data_picked PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_picked")
# ...and a dictionary's value, changed through a loop's name or TryGetValue's
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-mapped/data-mapped.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_mapped/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-mapped/data-mapped.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_mapped/data_mapped_csharp.h" COPYONLY)
purr_e2e_test(data_mapped SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_mapped/game.purr")
target_include_directories(purrc_e2e_data_mapped PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_mapped")
# ...and an object moved from one list, queue or dictionary to another
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-moved/data-moved.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_moved/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-moved/data-moved.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_moved/data_moved_csharp.h" COPYONLY)
purr_e2e_test(data_moved SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_moved/game.purr")
target_include_directories(purrc_e2e_data_moved PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_moved")
# ...and an object used after it is stored, a name whose number changes
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-stored/data-stored.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_stored/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-stored/data-stored.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_stored/data_stored_csharp.h" COPYONLY)
purr_e2e_test(data_stored SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_stored/game.purr")
target_include_directories(purrc_e2e_data_stored PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_stored")
# An object that may not be there: asked for by `?.`, `is { }`, `??` and by methods that give one or null, held tick by
# tick to what C# gives for the same files, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-none/data-none.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_none/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-none/data-none.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_none/data_none_csharp.h" COPYONLY)
purr_e2e_test(data_none SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_none/game.purr")
target_include_directories(purrc_e2e_data_none PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_none")
# Lists of data classes in lists of data classes, changed where they are, against C#'s own values
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-nested/data-nested.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_nested/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-nested/data-nested.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_nested/data_nested_csharp.h" COPYONLY)
purr_e2e_test(data_nested SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_nested/game.purr")
target_include_directories(purrc_e2e_data_nested PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_nested")
# Lists handed to methods (compiler/csharp/Lowering/Lowerer.ReadAs.Interfaces.cs, Lowerer.Collections.Methods.cs)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/lists-handed/lists-handed.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/lists_handed/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/lists-handed/lists-handed.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/lists_handed/lists_handed_csharp.h" COPYONLY)
purr_e2e_test(lists_handed SOURCES "${CMAKE_CURRENT_BINARY_DIR}/lists_handed/game.purr")
target_include_directories(purrc_e2e_lists_handed PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/lists_handed")
# A data-class parameter tested for null (compiler/csharp/Lowering/Lowerer.ReadAs.There.cs)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-there/data-there.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_there/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-there/data-there.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_there/data_there_csharp.h" COPYONLY)
purr_e2e_test(data_there SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_there/game.purr")
target_include_directories(purrc_e2e_data_there PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_there")
# An object passed on from method to method, against C#
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-passed/data-passed.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_passed/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-passed/data-passed.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_passed/data_passed_csharp.h" COPYONLY)
purr_e2e_test(data_passed SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_passed/game.purr")
target_include_directories(purrc_e2e_data_passed PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_passed")
# A set and a list compared and met, and a list from a place on, held tick by tick to what C# gives, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/set-lists/set-lists.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/set_lists/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/set-lists/set-lists.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/set_lists/set_lists_csharp.h" COPYONLY)
purr_e2e_test(set_lists SOURCES "${CMAKE_CURRENT_BINARY_DIR}/set_lists/game.purr")
target_include_directories(purrc_e2e_set_lists PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/set_lists")
# An object handed to a method, or a constructor, that keeps it, held tick by tick to what C# gives, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-handed/data-handed.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_handed/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/data-handed/data-handed.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/data_handed/data_handed_csharp.h" COPYONLY)
purr_e2e_test(data_handed SOURCES "${CMAKE_CURRENT_BINARY_DIR}/data_handed/game.purr")
target_include_directories(purrc_e2e_data_handed PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/data_handed")
# .NET's collections in a simulated class (a queue, a stack, a list sorted, searched and cut, a dictionary, a set, with
# the methods C# has for each), held tick by tick to what C# gives for the same files, as above, and each answer to
# its twin written by hand in loops in the same class
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/collections-run/collections-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/collections_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/collections-run/collections-run.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/collections_run/collections_run_csharp.h" COPYONLY)
purr_e2e_test(collections_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/collections_run/game.purr")
target_include_directories(purrc_e2e_collections_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/collections_run")
# LINQ in a simulated class, each chain one loop (every step and end the lowering writes, over a list, an array, a
# queue, a stack, a set, a dictionary and Enumerable.Range), held tick by tick to what C# gives for the same files, as
# above, a float and a double to the bit
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/linq-run/linq-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/linq_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/linq-run/linq-run.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/linq_run/linq_run_csharp.h" COPYONLY)
purr_e2e_test(linq_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/linq_run/game.purr")
target_include_directories(purrc_e2e_linq_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/linq_run")
# C# 12's collection expressions in a simulated class (compiler/csharp/tests/listed-run): `[]`, `[1, 2]` and
# `[..a, b]` in every place one goes, held tick by tick to what C# gives for the same files, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/listed-run/listed-run.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/listed_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/listed-run/listed-run.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/listed_run/listed_run_csharp.h" COPYONLY)
purr_e2e_test(listed_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/listed_run/game.purr")
target_include_directories(purrc_e2e_listed_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/listed_run")
# LINQ's rest in a simulated class (compiler/csharp/tests/linq-more): text in order, held tick by tick to what C#
# gives for the same files, as above
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/linq-more/linq-more.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/linq_more_run/game.purr" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/linq-more/linq-more.csharp.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/linq_more_run/linq_more_run_csharp.h" COPYONLY)
purr_e2e_test(linq_more_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/linq_more_run/game.purr")
target_include_directories(purrc_e2e_linq_more_run PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/linq_more_run")
# Unity.Mathematics' vectors of bools (`a < b` of two vectors, math.any, math.all, math.select), which the lowering
# writes as what Purr has: every answer is the one C gives part by part, a NaN and a negative zero among the values
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/bool-vectors/bool-vectors.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/bool_vectors_run/game.purr" COPYONLY)
purr_e2e_test(bool_vectors_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/bool_vectors_run/game.purr")
# GetHashCode and math.hash, each the number Unity gives
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/hashes/hashes.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/hashes_run/game.purr" COPYONLY)
purr_e2e_test(hashes_run SOURCES "${CMAKE_CURRENT_BINARY_DIR}/hashes_run/game.purr")
# ...and what a reach of a place in the world keeps: the code's own entity's Transform and no other for its own
# (`transform.forward`), every offered one for another entity's (`target.transform.position`)
add_test(NAME purrc_transform_kept_places
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DFIXTURES=${PROJECT_SOURCE_DIR}/compiler/csharp/tests"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/transform_kept_places"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/transform_kept_places.cmake")
purr_e2e_test(visibility_patches) # Deferred per-component edits compose before the first projection
purr_e2e_test(visibility_groups) # Shared audiences, whole-component restrictions and scene inheritance
purr_e2e_test(visibility_projection SOURCES e2e/visibility_projection.purr e2e/visibility_projection_c.c)
# No Destroyed handlers: destroy_at calls the visibility journal immediately after a line comment.
purr_add_game(purrc_e2e_visibility_groups_split SPLIT_PLUMBING SPLIT_CODE
    SOURCES e2e/visibility_groups.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/visibility_groups_test.c)
target_include_directories(purrc_e2e_visibility_groups_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_visibility_groups_split COMMAND purrc_e2e_visibility_groups_split)
# A game with transform hierarchies hashes its rows as any does, and its links and anchors as one section: the same
# hashes with every one worked out twice (from what's kept and from the rows), and with nothing kept between them
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_projection_${variant} SOURCES e2e/visibility_projection.purr e2e/visibility_projection_c.c
        NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_projection_test.c")
    target_include_directories(purrc_e2e_visibility_projection_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_projection_${variant} COMMAND purrc_e2e_visibility_projection_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_projection_checked PRIVATE PURR_CLIENT_SPANS_CHECK)
target_compile_definitions(purrc_e2e_visibility_projection_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
purr_e2e_test(visibility_inputs) # Whose inputs a player is told: nothing hidden that they have nothing to do with keeps one back
foreach(variant HIDES SHUTS BLASTS WATCHED) # ...but where they change who sees what, or any object; and with cameras read, in a game built for an engine
    string(TOLOWER "purrc_e2e_visibility_inputs_${variant}" target)
    set(embed)
    if(variant STREQUAL WATCHED)
        set(embed EMBED)
    endif()
    purr_add_game(${target} ${embed} SOURCES e2e/visibility_inputs.purr NAME game DEFINES ${variant}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/visibility_inputs_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE ${variant})
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(visibility_lists) # A projection's lists read back in runs, the heap as element by element left it
purr_e2e_test(visibility_plain_hash) # Non-heapy projection hashes and input masks past 256 players, NaNs, [Native], overrides, holes and snaps
purr_e2e_test(visibility_route_all) # Heapy route_all_sum/route_all_seen transitions, holes, scene toggles and rollbacks
purr_add_game(purrc_e2e_visibility_route_all_checked SOURCES e2e/visibility_route_all.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_route_all_test.c")
target_include_directories(purrc_e2e_visibility_route_all_checked PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_visibility_route_all_checked PRIVATE PURR_CLIENT_SPANS_CHECK)
add_test(NAME purrc_e2e_visibility_route_all_checked COMMAND purrc_e2e_visibility_route_all_checked)
purr_e2e_test(visibility_frame_reuse) # Session stored_frame inline/heap reuse, all_empty/all_full/changing masks, local events and journals
purr_e2e_test(stable_main)

purr_e2e_test(stable_async)

purr_e2e_test(canonical_rows SOURCES e2e/canonical_rows.purr e2e/canonical_rows_c.c)

# Chunks at rest ([Rests], compiler/src/rest_codegen.inc), and in a build that runs each and ends the program where one
# that would have been left alone changes
purr_e2e_test(rests)
purr_add_game(purrc_e2e_rests_checked SOURCES e2e/rests.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/rests_test.c")
target_include_directories(purrc_e2e_rests_checked PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_rests_checked PRIVATE PURR_REST_CHECKS=1)
add_test(NAME purrc_e2e_rests_checked COMMAND purrc_e2e_rests_checked)
# ...and with its C in several files, as a large game's release build is (a debugger's, SPLIT_PLUMBING, runs every row),
# and as Play in an engine's editor builds it, which leaves the same alone
purr_add_game(purrc_e2e_rests_split SPLIT_CODE SOURCES e2e/rests.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/rests_test.c")
target_include_directories(purrc_e2e_rests_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_rests_split COMMAND purrc_e2e_rests_split)
purr_add_game(purrc_e2e_rests_play ENGINE_DEV SOURCES e2e/rests.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/rests_test.c")
target_include_directories(purrc_e2e_rests_play PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_rests_play COMMAND purrc_e2e_rests_play)
if(PURR_PLATFORM)
    foreach(target purrc_e2e_rests purrc_e2e_rests_checked purrc_e2e_rests_split purrc_e2e_rests_play)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_RESTS_THREADS=1)
    endforeach()
endif()

purr_e2e_test(stable_entities) # Stable causal IDs, canonical cross-archetype queries and private spawn omission
# A function that takes a block, written into code with fewer places than its own, and its block into a loop of a
# function with fewer than the caller's: a cause's counts have room for both (each stopped the program before)
purr_e2e_test(copied_causes)
# ...and its places are numbered on from its caller's at each call: what the caller makes is the same entity however
# often the function sent before (two worlds that differ in nothing else)
purr_e2e_test(copied_sites)

purr_e2e_test(visibility_predicted) # A client's tick of its projection: its hidden spawns, groups and [Native] fields as the server's projection has them
purr_add_game(purrc_e2e_visibility_embed EMBED SOURCES e2e/visibility_embed.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_embed_test.c")
target_include_directories(purrc_e2e_visibility_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_visibility_embed COMMAND purrc_e2e_visibility_embed)
purr_e2e_test(visibility_hash_memo) # Projection hashes kept for what didn't change: every change shows
# The same game and test with nothing kept from one projection hash to the next: the same hashes
purr_add_game(purrc_e2e_visibility_hash_memo_off SOURCES e2e/visibility_hash_memo.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_hash_memo_test.c")
target_include_directories(purrc_e2e_visibility_hash_memo_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_visibility_hash_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
add_test(NAME purrc_e2e_visibility_hash_memo_off COMMAND purrc_e2e_visibility_hash_memo_off)
# Heaps of their own and runs on threads in a game that hides state: one thread's world, projections the same
# wherever values are; again with every projection hash worked out twice, and with nothing kept between hashes
purr_e2e_test(visibility_runs)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_visibility_runs PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_visibility_runs PRIVATE PURR_VISIBILITY_RUNS_THREADS=1)
endif()
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_runs_${variant} SOURCES e2e/visibility_runs.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_runs_test.c")
    target_include_directories(purrc_e2e_visibility_runs_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_runs_${variant} COMMAND purrc_e2e_visibility_runs_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_runs_checked PRIVATE PURR_CLIENT_SPANS_CHECK)
target_compile_definitions(purrc_e2e_visibility_runs_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
# Projection hashes kept 64 rows at a time: what could change a piece's rows while it's passed over, one change at a
# time, each tick's hashes against a copy's with nothing kept, and repairs from what's kept against the rows'
purr_e2e_test(visibility_pieces)
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_pieces_${variant} SOURCES e2e/visibility_pieces.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_pieces_test.c")
    target_include_directories(purrc_e2e_visibility_pieces_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_pieces_${variant} COMMAND purrc_e2e_visibility_pieces_${variant})
endforeach()
# (and every piece's pages made once each by a sort, as a piece's past 512 of them are)
target_compile_definitions(purrc_e2e_visibility_pieces_checked PRIVATE PURR_CLIENT_SPANS_CHECK PURR_CLIENT_ONCE_MOST=4u)
target_compile_definitions(purrc_e2e_visibility_pieces_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
# ...and by blocks smaller than a page: a block changed where it is beside a neighbour's in its page, a block let go
# and another made where it was, the directory of groups packed, an entity's slot made again and its snaps
purr_e2e_test(visibility_blocks)
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_blocks_${variant} SOURCES e2e/visibility_blocks.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_blocks_test.c")
    target_include_directories(purrc_e2e_visibility_blocks_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_blocks_${variant} COMMAND purrc_e2e_visibility_blocks_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_blocks_checked PRIVATE PURR_CLIENT_SPANS_CHECK PURR_CLIENT_ONCE_MOST=4u)
target_compile_definitions(purrc_e2e_visibility_blocks_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
# ...and by the pages written since the check before: blocks and slots beside others in their pages, changed in one
# tick and the next, ticks not checked between, a world taken back
purr_e2e_test(visibility_walks)
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_walks_${variant} SOURCES e2e/visibility_walks.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_walks_test.c")
    target_include_directories(purrc_e2e_visibility_walks_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_walks_${variant} COMMAND purrc_e2e_visibility_walks_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_walks_checked PRIVATE PURR_CLIENT_SPANS_CHECK)
target_compile_definitions(purrc_e2e_visibility_walks_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
# ...and containers too big for one chunk of their list, hashed as trees of their chunks, and the rows of a piece read
# again looked at one by one: each tick's hashes also against the player's own world's, loaded from what it's sent
purr_e2e_test(visibility_trees)
foreach(variant checked memo_off)
    purr_add_game(purrc_e2e_visibility_trees_${variant} SOURCES e2e/visibility_trees.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_trees_test.c")
    target_include_directories(purrc_e2e_visibility_trees_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_trees_${variant} COMMAND purrc_e2e_visibility_trees_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_trees_checked PRIVATE PURR_CLIENT_SPANS_CHECK PURR_CLIENT_ONCE_MOST=4u)
target_compile_definitions(purrc_e2e_visibility_trees_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
# Repairs from the rows the ticks' checks wrote down: a change a tick at random, every player's repair from worlds 1
# to 36 ticks old against the one from every row of both, and which way each went (a journal of 32 checks here, so
# worlds older than it are reached); with 4 players, and with 160
purr_e2e_test(visibility_repairs SOURCES e2e/visibility_repairs.purr e2e/visibility_repairs_few.purr)
foreach(variant checked memo_off wide)
    set(players few)
    if(variant STREQUAL "wide") # 160 players: an Audience too big to keep with each row written down
        set(players wide)
    endif()
    purr_add_game(purrc_e2e_visibility_repairs_${variant} SOURCES e2e/visibility_repairs.purr e2e/visibility_repairs_${players}.purr
        NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_repairs_test.c")
    target_include_directories(purrc_e2e_visibility_repairs_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_repairs_${variant} COMMAND purrc_e2e_visibility_repairs_${variant})
endforeach()
foreach(variant "" _checked _memo_off _wide)
    target_compile_definitions(purrc_e2e_visibility_repairs${variant} PRIVATE PURR_CLIENT_CHANGES_STATS PURR_CLIENT_NODES=32u)
endforeach()
target_compile_definitions(purrc_e2e_visibility_repairs_checked PRIVATE PURR_CLIENT_SPANS_CHECK)
target_compile_definitions(purrc_e2e_visibility_repairs_memo_off PRIVATE PURR_CLIENT_MEMO_OFF)
target_compile_definitions(purrc_e2e_visibility_repairs_wide PRIVATE PURR_CLIENT_SPANS_CHECK VISIBILITY_REPAIRS_WIDE)
# ...and made against what the player's machine worked out itself, in the same game
purr_add_game(purrc_e2e_visibility_own_run SOURCES e2e/visibility_repairs.purr e2e/visibility_repairs_few.purr
    NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_own_run_test.c")
target_include_directories(purrc_e2e_visibility_own_run PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/engine/src")
add_test(NAME purrc_e2e_visibility_own_run COMMAND purrc_e2e_visibility_own_run)
purr_e2e_test(visibility_behind) # A player corrected every tick keeps up with the server on a slow network
purr_e2e_test(visibility_clock) # Coroutines on players' machines, each tick of which something hidden changes
# What players are told of the waits of what they see there, and that nobody is told what they may not have
purr_e2e_test(visibility_waits)
purr_add_game(purrc_e2e_visibility_waits_split SPLIT_PLUMBING SPLIT_CODE
    SOURCES e2e/visibility_waits.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/visibility_waits_test.c)
target_include_directories(purrc_e2e_visibility_waits_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_visibility_waits_split COMMAND purrc_e2e_visibility_waits_split)
# Which players run a command themselves there, and that the others are told no more than what it did
purr_e2e_test(visibility_commands)
purr_add_game(purrc_e2e_visibility_commands_split SPLIT_PLUMBING SPLIT_CODE
    SOURCES e2e/visibility_commands.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/visibility_commands_test.c)
target_include_directories(purrc_e2e_visibility_commands_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_visibility_commands_split COMMAND purrc_e2e_visibility_commands_split)
purr_e2e_test(visibility_tells) # Two matches that differ only in how much is hidden send a player datagrams of the same lengths
# What a match that can hide state sends its players, beside the same match with no visibility in it: everyone shown
# everything (seen), each shown what is near (part), and the plain match (open)
foreach(variant open seen part)
    purr_add_game(purrc_e2e_visibility_traffic_${variant} SOURCES e2e/visibility_traffic.purr e2e/visibility_traffic_${variant}.purr
        NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_traffic_test.c")
    target_include_directories(purrc_e2e_visibility_traffic_${variant} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_visibility_traffic_${variant} COMMAND purrc_e2e_visibility_traffic_${variant})
endforeach()
target_compile_definitions(purrc_e2e_visibility_traffic_open PRIVATE VISIBILITY_TRAFFIC=0)
target_compile_definitions(purrc_e2e_visibility_traffic_seen PRIVATE VISIBILITY_TRAFFIC=1)
target_compile_definitions(purrc_e2e_visibility_traffic_part PRIVATE VISIBILITY_TRAFFIC=2)
# ...and of a match whose players see only what is near, in the public prediction benchmark's arena: bots that chase,
# push and shoot whoever is nearest, so what's shown is touched by what isn't all the time. Its Purr is what
# compiler/csharp/tests/identity-arena-sight lowers to
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-arena-sight/identity-arena-sight.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/visibility_arena/game.purr" COPYONLY)
purr_e2e_test(visibility_arena SOURCES "${CMAKE_CURRENT_BINARY_DIR}/visibility_arena/game.purr" e2e/visibility_arena.purr)
# The _checked variants read every check's rows in parts, a piece a part, here in order (client_spans_codegen.inc,
# purr_client_part): what the parts keep and merge is worked out again from the rows each check, with the same pins
foreach(fixture runs pieces blocks walks trees repairs)
    target_compile_definitions(purrc_e2e_visibility_${fixture}_checked PRIVATE PURR_CLIENT_SPLIT_ROWS=1u PURR_CLIENT_PART_PIECES=1u
        PURR_CLIENT_PARTS_ALWAYS)
endforeach()
# ...and on the platform's pool, against one thread's: the hashes, repairs and all the checks keep the same
if(PURR_PLATFORM)
    purr_add_game(purrc_e2e_visibility_walks_pool SOURCES e2e/visibility_walks.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/visibility_walks_test.c")
    target_include_directories(purrc_e2e_visibility_walks_pool PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_e2e_visibility_walks_pool PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_visibility_walks_pool PRIVATE PURR_CLIENT_SPANS_CHECK PURR_CLIENT_SPLIT_ROWS=1u
        PURR_CLIENT_PART_PIECES=1u PURR_CLIENT_CHECK_DIGEST PURR_VISIBILITY_WALKS_POOL)
    add_test(NAME purrc_e2e_visibility_walks_pool COMMAND purrc_e2e_visibility_walks_pool)
endif()
purr_e2e_test(shards_workers)
purr_test_parallel_work(purrc_e2e_shards_workers 1u)
purr_e2e_test(shards) # One world split across shards: moving, ghosts, waiting on borders, checkpoints and splits
# ...and the same with its C in several files, as a large game's is
purr_add_game(purrc_e2e_shards_split SPLIT_PLUMBING SPLIT_CODE SOURCES e2e/shards.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/shards_test.c)
target_include_directories(purrc_e2e_shards_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_shards_split COMMAND purrc_e2e_shards_split)
purr_e2e_test(shards_players SOURCES e2e/shards_players.purr e2e/shards_players_walk.purr) # A player's machine following their avatar from shard to shard
purr_e2e_test(shards_events) # What's told to the match, heard by every region's entities and every machine once
purr_e2e_test(shards_flood) # ...and far more events than that: those crossing the borders don't wait behind them
purr_e2e_test(shards_crossing) # A walker crossing into the next region in a crowd, and how long it stands still
foreach(mode IN ITEMS RANGE OWNED) # ...where what's far, or another player's, isn't predicted
    string(TOLOWER ${mode} lower)
    purr_add_game(purrc_e2e_shards_crossing_${lower} SOURCES e2e/shards_crossing.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shards_crossing_test.c")
    target_include_directories(purrc_e2e_shards_crossing_${lower} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_shards_crossing_${lower} COMMAND purrc_e2e_shards_crossing_${lower})
endforeach()
purr_e2e_test(shards_ticks) # What crosses a border has run every tick once, as in the same world whole
purr_e2e_test(shards_guess) # A tick kept by its hash, and another player's guessed input that goes on past it
purr_e2e_test(shards_trees) # Things under things, put under others, made and destroyed across every border
purr_add_game(purrc_e2e_shards_twice EMBED SOURCES e2e/shards_twice.purr NAME game # What two of the worlds drawn own, drawn once
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shards_twice_test.c")
purr_add_game(purrc_e2e_shards_twice_range EMBED SOURCES e2e/shards_twice.purr NAME game DEFINES RANGE # ...with a predictionRange
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shards_twice_test.c")
foreach(_test IN ITEMS purrc_e2e_shards_twice purrc_e2e_shards_twice_range)
    target_include_directories(${_test} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${_test} COMMAND ${_test})
endforeach()
purr_add_game(purrc_e2e_shards_trees_range EMBED SOURCES e2e/shards_trees.purr NAME game DEFINES RANGE # ...with a predictionRange, for an engine
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shards_trees_range_test.c")
target_include_directories(purrc_e2e_shards_trees_range PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_shards_trees_range COMMAND purrc_e2e_shards_trees_range)
purr_e2e_test(shards_visibility) # A visibility group the root keeps, read on every shard and changed from a region
purr_e2e_test(prefabs SOURCES e2e/prefabs.purr e2e/prefabs.tprefab)
purr_e2e_test(prefab_loose SOURCES e2e/prefab_loose.purr e2e/prefab_loose.tprefab) # Made with the tree, under nothing
# A Unity scene is passed as prefab text under the original asset name. Interleave
# more than a batch of forward references with constant rows of different types.
set(level "prefab Track { Settings { laps = 1 };\n")
foreach(i RANGE 1 1100)
    math(EXPR tail "${i} % 25")
    set(last false)
    set(weight "")
    if(i EQUAL 1100)
        set(last true) # A column that only varies in the last row.
    elseif(i EQUAL 1077)
        set(weight ", weight = 99") # The Marker rows have mixed field lists.
    endif()
    string(APPEND level "entity R${i} { Rock { index = ${i}, offset = float3(-2, ${i}, 4), team = 17, last = ${last}${weight} }; ")
    if(tail EQUAL 1)
        string(APPEND level "Link { tip = R1100.Tip }; ")
    elseif(tail EQUAL 2)
        string(APPEND level "Marker; ")
    endif()
    if(i EQUAL 1100)
        string(APPEND level "entity Tip { Marker; }")
    endif()
    string(APPEND level "}\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Track.unity" CONTENT "${level}}\n")
unset(level)
unset(last)
unset(weight)
purr_e2e_test(unity_level SOURCES e2e/unity_level.purr "${CMAKE_CURRENT_BINARY_DIR}/Track.unity")
# `this.root` in a prefab's text: its own root from any entity's block, and the entity that stands for it where it's nested
purr_e2e_test(prefab_root SOURCES e2e/prefab_root.purr e2e/prefab_root.tprefab)
purr_e2e_test(scene_startup SOURCES e2e/scene_startup.purr e2e/scene_startup.tprefab)
purr_e2e_test(asset_references SOURCES e2e/asset_references.purr e2e/asset_references.tprefab)
purr_e2e_test(asset_reference_empty)
purr_e2e_test(skinned_asset_references) # Typed current-pack identities preserve skinned palette and LOD provenance
purr_e2e_test(function_acts) # Functions and methods that send, spawn and change entities, as their callers would
purr_e2e_test(component_values SOURCES e2e/component_values.purr e2e/component_values.tprefab) # Copied component and payload values
purr_e2e_test(function_tasks) # ...and start tasks, in their callers' worlds and for their callers' entities
purr_e2e_test(task_told_to_end) # A task that ends itself goes on to its next wait, and what it awaits to its end; a [Coroutine]'s waits
purr_e2e_test(task_queries) # A task hands its query to a function: an async function's, an async handler's, before a wait and after
purr_e2e_test(task_owner) # An entity's tasks counted and ended: all or one function's, from a system, a handler, a function, a task
add_test(NAME purrc_task_pass_codegen # The pass is handed its tasks and looks at no other; Task.Count in its place
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_task_owner/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/task_pass_codegen.cmake")
purr_e2e_test(queries) # Read-only iteration over a separate entity set
purr_e2e_test(query_narrow WARNINGS "'value' is never used") # Zero-demand binding intentionally exercises an entity-only row
purr_e2e_test(query_read_paths) # Properties and composed swizzles do not masquerade as direct storage paths
purr_e2e_test(handler_queries) # Current-world queries at match event/command turns, with ordinary deferred changes
# A handler takes for writing only the lanes it changed: each page another exactly when its bytes are, beside a snapshot
purr_e2e_test(handler_lanes SOURCES e2e/handler_lanes.purr e2e/handler_lanes_c.c)
add_test(NAME purrc_handler_lanes_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_handler_lanes/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/handler_lanes_codegen.cmake")
purr_e2e_test(handler_lanes_net) # ...and a client that predicts them, guesses wrong and runs them again has the server's world
purr_e2e_test(query_borrows) # Borrowed helper queries retain selection, row projection, order and caller capabilities
purr_e2e_test(given) # What each function is given of its caller, worked out by purrc
purr_e2e_test(given_places) # ...where another entity is, which it reads of a Transform it's handed by value
purr_e2e_test(rows_now) # A query row is what its entity holds, after its loop changed it
purr_e2e_test(read_again) # ...and so is the entity's own component, after code changed it through the World
add_test(NAME purrc_read_again_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_read_again/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/read_again_codegen.cmake")
purr_e2e_test(handed) # ...and a component a function is handed as itself (`in Shield from`)
add_test(NAME purrc_handed_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_handed/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/handed_codegen.cmake")
purr_e2e_test(given_rows) # ...and a call for a row, by what its entity has
purr_e2e_test(given_others) # ...and one inside a larger expression, in its turn there
purr_e2e_test(named_places) # Other names of places, which a front end writes: what they read once those changed
purr_e2e_test(given_tasks) # ...and a task started for another entity, of all it takes
purr_e2e_test(query_order) # A view's query handed to a function that names its components in another order
purr_e2e_test(given_overloads) # ...and where only another function of the name needs something
purr_e2e_test(given_between) # ...or one that a function in between calls
purr_e2e_test(given_extern SOURCES e2e/given_extern.purr e2e/given_extern_c.c) # ...and where a C function has the name too
purr_e2e_test(given_open) # ...or a generic's code, whose types say which
purr_e2e_test(given_outs) # ...and what a call at an entity makes with an `out`, where there is none too
purr_e2e_test(given_fails) # ...and one there of a function that fails
purr_e2e_test(given_maybe) # ...and one at a Maybe, which does nothing at all where there's nobody
purr_e2e_test(given_loops) # ...and in a loop's condition, whose rounds each make their own
purr_e2e_test(query_local_fields) # Current attached local fields through read-only and mutable query bindings
purr_e2e_test(query_fields_made) # A view's own local fields, held while its loop makes other entities'
purr_e2e_test(query_fields_nested) # ...and a row's, held by the loop around
purr_e2e_test(event_containers) # Selectively retained container values in local event journals
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_queries PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_queries PRIVATE PURR_QUERY_THREADS=1)
endif()
set_tests_properties(purrc_e2e_queries PROPERTIES TIMEOUT 120)
purr_e2e_test(query_blocks) # ...beside a comparison block and a parallel loop, which capture the code's other parameters
# Indexed loops: one game with its loops' indexes and without (NO_LOOP_INDEXES), which print the same, tick by tick.
# Both are run by purrc_indexed_loops_same alone, which fails where either fails its own checks
purr_e2e_test(indexed_loops NO_TEST)
target_compile_definitions(purrc_e2e_indexed_loops PRIVATE IXTEST_INDEXED=1)
purr_add_game(purrc_e2e_indexed_loops_plain NO_LOOP_INDEXES SOURCES e2e/indexed_loops.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/indexed_loops_test.c")
target_include_directories(purrc_e2e_indexed_loops_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
foreach(target purrc_e2e_indexed_loops purrc_e2e_indexed_loops_plain)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_IX_THREADS=1)
    endif()
endforeach()
# Two systems that change two fields of one component in place, alongside, both reading a third whose pages are held
# elsewhere as each tick starts: by their loops' indexes (the build with them), and by a copy of the world kept across
# each tick (both builds); and one that changes a lane of a wide component in place beside a reader of the lanes it
# only reads. Their ticks go to the pool however
# small (purr_test_parallel_work)
purr_e2e_test(writers_alongside)
target_compile_definitions(purrc_e2e_writers_alongside PRIVATE WRITERS_INDEXED=1)
purr_add_game(purrc_e2e_writers_alongside_plain NO_LOOP_INDEXES SOURCES e2e/writers_alongside.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/writers_alongside_test.c")
target_include_directories(purrc_e2e_writers_alongside_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_writers_alongside_plain COMMAND purrc_e2e_writers_alongside_plain)
foreach(target purrc_e2e_writers_alongside purrc_e2e_writers_alongside_plain)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_WRITERS_THREADS=1)
    endif()
    purr_test_parallel_work(${target} 1)
endforeach()
# Handles of other runs' heaps in a world taken in as bytes, let go of in runs on one thread and on the pool
purr_e2e_test(away_release)
# ...and the intake check's first tests, of a world of its notes forged
target_sources(purrc_e2e_away_release PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/e2e/intake/away_release_intake_test.c")
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_away_release PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_away_release PRIVATE PURR_AWAY_THREADS=1)
endif()
purr_test_parallel_work(purrc_e2e_away_release 1)
# The intake check of every kind of field that holds a handle, each forged every way; each value's own refusals, each
# reached by a forging; many ticks taken in whole and as deltas; a client sent a forged world
purr_e2e_test(intake_fields)
# Copies of a world that keep its loops' indexes, and how they came to be right, which the game counts for the test
purr_e2e_test(index_follow)
target_compile_definitions(purrc_e2e_index_follow PRIVATE PURR_INDEX_STATS)
set_tests_properties(purrc_e2e_index_follow PROPERTIES TIMEOUT 300)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_index_follow PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_index_follow PRIVATE PURR_IX_THREADS=1)
endif()
# Cached functions that go through a query's rows, each beside a loop that works the same out, and how often one was kept
purr_e2e_test(kept_rows)
target_compile_definitions(purrc_e2e_kept_rows PRIVATE PURR_INDEX_STATS)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_kept_rows PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_kept_rows PRIVATE PURR_KEPT_THREADS=1)
endif()
purr_test_parallel_work(purrc_e2e_kept_rows 1)
# What a loop over a cached list reads of each entry, read once for many rows, beside the same loop over the query
purr_e2e_test(loop_reads)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_loop_reads PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_loop_reads PRIVATE PURR_LOOP_THREADS=1)
endif()
purr_test_parallel_work(purrc_e2e_loop_reads 1)
add_test(NAME purrc_loop_reads_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_loop_reads/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/loop_reads_codegen.cmake")
string(REPLACE ";" "|" PURR_IX_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_indexed_loops_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_indexed_loops>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_indexed_loops_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
set_tests_properties(purrc_indexed_loops_same PROPERTIES TIMEOUT 600)
if(PURR_PLATFORM)
    purr_threads_test(purrc_indexed_loops_same purrc_e2e_indexed_loops purrc_e2e_indexed_loops_plain)
endif()
# Pure functions: one game with its repeated pure calls merged and its cached functions remembering, and with
# neither (NO_CALL_MERGING NO_CACHED), which print the same, tick by tick; and the calls purrc made one of. Both are run
# by purrc_pure_calls_same alone, which fails where either fails its own checks
purr_e2e_test(native_functions)
purr_e2e_test(pure_calls NO_TEST)
target_compile_definitions(purrc_e2e_pure_calls PRIVATE PURETEST_MERGED=1)
purr_add_game(purrc_e2e_pure_calls_plain NO_CALL_MERGING NO_CACHED SOURCES e2e/pure_calls.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/pure_calls_test.c")
target_include_directories(purrc_e2e_pure_calls_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
foreach(target purrc_e2e_pure_calls purrc_e2e_pure_calls_plain)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_PURE_THREADS=1)
    endif()
endforeach()
add_test(NAME purrc_pure_calls_same
    COMMAND "${CMAKE_COMMAND}" "-DMERGED=$<TARGET_FILE:purrc_e2e_pure_calls>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_pure_calls_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        "-DMERGED_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_pure_calls/game.c"
        "-DPLAIN_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_pure_calls_plain/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/pure_calls_same.cmake")
set_tests_properties(purrc_pure_calls_same PROPERTIES TIMEOUT 600)
if(PURR_PLATFORM)
    purr_threads_test(purrc_pure_calls_same purrc_e2e_pure_calls purrc_e2e_pure_calls_plain)
endif()
# Squares looked at one after the other, most rows in one of them: those after it go by the index as it was
purr_e2e_test(crowded_squares NO_TEST)
purr_add_game(purrc_e2e_crowded_squares_plain NO_LOOP_INDEXES SOURCES e2e/crowded_squares.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/crowded_squares_test.c")
target_include_directories(purrc_e2e_crowded_squares_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_crowded_squares_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_crowded_squares>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_crowded_squares_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -DWORD=crowdedsquares -DLEAST=60 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
# What a game reads and changes through its World more than once, made one where nothing between can tell (repeats.h,
# edits.h): the same game with all of it as it's written gives the same worlds, and each system looks as often as it must
purr_e2e_test(repeated_reads NO_TEST)
purr_add_game(purrc_e2e_repeated_reads_plain NO_CALL_MERGING SOURCES e2e/repeated_reads.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/repeated_reads_test.c")
target_include_directories(purrc_e2e_repeated_reads_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_repeated_reads_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_repeated_reads>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_repeated_reads_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -DWORD=repeatedreads -DLEAST=8 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
add_test(NAME purrc_repeated_reads_codegen
    COMMAND "${CMAKE_COMMAND}" "-DMERGED_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_repeated_reads/game.c"
        "-DPLAIN_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_repeated_reads_plain/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/repeated_reads_codegen.cmake")
# Indexed loops that make objects: what each is told apart by goes by its row, never by the rows a loop went past
purr_e2e_test(objects_indexed NO_TEST)
target_compile_definitions(purrc_e2e_objects_indexed PRIVATE IXTEST_INDEXED=1 PURR_INDEX_STATS)
purr_add_game(purrc_e2e_objects_indexed_plain NO_LOOP_INDEXES SOURCES e2e/objects_indexed.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_indexed_test.c")
target_include_directories(purrc_e2e_objects_indexed_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_objects_indexed_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_objects_indexed>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_objects_indexed_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -DWORD=objectloops -DLEAST=24 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
# A grid's cell that a loop's condition reads: once before it where nothing in the loop changes it (repeats.h). The same
# game with every read as it's written gives the same worlds, and each loop reads its cell as often as it must
purr_e2e_test(loop_cells NO_TEST)
purr_add_game(purrc_e2e_loop_cells_plain NO_CALL_MERGING SOURCES e2e/loop_cells.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/loop_cells_test.c")
target_include_directories(purrc_e2e_loop_cells_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_loop_cells_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_loop_cells>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_loop_cells_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -DWORD=loopcells -DLEAST=8 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
add_test(NAME purrc_loop_cells_codegen
    COMMAND "${CMAKE_COMMAND}" "-DMERGED_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_loop_cells/game.c"
        "-DPLAIN_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_loop_cells_plain/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/loop_cells_codegen.cmake")
# What a look keeps, a local, a foreach or two looks made one: the world's own lists where nothing changes them before
# they're read (looked.h), and a copy where something may. The same game with each copied gives the same worlds
purr_e2e_test(looked_lists NO_TEST)
purr_add_game(purrc_e2e_looked_lists_plain NO_CALL_MERGING SOURCES e2e/looked_lists.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/looked_lists_test.c")
target_include_directories(purrc_e2e_looked_lists_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_looked_lists_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_looked_lists>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_looked_lists_plain>" "-DEMULATOR=${PURR_IX_EMULATOR}"
        -DWORD=lookedlists -DLEAST=8 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
add_test(NAME purrc_looked_lists_codegen
    COMMAND "${CMAKE_COMMAND}" "-DMERGED_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_looked_lists/game.c"
        "-DPLAIN_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_looked_lists_plain/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/looked_lists_codegen.cmake")
purr_e2e_test(looked_loops) # A foreach over one whose body changes it, or a wait in it: each round has what's there then
purr_e2e_test(world_local) # ...in views and local handlers
purr_e2e_test(debug)
# Expected(entity, "message"): a use the C# lowering found untested says its message once where it misses
purr_e2e_test(expected)
purr_e2e_test(expected_shards) # ...in a sharded world: the other shard's entity is there, a reference to nothing says so once
# ...and the same with its C in several files. Of what's static through PURR_SHARD_FN, its code uses variables too
purr_add_game(purrc_e2e_expected_shards_split SPLIT_PLUMBING SPLIT_CODE SOURCES e2e/expected_shards.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/expected_shards_test.c)
target_include_directories(purrc_e2e_expected_shards_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_expected_shards_split COMMAND purrc_e2e_expected_shards_split)
# ...in a build with its names stripped (a release's): each site says a message of no names and no place, once
purr_add_game(purrc_e2e_expected_stripped STRIP_NAMES SOURCES e2e/expected.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/expected_test.c")
target_include_directories(purrc_e2e_expected_stripped PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_expected_stripped PRIVATE PURR_EXPECTED_STRIPPED=1)
add_test(NAME purrc_e2e_expected_stripped COMMAND purrc_e2e_expected_stripped)
# ...and what purrc marks so itself, of a front end's code (compiler/src/untested.c): each use its developer didn't test
# is said once, at their line, and no tested one. As Godot's, and as a release of Unity's
include("${CMAKE_CURRENT_SOURCE_DIR}/untested_map.cmake")
foreach(name IN ITEMS untested untested_stripped)
    set(host godot)
    set(strip)
    if(name STREQUAL "untested_stripped")
        set(host unity)
        set(strip STRIP_NAMES)
    endif()
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    purr_untested_game("${CMAKE_CURRENT_SOURCE_DIR}/untested_hosts" ${host} "${folder}")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/untested_hosts/${host}.txt" said)
    string(REGEX REPLACE "\r?\n---- hints ----.*$" "\n" said "${said}")
    string(REGEX REPLACE "([0-9]+): ([^\r\n]*)\r?\n" "    {\\1, \"\\2\"},\n" said "${said}")
    file(CONFIGURE OUTPUT "${folder}/untested_said.h" CONTENT "static const struct { int line; const char *text; } untested_said[] = {\n${said}};\n" @ONLY)
    purr_add_game(purrc_e2e_${name} ${strip} SOURCES "${folder}/game.purr" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/untested_test.c")
    target_include_directories(purrc_e2e_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${folder}")
    add_test(NAME purrc_e2e_${name} COMMAND purrc_e2e_${name})
endforeach()
target_compile_definitions(purrc_e2e_untested_stripped PRIVATE PURR_UNTESTED_STRIPPED=1)
# ...and in dev builds: a dedicated server names the developers' lines, and an engine's build the ones its package looks up
add_test(NAME purrc_dev_server_lines
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGAME=${CMAKE_CURRENT_BINARY_DIR}/untested/game.purr" -DFILE=C:/Yard/seeker.gd
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/dev_server_lines" -P "${CMAKE_CURRENT_SOURCE_DIR}/dev_server_lines.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS untested_hosts/game.purr untested_hosts/godot.txt untested_hosts/unity.txt)
purr_e2e_test(long)
purr_e2e_test(double)
purr_e2e_test(io)
purr_e2e_test(byte)
purr_e2e_test(maps)
purr_e2e_test(slot_order) # rows[0].Add(Grow(rows)): a call that moves the element its statement changes runs first
purr_e2e_test(nested_fields) # What an element's field holds, changed where it is: squads[i].men[j].hp = v
purr_e2e_test(in_place) # An [InPlace] struct's mut methods on a list's element and a map's value
purr_e2e_test(element_properties) # A property of an element, set where it is: rows[i].half = v
add_test(NAME purrc_element_properties_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_element_properties/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/element_properties_codegen.cmake")
purr_e2e_test(property_steps) # A property's ++ and -- whose value is used: if (row.uses-- > 0)
purr_e2e_test(nested) # Lists of lists, maps of lists, lists of maps and sets, structs with lists as elements
target_compile_definitions(purrc_e2e_nested PRIVATE NESTED_HASH=9570809068599555149ull)
purr_e2e_test(kept_lists) # A value kept with lists in it, in an array, a T? or a literal, has lists of its own; a task has too over its waits
purr_e2e_test(foreach_borrow) # A read-only foreach borrows elements that hold lists; one whose body could change them copies
purr_e2e_test(arrays) # T[N]: fixed-length arrays in components, structs, lists, maps, events, inputs and locals
target_compile_definitions(purrc_e2e_arrays PRIVATE ARRAYS_HASH=13082213119965134474ull)
purr_e2e_test(arrays_plain_input) # Bounds and padding inside integer-only array input
purr_e2e_test(arrays_forward) # Arrays of structs whose fields and types are declared later
purr_e2e_test(sort)
purr_e2e_test(sort_keys) # A comparison by a key of each element: the key worked out once, the same order
add_test(NAME purrc_sort_keys_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_sort_keys/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/sort_keys_codegen.cmake")
purr_e2e_test(edge_cases WARNINGS "'settings' is never used" "system 'NeverRuns' never runs")
purr_e2e_test(empty_world WARNINGS "system 'PlayerMovement' never runs")
purr_e2e_test(unused_locals WARNINGS "local 'fwd' is never used" "local 'spark' is never used"
    "local 'bumped' is never used" "local 'total' is never used") # Locals nothing reads: warned about, and run as written
purr_e2e_test(defaults)
purr_e2e_test(default_value)
purr_e2e_test(math)
purr_e2e_test(vector_equality) # == and != on vectors and colors, as one bool; lists finding them; an indexed vector guard
purr_e2e_test(float_bits)
purr_e2e_test(nan_bits) # A PC and a phone make other NaNs: their worlds hash, send and react the same
purr_e2e_test(words_as_names) # Fields, locals, parameters and members named with the language's own words: '@name'
purr_e2e_test(names_of_types) # Types named as generated C names its locals, and as C headers name a function
purr_e2e_test(names_of_components) # Components so, with an object that each has twice
purr_e2e_test(own_names) # A game's own Shape, Sound, Blend and the other names the engine had for draws and sounds
purr_e2e_test(value_helpers) # Color's and Rect's helpers and Math's easing, from a system and a view, against purr/color.h, rect.h and math.h
# clang's mistake it is for shows at -O2, not in a debug build
purr_e2e_test(own_calls)
target_compile_options(purrc_e2e_own_calls PRIVATE -O2)
purr_e2e_test(readonly_aggregates)
add_test(NAME purrc_readonly_aggregates_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_readonly_aggregates/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/readonly_aggregates_codegen.cmake")
purr_e2e_test(input)
purr_e2e_test(input_borrows)
purr_e2e_test(crossplatform)
if(NOT CMAKE_CROSSCOMPILING AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # Opt in separately from the parallel test suites.
    purr_add_game(purr_perf_ecs SOURCES e2e/perf_ecs.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_ecs.c")
    purr_add_game(purr_perf_ecs_compare SOURCES e2e/perf_ecs.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_ecs_compare.c")
    purr_add_game(purr_perf_corrections EMBED SOURCES e2e/perf_corrections.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_corrections.c")
    purr_add_game(purr_perf_sorts SOURCES e2e/perf_sorts.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_sorts.c")
    # Lists' methods with a block, state machines and behavior trees, beside what the front ends wrote by hand
    purr_add_game(purr_perf_lowered SOURCES e2e/perf_lowered.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_lowered.c"
        PACKAGES BehaviorTrees "${PROJECT_SOURCE_DIR}/packages/behaviortrees/behaviortrees.purr"
            StateMachines "${PROJECT_SOURCE_DIR}/packages/statemachines/statemachines.purr")
    purr_add_game(purr_perf_groups SOURCES e2e/perf_groups.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_groups.c")
    purr_add_game(purr_perf_sets SOURCES e2e/perf_sets.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_sets.c")
    purr_add_game(purr_perf_set_lists SOURCES e2e/perf_set_lists.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_set_lists.c")
    purr_add_game(purr_perf_locals SOURCES e2e/perf_locals.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_locals.c")
    purr_add_game(purr_perf_pools SOURCES e2e/perf_pools.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_pools.c")
    purr_add_game(purr_perf_children SOURCES e2e/perf_children.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_children.c")
    purr_add_game(purr_perf_arena_search EMBED SOURCES e2e/perf_arena_search.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_arena.c")
    target_compile_definitions(purr_perf_arena_search PRIVATE ARENA_SEARCH=1)
    purr_add_game(purr_perf_arena EMBED SOURCES e2e/perf_arena.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_arena.c")
    # What a game's Sanitize costs a match, on a server and in a room: with movement in the input, without, and hiding state
    purr_add_game(purr_perf_sanitize SOURCES e2e/perf_sanitize.purr NAME game DEFINES MOVES HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_sanitize.c")
    purr_add_game(purr_perf_sanitize_plain SOURCES e2e/perf_sanitize.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_sanitize.c")
    purr_add_game(purr_perf_sanitize_hidden SOURCES e2e/perf_sanitize.purr NAME game DEFINES MOVES HIDDEN HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_sanitize.c")
    target_compile_definitions(purr_perf_sanitize PRIVATE MOVES)
    target_compile_definitions(purr_perf_sanitize_hidden PRIVATE MOVES HIDDEN)
    set_target_properties(purr_perf_sanitize purr_perf_sanitize_plain purr_perf_sanitize_hidden PROPERTIES EXCLUDE_FROM_ALL TRUE)
    # What a client pays to predict everything, what's near its player and what is its own, in one kind of game each, and
    # what a game's own filter says, in one
    foreach(kind WALK CROWD MANAGER CENSUS SHOTS CHASE HUNT BLOCK PHYSICS PHYSICS2D JOINTS JOINTS2D LISTS TASKS HIDDEN COMMANDS LOOT SHARDS PARENTS BAGS LISTED CHORES BROODS ENEMIES)
        set(modes ALL RANGE OWNED)
        if(kind STREQUAL "ENEMIES")
            list(APPEND modes FILTER)
        endif()
        foreach(mode IN LISTS modes)
            set(target purr_perf_predict_${kind}_${mode})
            set(bridge)
            set(package)
            set(physics)
            if(kind MATCHES "^PHYSICS|^JOINTS" OR kind STREQUAL "LOOT")
                set(dimension 3)
                if(kind MATCHES "2D$")
                    set(dimension 2)
                endif()
                set(physics purr_box${dimension}d)
                set(bridge "${PROJECT_SOURCE_DIR}/packages/box${dimension}d/bridge.c")
                set(package PACKAGES Box${dimension}D "${PROJECT_SOURCE_DIR}/packages/box${dimension}d/box${dimension}d.purr")
            endif()
            set(source e2e/perf_predict.purr)
            if(kind STREQUAL "SHARDS")
                set(source e2e/perf_predict_shards.purr)
            endif()
            purr_add_game(${target} SOURCES ${bridge} ${source} NAME game DEFINES ${kind} ${mode} ${package}
                HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/perf_predict.c")
            target_compile_definitions(${target} PRIVATE "KIND=\"${kind}\"" "MODE=\"${mode}\"" $<$<STREQUAL:${kind},COMMANDS>:BENCH_COMMANDS>
                $<$<STREQUAL:${kind},SHARDS>:BENCH_SHARDS>)
            target_link_libraries(${target} PRIVATE purr_platform ${physics})
            set_target_properties(${target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        endforeach()
    endforeach()
    # What a use of a reference nothing tested costs where it names something: with nothing marked, as a developer's
    # build marks it, and as a release does
    foreach(name IN ITEMS untested untested_marked untested_stripped untested_marked_stripped)
        set(host purr)
        if(name MATCHES "marked")
            set(host unity)
        endif()
        set(strip)
        if(name MATCHES "stripped")
            set(strip STRIP_NAMES)
        endif()
        set(folder "${CMAKE_CURRENT_BINARY_DIR}/perf_${name}")
        purr_untested_game("${CMAKE_CURRENT_SOURCE_DIR}/untested_cost" ${host} "${folder}")
        purr_add_game(purr_perf_${name} ${strip} SOURCES "${folder}/game.purr" NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/untested_cost/cost.c")
        set_target_properties(purr_perf_${name} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endforeach()
    set_target_properties(purr_perf_ecs purr_perf_ecs_compare purr_perf_corrections purr_perf_sorts purr_perf_lowered purr_perf_groups purr_perf_sets purr_perf_set_lists purr_perf_locals purr_perf_pools purr_perf_children
        purr_perf_arena purr_perf_arena_search PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
if(PURR_NODE)
    add_test(NAME purr_performance_tools COMMAND "${PURR_NODE}" --test "${PROJECT_SOURCE_DIR}/tools/performance.test.mjs")
    set(PURR_DIFFERENTIAL_SEED 104729 CACHE STRING "Seed for generated differential tests")
    set(PURR_DIFFERENTIAL_HOST purr CACHE STRING "Source for generated differential tests: purr, unity or godot-csharp")
    set_property(CACHE PURR_DIFFERENTIAL_HOST PROPERTY STRINGS purr unity godot-csharp)
    set(probe_dir "${CMAKE_CURRENT_BINARY_DIR}/differential")
    set(probe_dependencies differential.mjs differential_csharp.mjs)
    if(NOT PURR_DIFFERENTIAL_HOST STREQUAL "purr")
        file(GLOB probe_csharp CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/compiler/csharp/*/*.cs"
             "${PROJECT_SOURCE_DIR}/compiler/csharp/*/*.csproj")
        list(APPEND probe_dependencies ${probe_csharp})
    endif()
    add_custom_command(OUTPUT "${probe_dir}/probe.purr" "${probe_dir}/oracle.inc" "${probe_dir}/oracle.bin"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/differential.mjs" "${probe_dir}" "${PURR_DIFFERENTIAL_SEED}" "${PURR_DIFFERENTIAL_HOST}"
        DEPENDS ${probe_dependencies} VERBATIM)
    purr_e2e_test(differential SOURCES "${probe_dir}/probe.purr")
    target_include_directories(purrc_e2e_differential PRIVATE "${probe_dir}")
    set_tests_properties(purrc_e2e_differential PROPERTIES WORKING_DIRECTORY "${probe_dir}")
    # A random game that reads and changes others through references that may name the same one, its repeated looks made
    # one and as they're written, on one thread and on a pool: one world
    set(random_reads "${CMAKE_CURRENT_BINARY_DIR}/random_reads/game.purr")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/random_reads")
    add_custom_command(OUTPUT "${random_reads}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/repeated_reads_random.mjs" "${random_reads}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS repeated_reads_random.mjs VERBATIM)
    add_custom_target(purrc_random_reads_game DEPENDS "${random_reads}") # One target makes it for both builds
    foreach(build IN ITEMS repeated_reads_random repeated_reads_random_plain)
        set(plain)
        if(build MATCHES "plain")
            set(plain NO_CALL_MERGING)
        endif()
        purr_add_game(purrc_e2e_${build} ${plain} SOURCES "${random_reads}" NAME game
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${PROJECT_SOURCE_DIR}/tests/memory_limit.c"
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e/repeated_reads_random_test.c")
        target_include_directories(purrc_e2e_${build} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        add_dependencies(purrc_e2e_${build} purrc_random_reads_game)
    endforeach()
    add_test(NAME purrc_repeated_reads_random_same
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/repeated_reads_random.mjs" run "${PURR_DIFFERENTIAL_SEED}"
            "$<TARGET_FILE:purrc_e2e_repeated_reads_random>" "$<TARGET_FILE:purrc_e2e_repeated_reads_random_plain>"
            ${CMAKE_CROSSCOMPILING_EMULATOR})
    set_tests_properties(purrc_repeated_reads_random_same PROPERTIES TIMEOUT 120)
    # A random game that keeps values with lists in them, takes them apart and hands them on, among changes of what they
    # were read from: each is what the script that wrote the game worked out
    set(kept_values "${CMAKE_CURRENT_BINARY_DIR}/kept_values/game.purr")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/kept_values")
    add_custom_command(OUTPUT "${kept_values}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/kept_values_random.mjs" "${kept_values}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS kept_values_random.mjs VERBATIM)
    purr_e2e_test(kept_values_random SOURCES "${kept_values}")
    target_sources(purrc_e2e_kept_values_random PRIVATE "${PROJECT_SOURCE_DIR}/tests/memory_limit.c")
    target_compile_definitions(purrc_e2e_kept_values_random PRIVATE RANDOM_SEED=${PURR_DIFFERENTIAL_SEED})
    set_tests_properties(purrc_e2e_kept_values_random PROPERTIES TIMEOUT 20)
    # Random programs that keep objects in several places, held to what JavaScript says of them
    set(random_objects "${CMAKE_CURRENT_BINARY_DIR}/random_objects/game.purr")
    add_custom_command(OUTPUT "${random_objects}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/objects_random.mjs" "${random_objects}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS objects_random.mjs VERBATIM)
    purr_add_game(purrc_e2e_objects_random SOURCES "${random_objects}" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_random_test.c")
    target_include_directories(purrc_e2e_objects_random PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_objects_random COMMAND purrc_e2e_objects_random)
    # Random loops over lists that their bodies change, or leave as they are, each against one that asks for every item
    set(random_loops "${CMAKE_CURRENT_BINARY_DIR}/random_loops/game.purr")
    add_custom_command(OUTPUT "${random_loops}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/foreach_random.mjs" "${random_loops}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS foreach_random.mjs VERBATIM)
    add_custom_target(purrc_random_loops_game DEPENDS "${random_loops}")
    purr_add_game(purrc_e2e_foreach_random SOURCES "${random_loops}" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/foreach_random_test.c")
    target_include_directories(purrc_e2e_foreach_random PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_dependencies(purrc_e2e_foreach_random purrc_random_loops_game)
    add_test(NAME purrc_e2e_foreach_random COMMAND purrc_e2e_foreach_random)
    add_test(NAME purrc_foreach_once # Most of those whose body leaves the list as it is find its items once
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/foreach_random.mjs" --once "${PURRC_PATH}" "${random_loops}"
            "${CMAKE_CURRENT_BINARY_DIR}/random_loops/once")
    # ...and programs with lists that only a local has, which stay plain, and with each way one can be given a second name
    set(own_objects "${CMAKE_CURRENT_BINARY_DIR}/own_objects/game.purr")
    add_custom_command(OUTPUT "${own_objects}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/objects_own_random.mjs" "${own_objects}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS objects_own_random.mjs VERBATIM)
    purr_add_game(purrc_e2e_objects_own_random SOURCES "${own_objects}" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_random_test.c")
    target_include_directories(purrc_e2e_objects_own_random PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_objects_own_random COMMAND purrc_e2e_objects_own_random)
    # Random programs of a match that hides things, with calls that make hidden objects wherever an expression can stand:
    # nothing a player is told differs by how many were made
    set(hidden_objects "${CMAKE_CURRENT_BINARY_DIR}/hidden_objects/game.purr")
    add_custom_command(OUTPUT "${hidden_objects}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/objects_hidden_random.mjs" "${hidden_objects}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS objects_hidden_random.mjs VERBATIM)
    purr_add_game(purrc_e2e_objects_hidden_random SOURCES "${hidden_objects}" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_hidden_places_test.c")
    target_include_directories(purrc_e2e_objects_hidden_random PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_objects_hidden_random COMMAND purrc_e2e_objects_hidden_random)
    # Random programs whose entities each have lists and objects of their own, which every row changes: the same match on one
    # thread and on several, and what JavaScript says
    set(threads_objects "${CMAKE_CURRENT_BINARY_DIR}/threads_objects/game.purr")
    add_custom_command(OUTPUT "${threads_objects}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/objects_threads_random.mjs" "${threads_objects}" "${PURR_DIFFERENTIAL_SEED}"
        DEPENDS objects_threads_random.mjs VERBATIM)
    add_custom_target(purrc_threads_objects_game DEPENDS "${threads_objects}")
    foreach(build IN ITEMS objects_threads_random objects_threads_random_stored)
        set(stored)
        if(build MATCHES "stored")
            set(stored OBJECTS_STORED)
        endif()
        purr_add_game(purrc_e2e_${build} ${stored} SOURCES "${threads_objects}" NAME game
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_threads_random_test.c")
        target_include_directories(purrc_e2e_${build} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        add_dependencies(purrc_e2e_${build} purrc_threads_objects_game)
        purr_test_object_runs(purrc_e2e_${build} $<IF:$<BOOL:${stored}>,4000u,1u>) # (All of them, or from some number of rows on)
        if(PURR_PLATFORM)
            target_link_libraries(purrc_e2e_${build} PRIVATE purr_platform)
            target_compile_definitions(purrc_e2e_${build} PRIVATE PURR_OBJECTS_THREADS=1)
        endif()
        add_test(NAME purrc_e2e_${build} COMMAND purrc_e2e_${build})
    endforeach()
    # Every two and three values that can meet in one, each its own object or a new one, in every order (objects_arms.mjs)
    set(objects_arms "${CMAKE_CURRENT_BINARY_DIR}/objects_arms.purr")
    add_custom_command(OUTPUT "${objects_arms}"
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/objects_arms.mjs" "${objects_arms}" DEPENDS objects_arms.mjs VERBATIM)
    purr_e2e_test(objects_arms SOURCES "${objects_arms}")
    add_test(NAME purrc_constants_carried
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/constants_carried_test.mjs" "${PURRC_PATH}" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_constants_carried.purr")
    add_test(NAME purrc_many_objects # More types of objects than a match can have components
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/many_objects.mjs" "${PURRC_PATH}")
    add_test(NAME purrc_split_code_stable
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/split_code_test.mjs" "${PURRC_PATH}")
    # Every type in every place a game can keep it, with nothing else that uses it: C with no warning, or a refusal
    if(PURR_CLANG)
        add_test(NAME purrc_kept_types
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/kept_types.mjs" "${PURRC_PATH}" "${PURR_CLANG}")
        set_tests_properties(purrc_kept_types PROPERTIES PROCESSORS 8 TIMEOUT 600)
    endif()
    # What a game of many kinds of entity has written once, and what in functions of its own
    add_test(NAME purrc_kinds_cut
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/kinds_cut_test.mjs" "${PURRC_PATH}")
    # Cold-build codegen invariants for games with many archetypes
    add_test(NAME purrc_cold_build_codegen
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/cold_build_codegen_test.mjs" "${PURRC_PATH}")
    # The schedule of a game with more components than a set holds in itself: what it takes to work out
    add_test(NAME purrc_schedule_memory
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/schedule_memory_test.mjs" "${PURRC_PATH}")
    # Every file purrc would write the same is left alone, its time and all (outputs_kept_test.mjs)
    add_test(NAME purrc_outputs_kept
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/outputs_kept_test.mjs" "${PURRC_PATH}")
endif()
# Real multi-object ThinLTO links, including pinned deterministic math, container ownership and tasks.
foreach(fixture crossplatform nested tasks)
    purr_add_game(purrc_e2e_${fixture}_split SPLIT_CODE SOURCES e2e/${fixture}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/${fixture}_test.c)
    target_include_directories(purrc_e2e_${fixture}_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(fixture STREQUAL "nested")
        target_compile_definitions(purrc_e2e_${fixture}_split PRIVATE NESTED_HASH=9570809068599555149ull)
    endif()
    add_test(NAME purrc_e2e_${fixture}_split COMMAND purrc_e2e_${fixture}_split)
endforeach()
# Games with objects in more than one place, their C in parts as a debug build has it
foreach(fixture objects_same objects_workers)
    purr_add_game(purrc_e2e_${fixture}_split LAYOUT SPLIT_PLUMBING SPLIT_CODE SOURCES e2e/${fixture}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/${fixture}_test.c)
    target_include_directories(purrc_e2e_${fixture}_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${fixture}_split COMMAND purrc_e2e_${fixture}_split)
endforeach()

purr_e2e_test(evaluation_order SOURCES e2e/evaluation_order.purr e2e/evaluation_order_c.c) # Left to right, whatever order C would pick
purr_e2e_test(spawn_sometimes) # A Spawn in a side of ?:, after &&, || and ??, and in a loop's condition: made only when that side runs
purr_e2e_test(prototype_codegen) # Nested foreach receivers, stored vector writes and numeric literals widened into a struct for C
purr_e2e_test(increments) # ++i and i++ as values, in their turn
purr_e2e_test(random) # Random's state in the world, and the match's seed: the same bits on every platform
purr_e2e_test(random_local_order)
purr_add_game(purrc_e2e_random_local_first SOURCES e2e/random_local_order.purr NAME game DEFINES LOCAL_FIRST
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/random_local_order_test.c")
target_include_directories(purrc_e2e_random_local_first PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_random_local_first COMMAND purrc_e2e_random_local_first)
purr_e2e_test(rolls) # Random.NextInt and the like on the type, and Random.seed: a system's rolls for its entity, with no state
purr_e2e_test(views)
purr_e2e_test(mut_callables) # Mutable callable arguments forward storage through dispatch and captured helpers.
purr_e2e_test(callable_containers) # A Func of lists, maps, sets and arrays, in a field, a parameter, a local and a result
purr_e2e_test(assets) # Files a game is built with, read by name: each type, globs, a grid read and sampled, match code
purr_e2e_test(assets_plain) # ...and the same game with none: its world is the same bytes
purr_e2e_test(asset_borrows) # Synchronous helpers borrow asset lists/maps without retaining the pack
purr_e2e_test(asset_borrows_unused) # Collection signatures alone need their C types, without enabling asset loading
purr_e2e_test(asset_psds) # Photoshop's saved composite images, packed as Grid2<Color> assets
purr_e2e_test(asset_images) # JPEG, TGA and BMP imports through the same pixel assets
purr_e2e_test(asset_defaults) # A field's default that names an asset: the match's text and bytes, this machine's images and meshes
purr_e2e_test(mesh_values)
purr_e2e_test(mesh_decode) # Mesh<V>.Decode: a file's bytes in match code, the vertices its asset has
purr_e2e_test(mesh_runtime) # Mesh(vertices, indices): static meshes a game makes, values beside assets', known by their key
purr_e2e_test(build_code SOURCES e2e/build_code.purr e2e/build_code_c.c) # Assets and constants build code makes, read by match code and the pack
add_test(NAME purrc_build_code_strip # An asset only build code reads is left out of a stripped game
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/build_code.purr"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_code_strip" "-DBUILD_CC=${PURR_BUILD_CC}"
        "-DBUILD_INCLUDE=${PROJECT_SOURCE_DIR}/engine/include" "-DBUILD_ENGINE=${PROJECT_SOURCE_DIR}/engine/src"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/build_code_strip.cmake")
purr_e2e_test(asset_meshes) # Mesh assets: glTF and OBJ files as a vertex struct of the game's, read by views and by the match
purr_e2e_test(mesh_bones) # A Mesh with joints and weights: the model at rest, with its skeleton's bones
purr_e2e_test(baked_poses) # Baked poses: clips baked into rows, frames, linear blends, fades, heaviest bones and sockets
purr_e2e_test(skinned) # Checked catalogs, contracts, CPU pose edits, GLB decoding and match snapshots
purr_e2e_test(value_fresh) # Fresh pose constructors/conditional values skip copies while borrowed branches retain isolation
purr_e2e_test(retargeting) # Automatic humanoid characterization, calibrated pose transfer and manual corrections
purr_e2e_test(retargeting_baked) # Reusable rig profiles and retargeted clips use ordinary animation playback
purr_e2e_test(retargeting_dynamic) # Bake runtime-loaded clips/catalogs once, then retain ordinary owned animations
if(PURR_NODE)
    add_test(NAME purrc_retarget_assets
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/retarget_assets.mjs"
            "${PURRC_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/retarget-assets" "${PROJECT_SOURCE_DIR}")
    set_tests_properties(purrc_retarget_assets PROPERTIES TIMEOUT 120)
endif()
# Run the same asset/snapshot checks through the shipping loader, including
# prehashed raw-pack fingerprint requests.
set(private_names_dir "${CMAKE_CURRENT_BINARY_DIR}/release_names")
file(GLOB_RECURSE private_names_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/e2e/skinned/*")
add_custom_command(
    OUTPUT "${private_names_dir}/game.c" "${private_names_dir}/game.h" "${private_names_dir}/game_pack.c"
        "${private_names_dir}/game_identity.c"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${private_names_dir}"
    COMMAND "${PURRC_PATH}" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/skinned.purr"
        -o "${private_names_dir}" --name game --pack-c --strip-names
    DEPENDS ${PURRC_DEPENDS} e2e/skinned.purr ${private_names_assets} VERBATIM)
add_executable(purrc_release_names_tests e2e/skinned_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c"
    "${private_names_dir}/game.c" "${private_names_dir}/game_pack.c" "${private_names_dir}/game_identity.c")
target_include_directories(purrc_release_names_tests PRIVATE "${private_names_dir}" "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_release_names_tests PRIVATE "$<TARGET_PROPERTY:purrc_e2e_skinned,COMPILE_DEFINITIONS>")
target_link_libraries(purrc_release_names_tests PRIVATE purr)
add_test(NAME purrc_release_names COMMAND purrc_release_names_tests)
purr_e2e_test(animation_imports) # Cleaned exporter names, selected clips and combined source catalogs
purr_e2e_test(animation_lookup) # Bool/out catalogs, failure defaults, evaluation order and owned outputs
purr_e2e_test(skinned_scratch) # Owned model structs reclaim temporary lists after each entity and frame
purr_e2e_test(fbx_assets) # ASCII/binary FBX assets, checked catalogs, CPU poses and match snapshots
purr_e2e_test(blend_shapes) # FBX blend channels and GLB morph targets: lookup, Shaped in the match and views, snapshots
target_compile_definitions(purrc_e2e_fbx_assets PRIVATE FBX_HASH=17288896357124219867ull)
purr_e2e_test(skinned_defaults) # Model defaults retain dependency identity while unrelated visual assets reload
purr_e2e_test(animations) # Animation-only assets, inferred members, dynamic catalogs and persistent ownership
# Native alone: each runs purrc and reads the C it writes, dozens of times one after another, and the web preset's
# purrc is the same program built for this machine, with nothing of it run as WebAssembly. Their limits are for a
# hang: on a loaded machine the skinned one passed 120 s (3 to 33 s seen)
if(PURR_NODE AND NOT PURR_WEB)
    add_test(NAME purrc_animations_identity
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/animations_identity.mjs"
            "${PURRC_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/animations-identity" "${PROJECT_SOURCE_DIR}")
    set_tests_properties(purrc_animations_identity PROPERTIES TIMEOUT 300)
    add_test(NAME purrc_skinned_default_identity
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/skinned_default_identity.mjs"
            "${PURRC_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/skinned-default-identity" "${PROJECT_SOURCE_DIR}")
    set_tests_properties(purrc_skinned_default_identity PROPERTIES TIMEOUT 300)
endif()
# Stored decoded Animation bytes now use immutable model descriptors. Native
# ASan and WASM agree on this intentional ownership/hash change; pose bits stay
# unchanged and the fixture checks snapshot and serialized-value equivalence.
target_compile_definitions(purrc_e2e_skinned PRIVATE SKINNED_HASH=5970367692338447994ull)
purr_e2e_test(stages) # Enum phases, local offsets and whole-phase ordering in every schedule
purr_e2e_test(task_grids) # Grids a task keeps across its waits, local and match tasks', a read's and the pack's among them
purr_add_game(purrc_e2e_task_grids_hiding SOURCES e2e/task_grids.purr NAME game DEFINES HIDES
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/task_grids_test.c") # ...told to players
target_include_directories(purrc_e2e_task_grids_hiding PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_task_grids_hiding COMMAND purrc_e2e_task_grids_hiding)
# Grids an async function takes: copies of its own made at the call, kept across waits, packed, migrated; and a view
# that hands its chunk to a local task as mut, indexing its chunks by place
purr_e2e_test(task_grid_params LAYOUT)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_task_grid_params PRIVATE purr_platform) # purr_migrate_world, as a hot reload does
    target_compile_definitions(purrc_e2e_task_grid_params PRIVATE TASK_GRID_MIGRATION=1)
endif()
purr_e2e_test(ownership) # Views `with ownership` and `without ownership`: this machine's player's entities, and the others
purr_e2e_test(ownership_below SOURCES e2e/ownership_below.purr e2e/ownership_below.tprefab) # An owner is its children's too
purr_e2e_test(ownership_alone SOURCES e2e/ownership_below.purr e2e/ownership_below.tprefab e2e/ownership_alone.purr) # ...unless the game says it isn't
purr_e2e_test(ownership_below_many) # ...in a game the children's owners would take past the limit of archetypes
purr_e2e_test(ownership_events) # Event-time ownership, lifecycle/availability, replay and recipient privacy
purr_e2e_test(conditional)
purr_e2e_test(remainder) # a % b of floats, and a ?: whose sides may be nothing
purr_e2e_test(switch_values)
purr_e2e_test(input_bounds)
purr_e2e_test(structs)
purr_e2e_test(methods)
purr_e2e_test(method_names) # What a name in a type's method means where something outside the type has it too
purr_e2e_test(device_names) # A game's type called like a device: the game's is meant
purr_e2e_test(overloads) # Default values, named arguments, and functions, methods and systems that share a name
purr_e2e_test(overloads_extern SOURCES e2e/overloads_extern.purr e2e/overloads_extern_c.c) # ...and C functions, which have neither
purr_e2e_test(overload_picks SOURCES e2e/overload_picks.purr e2e/overload_picks_c.c) # Which of them a call means, as C# picks
# virtual and override: a package's overrides of the game's code, and the game's of the package's. What only
# replaced code spawned is in no archetype, so the system that needs it matches nothing
purr_e2e_test(overrides SOURCES e2e/overrides/game.purr PACKAGES Expansion e2e/overrides/Expansion/expansion.purr
    WARNINGS "system 'Haunt' never runs")
purr_e2e_test(singleton_params) # Explicit singleton values, caller capabilities and local-field sidecars
purr_e2e_test(operators)
purr_e2e_test(events)
purr_e2e_test(scene_spawned SOURCES e2e/scene_spawned.purr e2e/scene_spawned.tprefab) # a scene's objects, made as the bake makes them
purr_e2e_test(spawned) # Spawned after every EarlySpawned of what's made with it, matched then, in both worlds
purr_e2e_test(spawned_threads) # ...noted and sent on the tick's own thread, in one thread's order, whatever spawned it
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_spawned_threads PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_spawned_threads PRIVATE PURR_SPAWNED_THREADS=1)
endif()
purr_test_parallel_work(purrc_e2e_spawned_threads 1)
purr_e2e_test(events_lookup) # Verified event target rows and fallback after structural changes
purr_e2e_test(events_batch) # Queue-page runs preserve recording order, filters, defaults and C observers
purr_e2e_test(events_runs) # Runs of events taken in their own loop: found, moved, other and gone targets, against C
purr_e2e_test(commands)
# `with ownership` and `without ownership` on command handlers: by the sender, from two players, with and without its name
purr_e2e_test(command_ownership)
# Commands in channels, unordered ones, and a command of a file's bytes, in chunks: on a slow network too
purr_e2e_test(commands_channels)
set_tests_properties(purrc_e2e_commands_channels PROPERTIES TIMEOUT 300)
# Commands only the machine that runs a match sends, with no player in it too, where every player has the whole match and
# where some of it is hidden
purr_e2e_test(host_commands)
purr_add_game(purrc_e2e_host_commands_hidden SOURCES e2e/host_commands.purr NAME game DEFINES HIDES
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/host_commands_test.c)
target_include_directories(purrc_e2e_host_commands_hidden PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_host_commands_hidden COMMAND purrc_e2e_host_commands_hidden)
# Commands holding lists of ints, floats, enums, entities and structs: packed, repaired, bounded, refused, and in chunks
purr_e2e_test(command_lists)
add_test(NAME purrc_command_schema
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/command_schema"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/command_schema.cmake")
# The C# front end's API of Purr's built-ins, checked in, is what purrc writes now
add_test(NAME purrc_csharp_api
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" -DOPTION=--csharp-api
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/csharp_api/PurrNet.Cheetah.Builtins.g.cs"
        "-DCHECKED_IN=${PROJECT_SOURCE_DIR}/unity/dev.purrnet.cheetah/Runtime/Api/PurrNet.Cheetah.Builtins.g.cs"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/csharp_api.cmake")
add_test(NAME purrc_csharp_api_godot
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" -DOPTION=--csharp-api-godot
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/csharp_api_godot/PurrNet.Cheetah.Builtins.g.cs"
        "-DCHECKED_IN=${PROJECT_SOURCE_DIR}/godot/addons/purr/csharp/Api/PurrNet.Cheetah.Builtins.g.cs"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/csharp_api.cmake")
add_test(NAME purrc_map_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/map_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/map_layout.cmake")
# A constant whose list a match keeps as an object is in the game's hash, as a world from before it changed has the old one
add_test(NAME purrc_constant_objects_hash
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/constant_objects_hash"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/constant_objects_hash.cmake")
# A game that calls neither of Navigation's functions that Add has the kinds of entity it has without it
add_test(NAME purrc_changes_reached
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DPACKAGES=${PROJECT_SOURCE_DIR}/packages"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/changes_reached"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/changes_reached.cmake")
# An Entity<Enemy> field is an Entity in the layout: one game hash, and a reload carries its handles by name
add_test(NAME purrc_entity_of_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/entity_of_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/entity_of_layout.cmake")
# A Prefab's value in the layout: an enum of the prefabs' names, and a container of them marked with the game's prefabs
add_test(NAME purrc_prefab_value_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/prefab_value_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/prefab_value_layout.cmake")
# A flags enum in generated C and in the layout: what a game with one has, and that a game with none has nothing of it
add_test(NAME purrc_flags_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/flags_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/flags_layout.cmake")
add_test(NAME purrc_task_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/task_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/task_layout.cmake")
purr_e2e_test(local)
# `local` fields of the match's components and singletons: this machine's, outside the match
purr_e2e_test(local_fields WARNINGS "'box' is 'mut' but never written")
purr_e2e_test(local_fields_plain) # ...whose match is the same without them
purr_e2e_test(local_fields_net) # ...and what a client's wrong predictions do to them, on a network
purr_e2e_test(local_events) # Local handlers of the match's events: heard once, whatever a client predicted
purr_e2e_test(start_events) # ...and of what the start sent, on the machine that ran it
purr_e2e_test(shown_command_hazard)
purr_e2e_test(shown_events) # A shown line's event ([Shown]): heard once, whatever a correction does to what it is handed
purr_e2e_test(shown_cost) # ...ten thousand of them a tick: heard or not, the same world (and what a tick costs, from a release build)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_shown_cost PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_shown_cost PRIVATE PURR_SHOWN_COST_THREADS=1)
endif()
purr_e2e_test(changed_events) # Changed<Health.value>: a field that changed over a tick, heard by local handlers
purr_e2e_test(world_own_set) # A system's own `mut` component that its World changes too, of other entities: the row's copy read and put back through the World
purr_e2e_test(world_own_edit_costs) # What rewriting a system's own `mut` component to `world.Edit<T>(this)` costs and saves
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_own_edit_costs PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_own_edit_costs PRIVATE PURR_OWN_EDIT_COSTS_THREADS=1)
endif()
purr_e2e_test(dev_build) # `dev` declarations left out of a build without dev...
purr_add_game(purrc_e2e_dev_build_dev DEV SOURCES e2e/dev_build.purr NAME game # ...and in one with them
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/dev_build_test.c")
target_include_directories(purrc_e2e_dev_build_dev PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_dev_build_dev PRIVATE DEV_BUILD)
add_test(NAME purrc_e2e_dev_build_dev COMMAND purrc_e2e_dev_build_dev)
# A dev scene as a scenario, which --scene starts in with its fields or by its name alone
purr_add_game(purrc_e2e_dev_scene DEV SCENE "Battle { side = 100, alone = true }" SOURCES e2e/dev_scene.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/dev_scene_test.c")
target_include_directories(purrc_e2e_dev_scene PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_dev_scene COMMAND purrc_e2e_dev_scene)
purr_add_game(purrc_e2e_dev_scene_named DEV SCENE Battle SOURCES e2e/dev_scene.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/dev_scene_test.c")
target_include_directories(purrc_e2e_dev_scene_named PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_dev_scene_named PRIVATE NAMED_ONLY)
add_test(NAME purrc_e2e_dev_scene_named COMMAND purrc_e2e_dev_scene_named)
# Tweaks with their tweaks.json, read as constants without dev and from the match with it
purr_e2e_test(tweaks SOURCES e2e/tweaks/game.purr WARNINGS "'Gone' isn't a tweak in this game")
purr_add_game(purrc_e2e_tweaks_dev DEV SOURCES e2e/tweaks/game.purr NAME game WARNINGS "'Gone' isn't a tweak in this game"
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/tweaks_test.c")
target_include_directories(purrc_e2e_tweaks_dev PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_tweaks_dev PRIVATE TWEAKS_LIVE)
add_test(NAME purrc_e2e_tweaks_dev COMMAND purrc_e2e_tweaks_dev)
# A dev build's inspector: its packets, and changes to the match through the server and to the local world here
purr_add_game(purrc_e2e_inspect DEV SOURCES e2e/inspect.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/inspect_test.c")
target_include_directories(purrc_e2e_inspect PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_inspect COMMAND purrc_e2e_inspect)
# ...and what a run's `get` prints of them, every kind of value
purr_add_game(purrc_e2e_inspect_get DEV SOURCES e2e/inspect_get.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/inspect_get_test.c")
target_include_directories(purrc_e2e_inspect_get PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_inspect_get COMMAND purrc_e2e_inspect_get)
purr_e2e_test(changed_match) # ...and taken by match handlers, in rounds while their own changes go on
# ...whose handlers changing what they watch without end stop the program
purr_add_game(purrc_e2e_changed_endless SOURCES e2e/changed_match.purr NAME game DEFINES ENDLESS
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/changed_match_test.c")
target_include_directories(purrc_e2e_changed_endless PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_changed_endless PRIVATE ENDLESS) # (DEFINES is the Purr code's: the host stops by an exit code)
add_test(NAME purrc_e2e_changed_endless COMMAND purrc_e2e_changed_endless changed_match_plain_host)
set_tests_properties(purrc_e2e_changed_endless PROPERTIES PASS_REGULAR_EXPRESSION "an endless chain of events: .*Changed<Unit.hp>")
purr_e2e_test(visibility_lifecycle) # Local availability differs from genuine match lifecycle
purr_e2e_test(visibility_host_lifecycle) # ...and what a host and a guest each hear of pieces destroyed and hidden
purr_e2e_test(local_events_same) # Events only local code handles: the match they cost nothing,
purr_e2e_test(local_events_plain) # ...which is the same without them
# Views and raises: a game lowered from C# simulated classes whose Views reach Unity's
# objects and which raise C# events, built as it lowers, with the made events they send and local handlers that hear
# them, and from the same C# with every View and raise deleted. Both print each tick's hash, and the two are the same:
# what only shows never changes the simulation. The two Purr files are the C# front end's own pins
# (compiler/csharp/tests/identity-shown).
set(PURR_SHOWN_LINES "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-shown")
configure_file("${PURR_SHOWN_LINES}/identity-shown.purr.expected" "${CMAKE_CURRENT_BINARY_DIR}/shown_lines/shown/game.purr" COPYONLY)
configure_file("${PURR_SHOWN_LINES}/identity-shown.without-shown.expected" "${CMAKE_CURRENT_BINARY_DIR}/shown_lines/plain/game.purr" COPYONLY)
purr_add_game(purrc_e2e_shown_lines SOURCES "${CMAKE_CURRENT_BINARY_DIR}/shown_lines/shown/game.purr" e2e/shown_lines_heard.purr e2e/shown_lines_echo.purr
    NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shown_lines_test.c")
target_compile_definitions(purrc_e2e_shown_lines PRIVATE SHOWN_LINES=1)
# (A local that only shown lines read is read by nothing once they are deleted, which the lowering writes as
# `_ = value`: the value is still worked out, and purrc has nothing to warn of)
purr_add_game(purrc_e2e_shown_lines_plain SOURCES "${CMAKE_CURRENT_BINARY_DIR}/shown_lines/plain/game.purr" e2e/shown_lines_echo.purr
    NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shown_lines_test.c")
foreach(target purrc_e2e_shown_lines purrc_e2e_shown_lines_plain)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${target} COMMAND ${target})
endforeach()
# A lowered .purr's `<file>.map` (Unity's C#, Godot's GDScript): the C's #line name the lines it came from
add_test(NAME purrc_line_map
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/line_map"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/line_map.cmake")
# ...and by it, the schedule is said in each front end's own names and places, with its hints
add_test(NAME purrc_schedule_hosts
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DCASES=${CMAKE_CURRENT_SOURCE_DIR}/schedule_hosts"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/schedule_hosts" -P "${CMAKE_CURRENT_SOURCE_DIR}/schedule_hosts.cmake")
# ...and a use of a reference its developer didn't test is said in each engine's words, at its line
add_test(NAME purrc_untested_hosts
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DCASES=${CMAKE_CURRENT_SOURCE_DIR}/untested_hosts"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/untested_hosts" -P "${CMAKE_CURRENT_SOURCE_DIR}/untested_hosts.cmake")
# ...and by it, a helper two assemblies' Purr both have is one
add_test(NAME purrc_shared_helpers
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/shared_helpers"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/shared_helpers.cmake")
string(REPLACE ";" "|" PURR_SHOWN_LINES_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_shown_lines_same
    COMMAND "${CMAKE_COMMAND}" "-DSHOWN=$<TARGET_FILE:purrc_e2e_shown_lines>" "-DPLAIN=$<TARGET_FILE:purrc_e2e_shown_lines_plain>"
        "-DEMULATOR=${PURR_SHOWN_LINES_EMULATOR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/shown_lines_same.cmake")
# ...and a game whose Views make the simulation keep what they are handed (a Transform for a class that reads its own
# nowhere else, a count in a task's frame for each View it sends): the two worlds' hashes differ, and their entities
# and every field the game's code reads are the same tick for tick. A View never changes what the simulation
# computes (compiler/csharp/tests/identity-shown-keeps).
set(PURR_SHOWN_KEEPS "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-shown-keeps")
configure_file("${PURR_SHOWN_KEEPS}/identity-shown-keeps.purr.expected" "${CMAKE_CURRENT_BINARY_DIR}/shown_keeps/shown/game.purr" COPYONLY)
configure_file("${PURR_SHOWN_KEEPS}/identity-shown-keeps.without-shown.expected" "${CMAKE_CURRENT_BINARY_DIR}/shown_keeps/plain/game.purr" COPYONLY)
foreach(kind shown plain)
    purr_add_game(purrc_e2e_shown_keeps_${kind} SOURCES "${CMAKE_CURRENT_BINARY_DIR}/shown_keeps/${kind}/game.purr" e2e/shown_keeps_seen.purr
        NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/shown_keeps_test.c")
    target_include_directories(purrc_e2e_shown_keeps_${kind} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_shown_keeps_${kind} COMMAND purrc_e2e_shown_keeps_${kind})
endforeach()
add_test(NAME purrc_shown_keeps_same
    COMMAND "${CMAKE_COMMAND}" "-DSHOWN=$<TARGET_FILE:purrc_e2e_shown_keeps_shown>" "-DPLAIN=$<TARGET_FILE:purrc_e2e_shown_keeps_plain>"
        "-DEMULATOR=${PURR_SHOWN_LINES_EMULATOR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/shown_keeps_same.cmake")
# `View(...)`: a game lowered from C# simulated classes with this machine's lines in View
# lambdas, built as it lowers, with the events the Views are short for and local handlers that hear them, and from the
# same C# with every View deleted. The two print the same hash every tick: a View never changes the simulation. The
# two Purr files are the C# front end's own pins (compiler/csharp/tests/identity-view).
set(PURR_VIEW_LAMBDA "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-view")
configure_file("${PURR_VIEW_LAMBDA}/identity-view.purr.expected" "${CMAKE_CURRENT_BINARY_DIR}/view_lambda/viewed/game.purr" COPYONLY)
configure_file("${PURR_VIEW_LAMBDA}/identity-view.without-shown.expected" "${CMAKE_CURRENT_BINARY_DIR}/view_lambda/plain/game.purr" COPYONLY)
purr_add_game(purrc_e2e_view_lambda SOURCES "${CMAKE_CURRENT_BINARY_DIR}/view_lambda/viewed/game.purr" e2e/view_lambda_heard.purr
    NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/view_lambda_test.c")
target_compile_definitions(purrc_e2e_view_lambda PRIVATE VIEW_LAMBDA=1)
purr_add_game(purrc_e2e_view_lambda_plain SOURCES "${CMAKE_CURRENT_BINARY_DIR}/view_lambda/plain/game.purr"
    NAME game HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/view_lambda_test.c")
foreach(target purrc_e2e_view_lambda purrc_e2e_view_lambda_plain)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${target} COMMAND ${target})
endforeach()
add_test(NAME purrc_view_lambda_same
    COMMAND "${CMAKE_COMMAND}" "-DSHOWN=$<TARGET_FILE:purrc_e2e_view_lambda>" "-DPLAIN=$<TARGET_FILE:purrc_e2e_view_lambda_plain>"
        "-DEMULATOR=${PURR_SHOWN_LINES_EMULATOR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/shown_lines_same.cmake")
purr_e2e_test(verified_views) # `verified` parameters: what views read of the world the server confirmed
purr_e2e_test(verified_heap) # ...its text, lists, maps, sets and grids, from its own heap
purr_e2e_test(view_queries) # Queries in views and local handlers: blended, `verified`, or as an event's tick left them
purr_e2e_test(view_lookup_size) # Partial-field interpolation across many archetypes stays within WASM function limits
purr_e2e_test(task_clock_bounds) # Negative deadlines, saturating waits and signed tick wrap have defined C arithmetic
purr_e2e_test(enums)
purr_e2e_test(scenes)
purr_e2e_test(scenes_local)
purr_e2e_test(scenes_fallback)
purr_e2e_test(scenes_switch) # Scene.Switch, and functions that load, switch and unload
purr_e2e_test(scenes_switch_local) # ...in local code, where the startup scene only comes back offline
purr_e2e_test(scene_lifetime) # Unity scene container and read-only PlayerJoined spawner
purr_e2e_test(scene_move) # Scene.Move: an entity and what is under it go to another scene, as MoveGameObjectToScene
purr_e2e_test(match_events_each) # [Each]: an event of the whole match heard by each entity of a class, with its scene
purr_e2e_test(match_events_each_time) # ...beside the loop by hand: the same result, and its time (PURR_EACH_TIME=10000)
purr_e2e_test(scene_loads) # SceneLoads: a scene opened by its number, as each engine's code asks, and others beside it
purr_e2e_test(rejoined) # PlayerJoined.rejoined: leaving and returning, a number given away, a saved match, a migration
purr_e2e_test(scenes_join_again) # Scene.JoinAgain: a restart's scene hears its players join again, from a snapshot too
purr_e2e_test(scene_filters) # with scene, without scene: systems, views and handlers by an entity's scene
purr_e2e_test(scene_queries) # ...and in queries: rows gone through by loops, indexes, functions, tasks, views and local handlers
purr_e2e_test(text_arrays) # Arrays of text, lists and structs that hold them, each element its holder's own
purr_e2e_test(actions)
purr_e2e_test(tasks)
purr_e2e_test(match_clock) # The match's time scale, its fixed step, and the waits that follow them
purr_e2e_test(match_clock_start) # ...set as the match starts, before its first tick
purr_e2e_test(match_clock_plain) # ...and the same names in a program that never sets the scale
purr_e2e_test(match_clock_kept) # ...and a [FixedStep] system whose passing rows are kept: none in a tick without the step
purr_e2e_test(match_clock_costs) # ...and what ten thousand waits and a paused step cost a tick, printed
set_tests_properties(purrc_e2e_match_clock_costs PROPERTIES TIMEOUT 600)
purr_e2e_test(tasks_local)
purr_e2e_test(tasks_local_fields) # Local tasks that read and write their entity's local fields, after a worker
purr_e2e_test(tasks_same_line) # Tasks one line starts again and again, each of which makes things of its own, and what a told wait says
purr_e2e_test(local_workers)
purr_e2e_test(objects_workers) # A worker's objects are in stores of its own, and what goes in and out has plain values
purr_e2e_test(objects_constants) # A constant and a row of data that a component has too: the match has an object of each
purr_e2e_test(objects_constants_inside) # ...and one with another's object in it
purr_e2e_test(objects_constants_built) # ...and those that code makes
purr_e2e_test(objects_assets) # ...and a file the game is built with, which nothing changes: each place has an object of its own
purr_e2e_test(objects_local)   # ...which this machine's own code reads as they are
purr_e2e_test(objects_keys)    # ...and keeps as the keys of its maps, however they get there
purr_e2e_test(objects_lists)   # A list two places have, whose methods run code that puts another there
purr_e2e_test(objects_copied SOURCES e2e/objects_copied.purr e2e/objects_copied_values.purr) # ...and Purr's own code, where '=' copies
purr_e2e_test(objects_grid)    # Objects in the cells of a grid: who has each, as cells are written over, cleared and go with their grid
purr_e2e_test(objects_order)   # Which object a line writes to, where what it runs puts another in its place
purr_e2e_test(objects_overrides SOURCES e2e/objects_overrides/game.purr PACKAGES Base e2e/objects_overrides/Base/base.purr) # A package's class whose methods the game overrides, held in two places
purr_e2e_test(objects_loops) # A loop goes over an array itself, as over a list, whoever changes it
purr_e2e_test(objects_looked) # ...and over an object's, where the code comes to it through another entity or a function
purr_e2e_test(objects_waits) # What a task that waits keeps of the objects it had
purr_e2e_test(objects_functions) # A class with a function in a field, which two places of this machine have
purr_e2e_test(objects_plain_code) # What code of plain values is handed, and changes, by one name and by two
purr_e2e_test(objects_rings SOURCES e2e/objects_rings.purr e2e/objects_rings_values.purr) # Objects that hold each other, copied and said as values
purr_e2e_test(objects_kinds) # Rings of one kind of object that hold rings of another
purr_e2e_test(objects_outside) # ...and what JSON, a function that can fail and rows with nothing in some give
purr_e2e_test(objects_fails) # ...and an error that is one, and a plain struct's list through a T?
purr_e2e_test(objects_prefabs) # ...and a constant a prefab gives to more than one place
purr_e2e_test(objects_helpers) # The match's functions, called by this machine's own code
purr_e2e_test(objects_parted) # `x = x.Copy();`: another list for one of two names
purr_e2e_test(objects_compared) # Which of two objects one is, and a loop through a copy of a list
purr_e2e_test(lines_apart) # Lines that take more than one of C's, each of which once gave C that doesn't compile
purr_add_game(purrc_e2e_lines_apart_stored OBJECTS_STORED SOURCES e2e/lines_apart.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/lines_apart_test.c")
target_include_directories(purrc_e2e_lines_apart_stored PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_lines_apart_stored COMMAND purrc_e2e_lines_apart_stored)
purr_e2e_test(lines_apart_front) # ...and as a front end writes them
purr_e2e_test(made_objects) # What a [Made] function makes where a look runs it
purr_e2e_test(objects_own)     # This machine's own objects: its state, components, local fields, tasks and events
purr_e2e_test(objects_kept)    # ...and those of the match's it keeps
purr_e2e_test(objects_kept_loops) # ...and one the match has no more is said where a loop reads it, and nowhere else
purr_e2e_test(objects_picked_changed SOURCES e2e/objects_picked_changed.purr e2e/objects_picked_changed_said.purr) # An object that a call gives or a line picks, changed by that line
purr_e2e_test(objects_loop_writes) # ...and what one changes in an object is what it reads after that, whoever has a copy of the world
purr_e2e_test(objects_made_by_kind) # ...and systems that make objects in runs, over kinds of entity of which some have objects and some don't
purr_test_object_runs(purrc_e2e_objects_made_by_kind 1u)
purr_e2e_test(objects_back)    # ...of which one that goes is found again once it's back
purr_e2e_test(objects_back_hidden) # ...also where the match hid it for a while
purr_e2e_test(objects_no_heap)    # No text, list or map in the game, so its worlds have no heap
purr_e2e_test(objects_local_heap) # ...and only what a machine keeps of the match's state has some
purr_e2e_test(objects_same)    # ...and which of all of them are one
purr_e2e_test(objects_new_same) # ...and that a new one is none of them
purr_e2e_test(objects_renewed) # A list that gets to be one nobody else has is copied only where another has it
purr_e2e_test(objects_sorted)  # ...and lists of them put in order by what is in them, in each kind of code
purr_e2e_test(objects_last_shown) # ...and what Hidden tells of one that has changed or gone since the last frame
purr_e2e_test(objects_glide)   # What a frame shows of one a field holds, and of the same one in a list
purr_test_parallel_work(purrc_e2e_objects_glide 20000000u) # (As objects_parallel's)
purr_e2e_test(objects_glide_alike) # ...as of a struct, which is a plain value, whatever becomes of the fields
purr_e2e_test(objects_shards)  # ...in a split world, of the other shards' worlds it draws
purr_add_game(purrc_e2e_objects_glide_embed EMBED SOURCES e2e/objects_glide.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_glide_embed_test.c") # ...and is given of them
target_include_directories(purrc_e2e_objects_glide_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_glide_embed COMMAND purrc_e2e_objects_glide_embed)
purr_e2e_test(objects_made)    # ...and an entity whose objects change before it is made
if(PURR_PLATFORM)
    purr_e2e_test(objects_carried LAYOUT) # ...and that a new build takes over, as a hot reload does (purr_migrate_world)
    target_link_libraries(purrc_e2e_objects_carried PRIVATE purr_platform)
    purr_e2e_test(objects_carried_new LAYOUT) # ...to one whose new fields start with objects
    target_link_libraries(purrc_e2e_objects_carried_new PRIVATE purr_platform)
    purr_e2e_test(objects_carried_local LAYOUT) # ...and with them what this machine's own maps find by them
    target_link_libraries(purrc_e2e_objects_carried_local PRIVATE purr_platform)
    purr_e2e_test(objects_constants_carried LAYOUT) # ...and what it has of the game's constants, where the two builds say the same
    target_link_libraries(purrc_e2e_objects_constants_carried PRIVATE purr_platform)
    purr_e2e_test(objects_ring_kinds LAYOUT) # Objects that lead back to themselves in each kind of code and state
    target_link_libraries(purrc_e2e_objects_ring_kinds PRIVATE purr_platform)
    # ...where nothing is hidden, and as an engine's dev build has the game
    purr_add_game(purrc_e2e_objects_ring_kinds_open LAYOUT EMBED DEV VISUALIZERS SOURCES e2e/objects_ring_kinds.purr NAME game DEFINES OPEN
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_ring_kinds_test.c")
    target_include_directories(purrc_e2e_objects_ring_kinds_open PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_e2e_objects_ring_kinds_open PRIVATE purr_platform)
    add_test(NAME purrc_e2e_objects_ring_kinds_open COMMAND purrc_e2e_objects_ring_kinds_open)
endif()
purr_e2e_test(objects_input)   # An input with a class in it: values on the way in, and one object for all of a tick in the match
target_compile_definitions(purrc_e2e_objects_input PRIVATE PURR_MAKING_CHECKS)
purr_e2e_test(objects_commands) # A command with a class in it, of a hidden player too, and a Main that starts with an object each time it loads
purr_e2e_test(objects_watched)  # What Changed<...> hears of an object: a change of what it has
purr_e2e_test(objects_local_main) # ...and one of this machine's own
purr_e2e_test(objects_hidden)  # Which player has which object where a match hides things, and that nothing tells of the others
# ...with every check worked out again from all of it, in parts, each object made by something, and systems on threads
purr_add_game(purrc_e2e_objects_hidden_checked SOURCES e2e/objects_hidden.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_hidden_test.c")
target_include_directories(purrc_e2e_objects_hidden_checked PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_objects_hidden_checked PRIVATE PURR_CLIENT_SPANS_CHECK PURR_MAKING_CHECKS
    PURR_CLIENT_SPLIT_ROWS=1u PURR_CLIENT_PART_PIECES=1u PURR_CLIENT_PARTS_ALWAYS)
purr_test_parallel_work(purrc_e2e_objects_hidden_checked 1u)
add_test(NAME purrc_e2e_objects_hidden_checked COMMAND purrc_e2e_objects_hidden_checked)
purr_e2e_test(objects_hidden_places) # ...nor of how many a call beside each one made, wherever that call stands
purr_e2e_test(objects_row_fields) # The lists that a look at another entity's local fields makes, which can move the others
purr_add_game(purrc_e2e_objects_row_fields_stored OBJECTS_STORED SOURCES e2e/objects_row_fields.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_row_fields_test.c")
target_include_directories(purrc_e2e_objects_row_fields_stored PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_row_fields_stored COMMAND purrc_e2e_objects_row_fields_stored)
purr_e2e_test(objects_plain_names) # A plain value and a class of one name, in two namespaces
purr_e2e_test(objects_ref_places) # A front end's `ref`, the place whatever object comes to be there, and lists a line makes compared
purr_e2e_test(objects_each_new) # Two calls written alike, each given a new object: each has its own
purr_e2e_test(objects_index) # A place in an object by an index that makes another, which can move the first
purr_e2e_test(objects_hidden_fails) # ...also those a function that fails leaves its `out`s with
purr_e2e_test(objects_hidden_input) # ...nor what the hidden player sends, of an input that has objects and makes some
purr_e2e_test(objects_hidden_waits) # ...nor what a task that waits keeps of them, and that one a player's machine guessed wrong lets go of its own
target_compile_definitions(purrc_e2e_objects_hidden_waits PRIVATE PURR_CLIENT_SPANS_CHECK PURR_MAKING_CHECKS)
purr_add_game(purrc_e2e_objects_hidden_waits_stored OBJECTS_STORED SOURCES e2e/objects_hidden_waits.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_hidden_waits_test.c")
target_include_directories(purrc_e2e_objects_hidden_waits_stored PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_objects_hidden_waits_stored PRIVATE HIDDEN_WAITS_STORED PURR_CLIENT_SPANS_CHECK PURR_MAKING_CHECKS)
add_test(NAME purrc_e2e_objects_hidden_waits_stored COMMAND purrc_e2e_objects_hidden_waits_stored)
purr_e2e_test(objects_placed)  # A prefab with objects of the match's placed on this machine alone, and tasks that wait with one
# ...as another program, an engine's, reads and writes them: each place a value of its own
purr_add_game(purrc_e2e_objects_given EMBED SOURCES e2e/objects_given.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_given_test.c")
target_include_directories(purrc_e2e_objects_given PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_given COMMAND purrc_e2e_objects_given)
purr_add_game(purrc_e2e_objects_ring_given EMBED OBJECTS_STORED SOURCES e2e/objects_ring_given.purr NAME game # ...those that hold themselves
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_ring_given_test.c")
target_include_directories(purrc_e2e_objects_ring_given PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_ring_given COMMAND purrc_e2e_objects_ring_given)
purr_add_game(purrc_e2e_objects_own_given EMBED SOURCES e2e/objects_own_given.purr NAME game # ...with no list between
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_own_given_test.c")
target_include_directories(purrc_e2e_objects_own_given PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_own_given COMMAND purrc_e2e_objects_own_given)
purr_e2e_test(objects_parallel) # Parallel loops whose steps look at objects, change them and make some
purr_test_parallel_work(purrc_e2e_objects_parallel 20000000u) # What a desktop takes: the web's is three times that, and its loops would stay on one thread
purr_add_game(purrc_e2e_objects_parallel_hiding SOURCES e2e/objects_parallel.purr NAME game DEFINES HIDES
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_parallel_test.c") # ...in a game that hides things
target_include_directories(purrc_e2e_objects_parallel_hiding PRIVATE "${PROJECT_SOURCE_DIR}/tests")
purr_test_parallel_work(purrc_e2e_objects_parallel_hiding 20000000u)
add_test(NAME purrc_e2e_objects_parallel_hiding COMMAND purrc_e2e_objects_parallel_hiding)
purr_e2e_test(objects_once)    # What a loop finds once before it runs, where another name, a call or a longer list could move it
purr_e2e_test(objects_sides)   # ...and one made where code runs only at times or more than once: `?:`, `&&`, `||`, `??`, a loop's condition
purr_e2e_test(objects_maybe_sides) # One value of a new object or of what may be nothing: the sides of `?:`, a switch's arms, before `??`
purr_e2e_test(objects_named)   # Components named as the store's own functions are
purr_e2e_test(objects_operators) # A class's own operators, which are handed the objects
purr_e2e_test(objects_operators_change)
purr_e2e_test(objects_interpolate) # A class's own Interpolate, which works on plain values
purr_e2e_test(objects_properties) # Setters used by a stored class's own methods; a list by a `using` name
purr_e2e_test(objects_element_properties) # ...and a property of an element: rows[i].half = v
purr_e2e_test(objects_cached) # Cached functions, which work on plain values: no object of the match's is one they gave before
purr_e2e_test(objects_fetch) # Built-in tasks that give a list: one of the game's, as its own tasks' is
purr_e2e_test(objects_constants_copies) # A constant that is a copy of another, and a field's default that is
purr_e2e_test(objects_assets_lent) # Assets, which are read where they are, and copied for the match
# Systems that change their entities' own objects on threads, and one after another where two entities have one
purr_e2e_test(objects_threads)
purr_test_parallel_work(purrc_e2e_objects_threads 100000u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_objects_threads PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_objects_threads PRIVATE PURR_OBJECTS_THREADS=1)
endif()
# ...and that spawn prefabs, whose entities' objects their rows make
purr_add_game(purrc_e2e_objects_spawn_threads OBJECTS_STORED SOURCES e2e/objects_spawn_threads.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/objects_spawn_threads_test.c")
target_include_directories(purrc_e2e_objects_spawn_threads PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_objects_spawn_threads COMMAND purrc_e2e_objects_spawn_threads)
purr_test_parallel_work(purrc_e2e_objects_spawn_threads 100000u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_objects_spawn_threads PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_objects_spawn_threads PRIVATE PURR_OBJECTS_THREADS=1)
endif()
purr_e2e_test(objects_put) # An object put in place of an element, of a variable's list or the match's
purr_e2e_test(objects_rows) # What a row makes, kept, let go of, and carried out of the system
# A view's loop on threads, which reads fields that have another object than the tick before
purr_e2e_test(objects_previous) # What a component had as the tick started, whatever became of its objects since
purr_test_parallel_work(purrc_e2e_objects_previous 10000u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_objects_previous PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_objects_previous PRIVATE PURR_PREVIOUS_THREADS=1)
endif()
purr_e2e_test(objects_glide_threads)
purr_test_parallel_work(purrc_e2e_objects_glide_threads 100000u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_objects_glide_threads PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_objects_glide_threads PRIVATE PURR_OBJECTS_THREADS=1)
endif()
purr_e2e_test(objects_glide_words SOURCES e2e/objects_glide_words.purr e2e/objects_glide_words_values.purr) # ...with text made on the way
purr_test_parallel_work(purrc_e2e_objects_glide_words 10000u)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_objects_glide_words PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_objects_glide_words PRIVATE PURR_OBJECTS_THREADS=1)
endif()
purr_e2e_test(task_handles LAYOUT)
purr_e2e_test(task_long_argument) # A list of hundreds of numbers, written where a task is given it
# What tasks cost a tick, printed: handles kept in a list, and a system whose rows may start a task (e2e/task_costs_test.c);
# the times are said, and how many times the handles' collector went through them is checked
purr_e2e_test(task_costs)
target_compile_definitions(purrc_e2e_task_costs PRIVATE PURR_TASKS_COUNTS=1)
set_tests_properties(purrc_e2e_task_costs PROPERTIES TIMEOUT 600)
# Each way a kept handle stops being kept, in a tick of its own: the collector frees it then and sweeps nothing between,
# and the world is the same tick for tick as with a sweep every tick (e2e/task_collect_test.c)
purr_e2e_test(task_collect)
target_compile_definitions(purrc_e2e_task_collect PRIVATE PURR_TASKS_COUNTS=1)
# Handles kept in a game with nothing that starts a task, and the same with its generated code in several files
purr_e2e_test(task_unstarted)
purr_add_game(purrc_e2e_task_unstarted_split SPLIT_PLUMBING SPLIT_CODE SOURCES e2e/task_unstarted.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/task_unstarted_test.c")
target_include_directories(purrc_e2e_task_unstarted_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_task_unstarted_split COMMAND purrc_e2e_task_unstarted_split)
purr_e2e_test(task_visibility)
# ...and with its generated code in several files, as a big game's is: what one names of another's is declared there
purr_add_game(purrc_e2e_task_visibility_split SPLIT_PLUMBING SPLIT_CODE SOURCES e2e/task_visibility.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/task_visibility_test.c")
target_include_directories(purrc_e2e_task_visibility_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_task_visibility_split COMMAND purrc_e2e_task_visibility_split)
purr_e2e_test(worker_handles)
purr_e2e_test(worker_priorities) # `priority:` on a local worker's call: order by priority, each level in turn, aging, cancelling, room
purr_e2e_test(comparisons_settled) # Comparisons that are always true or false: valid Purr, which builds under -Werror and gives its answer
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_task_handles PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_task_handles PRIVATE PURR_TASK_MIGRATION=1)
endif()
purr_e2e_test(worker_values)
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # Worker snapshots must preserve the debugger's typed local-list wrappers.
    purr_add_game(purrc_e2e_worker_values_visualizers VISUALIZERS
        SOURCES e2e/worker_values.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/worker_values_test.c")
    # VISUALIZERS needs debug info even in the MinGW Release preset.
    target_compile_options(purrc_e2e_worker_values_visualizers PRIVATE -g)
    target_include_directories(purrc_e2e_worker_values_visualizers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(PURR_PLATFORM)
        target_link_libraries(purrc_e2e_worker_values_visualizers PRIVATE purr_platform)
        target_compile_definitions(purrc_e2e_worker_values_visualizers PRIVATE PURR_WORKER_THREADS=1)
    endif()
    add_test(NAME purrc_e2e_worker_values_visualizers COMMAND purrc_e2e_worker_values_visualizers)
endif()
purr_e2e_test(worker_grids)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_scene_preparation PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_scene_preparation PRIVATE PURR_WORKER_THREADS=1)
    target_link_libraries(purrc_e2e_scene_preparation_assets PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_scene_preparation_assets PRIVATE PURR_WORKER_THREADS=1)
    target_link_libraries(purrc_e2e_local_workers PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_local_workers PRIVATE PURR_WORKER_THREADS=1)
    target_link_libraries(purrc_e2e_worker_values PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_worker_values PRIVATE PURR_WORKER_THREADS=1)
    target_link_libraries(purrc_e2e_worker_grids PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_worker_grids PRIVATE PURR_WORKER_THREADS=1)
endif()
purr_e2e_test(tasks_flow)
# The task games again with every pass checked against a look at every row of every task table (PURR_TASKS_CHECK:
# engine/src/tasks.c): what a pass is handed to end, to go on with and to take out is what going
# through the tables finds, or the game stops and says which task. Native: the check is the engine's, the same code.
# The games that keep match handles also have each tick the handles' collector skips swept all the same, and stop
# where that freed something.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    foreach(name tasks tasks_flow task_handles function_tasks task_owner task_told_to_end task_queries task_collect task_unstarted task_stops task_visibility visibility_waits
            objects_hidden_waits task_for_entity task_query_own intake_fields)
        add_test(NAME purrc_e2e_${name}_checked COMMAND purrc_e2e_${name})
        set_tests_properties(purrc_e2e_${name}_checked PROPERTIES ENVIRONMENT "PURR_TASKS_CHECK=1")
    endforeach()
endif()
purr_e2e_test(loops)
purr_e2e_test(constant_flow) # Known bool conditions agree for returns, switch exits, loops and out assignment
purr_e2e_test(strings)
# char: literals, a text's characters by index and by foreach, switch, keys, where they're kept, inputs and commands
purr_e2e_test(chars)
target_compile_definitions(purrc_e2e_chars PRIVATE CHARS_HASH=1290003964389138451ull)
purr_e2e_test(show_values)
purr_e2e_test(text_fields)
purr_e2e_test(written_values) # `var x = [1, 2]`, `Count([1, 2])`, `Rect(corner, size)`: a list's type and a rect's sides from what is written
purr_e2e_test(text_order) # `a.CompareTo(b)`: ordinal by code point, a sort by it, case ignored, text from bytes and the scratch area
add_test(NAME purrc_text_order_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_text_order/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/text_order_codegen.cmake")
purr_e2e_test(lists)
purr_e2e_test(foreach_locals) # Loops over lists that stay as they are, which are found once
purr_e2e_test(lists_held) # Lists in structs, and what stands in for lists inside lists
purr_e2e_test(lists_big SOURCES e2e/lists_big.purr e2e/lists_big_c.c) # Lists in chunks, and C reading them
purr_e2e_test(lists_from_names) # A list, a map or an array written out from names has copies of what they name
purr_e2e_test(lists_resize) # Resize: a list sized in one call, a few elements or chunks of them
purr_e2e_test(inner_lists) # A list in a list's element or a map's value, handed to a function that changes it, and sorted
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # The two lists that a sort compares are the debugger's typed list wrappers, as other list locals are.
    purr_add_game(purrc_e2e_inner_lists_visualizers VISUALIZERS
        SOURCES e2e/inner_lists.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/inner_lists_test.c")
    target_compile_options(purrc_e2e_inner_lists_visualizers PRIVATE -g) # VISUALIZERS needs debug info in every preset
    target_include_directories(purrc_e2e_inner_lists_visualizers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_inner_lists_visualizers COMMAND purrc_e2e_inner_lists_visualizers)
endif()
purr_e2e_test(lists_in_place) # A list read where it is written, whose type is its values'
purr_e2e_test(lists_own) # A function's own lists added to and removed from where they are
purr_e2e_test(lists_two_names) # One thing by two `mut` names, and a list of it only read
purr_e2e_test(lists_out SOURCES e2e/lists_out.purr e2e/lists_out_c.c) # `out List<T>`: lists C makes
purr_e2e_test(resident SOURCES e2e/resident.purr e2e/resident_c.c) # A match singleton's Resident field: a C library's state as the world's pages
purr_e2e_test(out_params SOURCES e2e/out_params.purr e2e/out_params_c.c) # `out` parameters and arguments, as C#'s
purr_e2e_test(generics) # Generic functions: inference, <> at calls, `has`, instantiations, a plain overload winning
purr_e2e_test(generic_structs) # Generic structs and methods: instantiations, methods with types of their own, `where`, inference through them
purr_e2e_test(loop_views) # Loops that keep a list's shape index it through a view: chunks, side by side, scratch, assets, snapshots
add_test(NAME purrc_loop_views_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_loop_views/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/loop_views_codegen.cmake")
purr_e2e_test(call_caches) # Calls from one place keep their callee's list caches in their caller's: lists changed between calls
target_compile_definitions(purrc_e2e_call_caches PRIVATE "GAME_C=\"${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_call_caches/game.c\"")
purr_e2e_test(json) # Json.Read<T> and Json.Write, and text as bytes, pieces and numbers
target_compile_definitions(purrc_e2e_json PRIVATE JSON_HASH=9747776051619718582ull)
purr_e2e_test(json_vectors) # ...vectors, quaternions and colors as arrays, sets as arrays, and maps by a number or an enum
target_compile_definitions(purrc_e2e_json_vectors PRIVATE JSON_VECTORS_CHECKS=46 JSON_VECTORS_HASH=3213805059950208566ull)
purr_e2e_test(optional_fields) # T? fields: in structs, components, singletons, scenes, events, commands, the input and data rows
target_compile_definitions(purrc_e2e_optional_fields PRIVATE OPTIONAL_FIELDS_HASH=9947495186508280943ull)
purr_e2e_test(grids SOURCES e2e/grids.purr e2e/grids_c.c) # Grids
purr_e2e_test(grid_values) # Grids code owns: locals, mut parameters, returns and Copy
purr_e2e_test(grid_bytes) # cells.ToBytes() and Grid3<T>.FromBytes(bytes): round trips, repairs, refusals, the bytes pinned
target_compile_definitions(purrc_e2e_grid_bytes PRIVATE GRID_BYTES_HASH=0xF9EAD962E215CDB8ull GRID_BYTES_SPOILED=3361)
purr_e2e_test(parallel) # Parallel loops over grids and lists
purr_e2e_test(parallel_list_batch) # Independent output lanes preserve exact reductions, calls and snapshots
purr_e2e_test(window_indices) # Task-local windows with global positions, offsets and partial writes
purr_e2e_test(parallel_work) # Unknown nested loop work must still select the worker pool
# These share the same behavioral check, with a different nested-loop form.
foreach(variant IN ITEMS condition step block constant)
    set(target purrc_e2e_parallel_work_${variant})
    purr_add_game(${target} SOURCES e2e/parallel_work_${variant}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/parallel_work_test.c")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(variant STREQUAL "constant")
        target_compile_definitions(${target} PRIVATE EXPECTED_ROUNDS=0u EXPECTED_TOTAL=45)
    endif()
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(parallel_fill) # A singleton's lists filled in their tick, and short lists of costly steps, still use the pool
if(PURR_PLATFORM) # ...the platform layer's threads, where there are some
    target_link_libraries(purrc_e2e_parallel_fill PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_parallel_fill PRIVATE PURR_PARALLEL_FILL_THREADS=1)
endif()
purr_e2e_test(parallel_query) # Parallel loops over a query's rows send in their foreach's order, on any threads
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_parallel_query PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_parallel_query PRIVATE PURR_PARALLEL_QUERY_THREADS=1)
endif()
purr_e2e_test(parallel_names) # Parallel loops whose steps read variables named as their tasks' own members were
purr_e2e_test(row_loops) # Plain loops over a query's rows, on any threads: the world they gave before any went to threads
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_loops PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_loops PRIVATE PURR_ROW_LOOPS_THREADS=1)
endif()
set_tests_properties(purrc_e2e_row_loops PROPERTIES TIMEOUT 600)
add_test(NAME purrc_row_loops_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_loops/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_loops_codegen.cmake")
# ...and they go at once only where a parallel loop's steps could: errors/'s parallel loops, written as foreach
add_test(NAME purrc_row_loops_differ
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DERRORS=${CMAKE_CURRENT_SOURCE_DIR}/errors"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/row_loops_differ" -P "${CMAKE_CURRENT_SOURCE_DIR}/row_loops_differ.cmake")
set_tests_properties(purrc_row_loops_differ PROPERTIES TIMEOUT 600)
# ...and the ones whose steps change what's around them, in the forms their rows' values are put together by after
purr_e2e_test(row_folds)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_folds PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_folds PRIVATE PURR_ROW_FOLDS_THREADS=1)
endif()
set_tests_properties(purrc_e2e_row_folds PROPERTIES TIMEOUT 600)
add_test(NAME purrc_row_folds_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_folds/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_folds_codegen.cmake")
# ...and the ones whose steps change entities (add, remove, destroy, parent, spawn) or which a `break` can end
purr_e2e_test(row_changes SOURCES e2e/row_changes.purr e2e/row_changes.tprefab)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_changes PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_changes PRIVATE PURR_ROW_CHANGES_THREADS=1)
endif()
set_tests_properties(purrc_e2e_row_changes PROPERTIES TIMEOUT 600)
add_test(NAME purrc_row_changes_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_changes/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_changes_codegen.cmake")
# ...and the ones in functions a system hands its query
purr_e2e_test(row_functions)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_functions PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_functions PRIVATE PURR_ROW_FUNCTIONS_THREADS=1)
endif()
set_tests_properties(purrc_e2e_row_functions PROPERTIES TIMEOUT 600)
add_test(NAME purrc_row_functions_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_functions/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_functions_codegen.cmake")
# ...and where a task hands it the query, in order: the form a task calls asks for no thread
add_test(NAME purrc_row_functions_task_codegen
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/schedule/row_functions_task.purr"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/row_functions_task_codegen" -P "${CMAKE_CURRENT_SOURCE_DIR}/row_functions_task_codegen.cmake")
# A cause (what a spawned entity's key and a sent event's place are worked out from) is made only for code that
# may take one: a row's, a loop's, a system's and a handler's. Every way of taking one beside the same code that
# takes none, held to the hashes the compiler gave when every one was made, and the C to which code has one
purr_e2e_test(row_cause)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_cause PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_cause PRIVATE PURR_ROW_CAUSE_THREADS=1)
endif()
set_tests_properties(purrc_e2e_row_cause PROPERTIES TIMEOUT 600)
add_test(NAME purrc_row_cause_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_row_cause/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/row_cause_codegen.cmake")
purr_e2e_test(ordered_split) # A per-entity system that spawns and sends, its entities' order in runs on threads
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_ordered_split PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_ordered_split PRIVATE PURR_ORDERED_SPLIT_THREADS=1)
endif()
purr_e2e_test(heaps) # Each owner's text and lists in a heap of its own: on threads, as bytes and in a delta, one thread's world
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_heaps PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_heaps PRIVATE PURR_HEAPS_THREADS=1)
endif()
purr_e2e_test(row_heaps) # A per-entity system that changes its rows' text and lists, in runs on threads: one thread's world
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_heaps PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_heaps PRIVATE PURR_ROW_HEAPS_THREADS=1)
endif()
# ...and of the systems whose rows purrc finds out last can go to threads (position of their own entities, a component
# read of entities that aren't theirs): each changes an owner no other system does. Built as a debugger's build too,
# whose systems are worked out a second time
purr_e2e_test(moving_heaps)
purr_add_game(purrc_e2e_moving_heaps_debug SPLIT_PLUMBING SOURCES e2e/moving_heaps.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/moving_heaps_test.c)
target_include_directories(purrc_e2e_moving_heaps_debug PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_moving_heaps_debug COMMAND purrc_e2e_moving_heaps_debug)
foreach(target purrc_e2e_moving_heaps purrc_e2e_moving_heaps_debug)
    purr_test_parallel_work(${target} 1)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_MOVING_HEAPS_THREADS=1)
    endif()
endforeach()
purr_e2e_test(row_grids) # ...and its rows' grids: new chunks, cells set and zeroed, grids replaced and copied, a parallel loop, one thread's world
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_row_grids PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_row_grids PRIVATE PURR_ROW_GRIDS_THREADS=1)
endif()
purr_e2e_test(grid_scatter) # Parallel keyed grid-scatter foreach loops vs serial twins across 1, 2 and many threads
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_grid_scatter PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_grid_scatter PRIVATE PURR_GRID_SCATTER_THREADS=1)
endif()
add_test(NAME purrc_grid_scatter_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGEN_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_grid_scatter/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/grid_scatter_codegen.cmake")
purr_e2e_test(guarded_rows) # ...and one whose guard lets few rows through shares those out, not its entities: every run and task has some, one thread's world
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_guarded_rows PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_guarded_rows PRIVATE PURR_GUARDED_ROWS_THREADS=1)
endif()
# ...and the same game built for a debugger (SPLIT_PLUMBING), where no guard's rows are shared out: one game all the
# same, its hash and its world's bytes tick by tick, so a match is joined across the two builds and a Unity
# editor's C# reads its player's library
purr_add_game(purrc_e2e_guarded_rows_debug SPLIT_PLUMBING SOURCES e2e/guarded_rows.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/guarded_rows_test.c")
target_include_directories(purrc_e2e_guarded_rows_debug PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_guarded_rows_debug PRIVATE PURR_GUARDED_ROWS_DEBUG=1)
add_test(NAME purrc_e2e_guarded_rows_debug COMMAND purrc_e2e_guarded_rows_debug)
string(REPLACE ";" "|" guarded_rows_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_guarded_rows_same
    COMMAND "${CMAKE_COMMAND}" "-DPUT_OFF=$<TARGET_FILE:purrc_e2e_guarded_rows>" "-DIN_ORDER=$<TARGET_FILE:purrc_e2e_guarded_rows_debug>"
        "-DEMULATOR=${guarded_rows_emulator}" -DWORD=guardedrows -DTICKS=1
        "-DDIFFERENCE=a debugger's build is another game than the one shipped"
        "-DMEANS=The game's hash is its header's and a snapshot has the world's struct in it: a member one build's world has and the other's has not (purr_world.purr_live_keys, world_has_live_keys in codegen.c) makes two games of one, and a player's build is refused in Unity."
        -P "${CMAKE_CURRENT_SOURCE_DIR}/world_put_off_same.cmake")
set_tests_properties(purrc_e2e_guarded_rows_debug purrc_guarded_rows_same PROPERTIES TIMEOUT 300)
# ...and as Play in an engine's editor builds it (ENGINE_DEV), which shares them out as the shipped one does
purr_add_game(purrc_e2e_guarded_rows_play ENGINE_DEV SOURCES e2e/guarded_rows.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/guarded_rows_test.c")
target_include_directories(purrc_e2e_guarded_rows_play PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_guarded_rows_play COMMAND purrc_e2e_guarded_rows_play)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_guarded_rows_play PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_guarded_rows_play PRIVATE PURR_GUARDED_ROWS_THREADS=1)
endif()
if(PURR_PLATFORM)
    purr_threads_test(purrc_guarded_rows_same purrc_e2e_guarded_rows purrc_e2e_guarded_rows_debug)
endif()
purr_e2e_test(many_kinds) # ...and over 256 kinds of entity, where the marks and the loop are written once for all of them
# ...and as Play in an engine's editor builds it
purr_add_game(purrc_e2e_many_kinds_play ENGINE_DEV SOURCES e2e/many_kinds.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/many_kinds_test.c")
target_include_directories(purrc_e2e_many_kinds_play PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_many_kinds_play COMMAND purrc_e2e_many_kinds_play)
purr_test_parallel_work(purrc_e2e_many_kinds 1u)
purr_test_parallel_work(purrc_e2e_many_kinds_play 1u)
if(PURR_PLATFORM)
    foreach(target purrc_e2e_many_kinds purrc_e2e_many_kinds_play)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_MANY_KINDS_THREADS=1)
    endforeach()
    purr_threads_test(purrc_e2e_many_kinds purrc_e2e_many_kinds_play)
endif()
add_test(NAME purrc_many_kinds_codegen
    COMMAND "${CMAKE_COMMAND}" "-DRELEASE=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_many_kinds"
        "-DPLAY=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_many_kinds_play"
        "-DPURRC=${PURRC_PATH}"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/many_kinds.purr"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purr/many_kinds_predict"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/many_kinds_codegen.cmake")
# ...and a loop taken from a kind alike is the one that kind's own would be
add_test(NAME purrc_rows_alike
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DPROGRAMS=${CMAKE_CURRENT_SOURCE_DIR}/e2e"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purr/rows_alike"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/rows_alike.cmake")
purr_e2e_test(previous NO_TEST) # `previous` query bindings: the tick's start whatever ran since, on threads one thread's world, no part of the world
# ...and the same game with every loop gone through plainly (NO_LOOP_INDEXES), which prints the same tick by tick.
# Both are run by purrc_previous_same alone, which fails where either fails its own checks
purr_add_game(purrc_e2e_previous_plain NO_LOOP_INDEXES SOURCES e2e/previous.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/previous_test.c")
target_include_directories(purrc_e2e_previous_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_previous_plain PRIVATE PURR_PREVIOUS_PLAIN=1)
foreach(target purrc_e2e_previous purrc_e2e_previous_plain)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_PREVIOUS_THREADS=1)
    endif()
endforeach()
string(REPLACE ";" "|" PURR_PREVIOUS_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_previous_same
    COMMAND "${CMAKE_COMMAND}" "-DINDEXED=$<TARGET_FILE:purrc_e2e_previous>"
        "-DPLAIN=$<TARGET_FILE:purrc_e2e_previous_plain>" "-DEMULATOR=${PURR_PREVIOUS_EMULATOR}"
        -DWORD=previousloops -DLEAST=6 -P "${CMAKE_CURRENT_SOURCE_DIR}/indexed_loops_same.cmake")
set_tests_properties(purrc_previous_same PROPERTIES TIMEOUT 600)
if(PURR_PLATFORM)
    purr_threads_test(purrc_previous_same purrc_e2e_previous purrc_e2e_previous_plain)
endif()
purr_e2e_test(fields) # Systems on different fields of one component or singleton at once: one thread's world, in place and beside a snapshot
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_fields PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_fields PRIVATE PURR_FIELDS_THREADS=1)
endif()
purr_e2e_test(gather) # A per-entity system that only adds to its singletons: its rows on threads, their changes from a log in order
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_gather PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_gather PRIVATE PURR_GATHER_THREADS=1)
endif()
# ...and as Play in an engine's editor builds it (ENGINE_DEV)
purr_add_game(purrc_e2e_gather_play ENGINE_DEV SOURCES e2e/gather.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/gather_test.c")
target_include_directories(purrc_e2e_gather_play PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_gather_play COMMAND purrc_e2e_gather_play)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_gather_play PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_gather_play PRIVATE PURR_GATHER_THREADS=1)
endif()
# A game whose per-entity systems put statements off until their entities are done (e2e/put_off_test.h): built as it
# ships, and with every system's rows in order as a debugger's build has them. Each compares one thread with pools
# tick by tick and counts what was logged, and the two print the same worlds, `word` lines, tick by tick. Both are run by
# purrc_<name>_same alone, which fails where either fails its own checks: tests of their own ran each twice.
function(purr_put_off_test name word)
    purr_e2e_test(${name} NO_TEST)
    purr_add_game(purrc_e2e_${name}_in_order SPLIT_PLUMBING SOURCES e2e/${name}.purr NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}_test.c")
    target_include_directories(purrc_e2e_${name}_in_order PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_e2e_${name}_in_order PRIVATE PURR_PUT_OFF_IN_ORDER=1)
    foreach(target purrc_e2e_${name} purrc_e2e_${name}_in_order)
        target_compile_definitions(${target} PRIVATE purr_gather_push=purr_put_off_push purr_gather_push_to=purr_put_off_push_to
            purr_gather_shared=purr_put_off_shared)
        if(PURR_PLATFORM)
            target_link_libraries(${target} PRIVATE purr_platform)
            target_compile_definitions(${target} PRIVATE PURR_PUT_OFF_THREADS=1)
        endif()
    endforeach()
    string(REPLACE ";" "|" emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
    add_test(NAME purrc_${name}_same
        COMMAND "${CMAKE_COMMAND}" "-DPUT_OFF=$<TARGET_FILE:purrc_e2e_${name}>" "-DIN_ORDER=$<TARGET_FILE:purrc_e2e_${name}_in_order>"
            "-DEMULATOR=${emulator}" -DWORD=${word} -DTICKS=8 -P "${CMAKE_CURRENT_SOURCE_DIR}/world_put_off_same.cmake")
    set_tests_properties(purrc_${name}_same PROPERTIES TIMEOUT 600)
    if(PURR_PLATFORM)
        purr_threads_test(purrc_${name}_same purrc_e2e_${name} purrc_e2e_${name}_in_order)
    endif()
endfunction()
purr_put_off_test(world_put_off putoff) # A per-entity system's writes through its World (Edit, Set): its rows on threads, the writes from a log in order
purr_put_off_test(world_put_off_owner putoffowner) # ...and those that hand the row's own component to code that asks whose it is
purr_put_off_test(world_put_off_calls putoffcalls) # ...and those in functions and methods the system calls, and in the blocks of calls copied into it
purr_put_off_test(world_put_off_reads putoffreads) # ...and the reads through the World that go with them: plain where nothing writes, from the log's run where it does
purr_put_off_test(entity_of_put_off entityofputoff) # ...and those reads and writes through an Entity<T>, whose entity has its T or is none
purr_put_off_test(world_put_off_shares putoffshares) # ...and the log's run shared out among the tick's threads, a chunk of an archetype's rows one thread's
# ...where a log that must stay one thread's has the code it had, and the others' entries say where their targets are
add_test(NAME purrc_world_put_off_shares_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_world_put_off_shares/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/world_put_off_shares_codegen.cmake")
purr_put_off_test(world_put_off_typed putofftyped) # ...and where the references say what an entry's share goes by: an entity read of what no entry writes is no target
add_test(NAME purrc_world_put_off_typed_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_world_put_off_typed/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/world_put_off_typed_codegen.cmake")
purr_put_off_test(typed_reach typedreach) # The schedule narrowed by typed references: the hashes the compiler gave when every such call was any entity's
# An async function takes the World: tasks that reach other entities between their waits, started beside systems on threads;
# packed for a late joiner, undone by a rollback, ended with their entities, their handles naming none once theirs is gone
purr_put_off_test(async_world asyncworld)
# ...and carried over by a hot reload's migration with every kind of them waiting, or dropped, counted and named where
# their function's code is another build's (purr_migrate_world, which the platform layer has)
if(PURR_PLATFORM)
    purr_e2e_test(async_world_reload SOURCES e2e/async_world.purr LAYOUT)
    target_link_libraries(purrc_e2e_async_world_reload PRIVATE purr_platform)
    set_tests_properties(purrc_e2e_async_world_reload PROPERTIES TIMEOUT 300)
    if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
        # ...with every pass after it checked against a look at every row of every task table (PURR_TASKS_CHECK)
        add_test(NAME purrc_e2e_async_world_reload_checked COMMAND purrc_e2e_async_world_reload)
        set_tests_properties(purrc_e2e_async_world_reload_checked PROPERTIES ENVIRONMENT "PURR_TASKS_CHECK=1" TIMEOUT 300)
    endif()
endif()
# ...and which changes to a game's code leave such a task's table its name, so a reload carries the task, and which don't
add_test(NAME purrc_task_world_layout
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/task_world_layout"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/task_world_layout.cmake")
# ...and a task's own query handed to a function that borrows one (a C# coroutine's `FindWithTag`): the rows of the
# tick the task is in, from a function and from an async handler
purr_e2e_test(task_query_helper)
# ...and a call that leaves an async function's queries out: the task finds its rows itself once it has waited, from a
# system, a handler, a function and a task, awaited and by its handle, and the code that starts it has no query
purr_e2e_test(task_query_own)
# ...and a task started with the component an Edit changes, which is the edited entity's: counted and ended with that
# entity's tasks, ended when it is destroyed, and outliving the entity whose code started it
purr_e2e_test(task_for_entity)
# ...carried over by a hot reload's migration as any task is, and dropped, counted and named with its function's
# others where that function's code is another build's
if(PURR_PLATFORM)
    purr_e2e_test(task_for_entity_reload SOURCES e2e/task_for_entity.purr LAYOUT)
    target_link_libraries(purrc_e2e_task_for_entity_reload PRIVATE purr_platform)
endif()
# ...and a task a plain function starts with its component parameter, which is the entity's the component is of at
# each call: the calling code's own, or the one an Edit changes
purr_e2e_test(task_from_function)
# A sort with a comparison in async code: a task's before and after its waits, an awaited function's, an async
# handler's, a local task's and one in an Edit's block, each handed what it reads of the task
purr_e2e_test(task_sort)
# What ending an entity's tasks by their function ends: a function awaited in the ended task's frame with it, a
# task it started and awaits by a handle not, and a task a plain function started, counted from the call
purr_e2e_test(task_stops)
# ...where a function is written a second time only for systems that put its writes off, and never for rows in order
add_test(NAME purrc_world_put_off_calls_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_world_put_off_calls/game.c"
        "-DIN_ORDER=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_world_put_off_calls_in_order"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/world_put_off_calls_codegen.cmake")
# ...and as several files of code (a real ThinLTO link), where a function's second form, the rows that call it and
# the log's run with its statements are in files apart
purr_add_game(purrc_e2e_world_put_off_calls_split SPLIT_CODE SOURCES e2e/world_put_off_calls.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/world_put_off_calls_test.c)
target_include_directories(purrc_e2e_world_put_off_calls_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_world_put_off_calls_split PRIVATE purr_gather_push=purr_put_off_push
    purr_gather_push_to=purr_put_off_push_to purr_gather_shared=purr_put_off_shared)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_world_put_off_calls_split PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_world_put_off_calls_split PRIVATE PURR_PUT_OFF_THREADS=1)
endif()
add_test(NAME purrc_e2e_world_put_off_calls_split COMMAND purrc_e2e_world_put_off_calls_split)
set_tests_properties(purrc_e2e_world_put_off_calls_split PROPERTIES TIMEOUT 300)
purr_e2e_test(world_unused) # Functions that take a World and that nothing calls, in a game where no call passes one: they're written with it
purr_e2e_test(parallel_views) # A frame's parallel loops take the pool's threads, and a row's steps write its local fields
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_parallel_views PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_parallel_views PRIVATE PURR_PARALLEL_VIEWS_THREADS=1)
endif()
if(PURR_PLATFORM) # A class's [View, Native] as C# lowers it: its objects at once, on the pool and on one thread alike
    purr_e2e_test(native_views)
    target_link_libraries(purrc_e2e_native_views PRIVATE purr_platform)
    set_tests_properties(purrc_e2e_native_views PROPERTIES TIMEOUT 300)
endif()
purr_add_game(purrc_e2e_nested_split_debug SPLIT_CODE SPLIT_PLUMBING SOURCES e2e/nested.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/nested_test.c)
set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_nested_split_debug/game.c" APPEND PROPERTY COMPILE_OPTIONS -O0)
target_include_directories(purrc_e2e_nested_split_debug PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_nested_split_debug PRIVATE NESTED_HASH=9570809068599555149ull)
add_test(NAME purrc_e2e_nested_split_debug COMMAND purrc_e2e_nested_split_debug)

purr_e2e_test(crossplatform_text)
purr_e2e_test(devices)
purr_e2e_test(frame_time) # Frame.dt: the frame's length a host gives, read by local code with a match and with none
purr_e2e_test(session_main) # Session.Start() with no scene is Main, and Application.title the title setting
purr_e2e_test(net)
purr_e2e_test(view_time)
purr_e2e_test(several_inputs) # Each sampled, bounded and guessed by its own rules, and sent as one
purr_e2e_test(net_no_input)
purr_e2e_test(net_ended)
purr_e2e_test(match_finish)
if(PURR_PLATFORM)
    target_link_libraries(purrc_e2e_match_finish PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_match_finish PRIVATE PURR_FINISH_THREADS=1)
endif()
purr_test_parallel_work(purrc_e2e_match_finish 1)
purr_e2e_test(match_result)
purr_e2e_test(match_result_fields)
purr_e2e_test(match_result_maybe)
purr_e2e_test(match_result_over)
purr_e2e_test(match_result_hidden)
purr_e2e_test(match_last_tick) # Every player gets it, whatever ends the match, on every kind of server and network
purr_add_game(purrc_e2e_match_last_tick_big SOURCES e2e/match_last_tick.purr NAME game DEFINES CROWD
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/match_last_tick_test.c)
target_include_directories(purrc_e2e_match_last_tick_big PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_match_last_tick_big PRIVATE CROWD)
add_test(NAME purrc_e2e_match_last_tick_big COMMAND purrc_e2e_match_last_tick_big)
foreach(size "" _big) # (A managed server's header alone, as managed_store has it)
    target_include_directories(purrc_e2e_match_last_tick${size} PRIVATE "${PROJECT_SOURCE_DIR}/platform/include")
endforeach()
purr_e2e_test(net_alone_seen) # Played alone, seeing part of the world: the server's ticks, taken rather than run again
purr_e2e_test(net_join_big) # A world that takes longer to send than the ticks kept
purr_e2e_test(guess) # Other players' inputs, guessed: their last ones for a while, then let go, but for [Absolute] fields
purr_e2e_test(leave_input) # A player who leaves with keys held lets go of them, on every machine
purr_add_game(purrc_e2e_leave_input_hidden SOURCES e2e/leave_input.purr NAME game DEFINES HIDDEN
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/leave_input_test.c)
target_include_directories(purrc_e2e_leave_input_hidden PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_leave_input_hidden PRIVATE HIDDEN)
add_test(NAME purrc_e2e_leave_input_hidden COMMAND purrc_e2e_leave_input_hidden)
purr_e2e_test(many_components) # Nearly the most components a game can have, and more singletons than fit in a byte
purr_add_game(purrc_e2e_many_components_hidden SOURCES e2e/many_components.purr NAME game DEFINES HIDDEN # ...each sent its own part
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/many_components_test.c)
target_include_directories(purrc_e2e_many_components_hidden PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_many_components_hidden PRIVATE HIDDEN)
add_test(NAME purrc_e2e_many_components_hidden COMMAND purrc_e2e_many_components_hidden)
# Their C is long, and what they check is the same without -O2
foreach(game many_components many_components_hidden)
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_${game}/game.c" APPEND PROPERTY COMPILE_OPTIONS -O0)
endforeach()
purr_e2e_test(accumulate) # [Accumulate] fields and the devices' movement: one tick's, and none lost to a late input
foreach(variant HIDDEN SANITIZED) # ...in a game that hides state, and one whose Sanitize goes by the movement
    string(TOLOWER "purrc_e2e_accumulate_${variant}" target)
    purr_add_game(${target} SOURCES e2e/accumulate.purr NAME game DEFINES ${variant}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/accumulate_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE ${variant})
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(late_press) # A press whose ticks all came too late is in a later one, once: in a game that hides state too
purr_add_game(purrc_e2e_late_press_hidden SOURCES e2e/late_press.purr NAME game DEFINES HIDDEN
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/late_press_test.c)
target_include_directories(purrc_e2e_late_press_hidden PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_late_press_hidden COMMAND purrc_e2e_late_press_hidden)
purr_e2e_test(sanitize_input) # What Sanitize made of an input, on every machine: in rooms with no server and matches with one
foreach(variant MOVES HIDDEN) # ...where it goes by movement and makes some, and in a game that hides state
    string(TOLOWER "purrc_e2e_sanitize_input_${variant}" target)
    purr_add_game(${target} SOURCES e2e/sanitize_input.purr NAME game DEFINES ${variant}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/sanitize_input_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE ${variant})
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(predict) # Per-tick custom guesses and immediate action resets
purr_e2e_test(predict_near SOURCES e2e/predict_near.purr e2e/predict_near_c.c) # predictionRange: predicted ticks leave out what's far from the player, which ticks once confirmed
purr_add_game(purrc_e2e_predict_near_split SPLIT_CODE SOURCES e2e/predict_near.purr e2e/predict_near_c.c NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_near_test.c)
target_include_directories(purrc_e2e_predict_near_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_near_split COMMAND purrc_e2e_predict_near_split)
foreach(mode range owned shards spawn)
    set(draw purrc_e2e_predict_draw_${mode})
    purr_add_game(${draw} EMBED SOURCES e2e/predict_draw.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_draw_test.c)
    target_include_directories(${draw} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${draw} PRIVATE DRAW_${mode})
    add_test(NAME ${draw} COMMAND ${draw})
endforeach()
foreach(mode IN ITEMS UNDER FLAT FILTERED) # What says what it's part of, with and without a hierarchy, and under a filter
    set(parts purrc_e2e_predict_parts_${mode})
    set(defines ${mode})
    if(mode STREQUAL "FILTERED")
        list(APPEND defines UNDER)
    endif()
    purr_add_game(${parts} SOURCES e2e/predict_parts.purr NAME game DEFINES ${defines}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_parts_test.c)
    target_include_directories(${parts} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${parts} PRIVATE ${defines})
    add_test(NAME ${parts} COMMAND ${parts})
endforeach()
foreach(mode IN ITEMS RANGE OWNED)
    set(plan purrc_e2e_predict_plan_${mode})
    purr_add_game(${plan} SOURCES e2e/predict_plan.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_plan_test.c)
    target_include_directories(${plan} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${plan} COMMAND ${plan})
    set(parity purrc_e2e_predict_row_parity_${mode})
    purr_add_game(${parity} SOURCES e2e/predict_row_parity.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_row_parity_test.c)
    target_include_directories(${parity} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(mode STREQUAL "OWNED")
        target_compile_definitions(${parity} PRIVATE OWNED)
    endif()
    add_test(NAME ${parity} COMMAND ${parity})
    set(hier_parity purrc_e2e_predict_hierarchy_parity_${mode})
    purr_add_game(${hier_parity} SOURCES e2e/predict_hierarchy_parity.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_hierarchy_parity_test.c)
    target_include_directories(${hier_parity} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(mode STREQUAL "OWNED")
        target_compile_definitions(${hier_parity} PRIVATE OWNED)
    endif()
    add_test(NAME ${hier_parity} COMMAND ${hier_parity})
    set(draw_shapes purrc_e2e_predict_draw_shapes_${mode})
    purr_add_game(${draw_shapes} SOURCES e2e/predict_draw_shapes.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_draw_shapes_test.c)
    target_include_directories(${draw_shapes} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(mode STREQUAL "OWNED")
        target_compile_definitions(${draw_shapes} PRIVATE OWNED)
    endif()
    add_test(NAME ${draw_shapes} COMMAND ${draw_shapes})
    # Objects that several things have, in random worlds, as frames and packets show them: by rows alone, by what else
    # asks for a far one's, and as this machine hears that it comes and goes; and with every list an object too, as C# has them
    foreach(asks IN ITEMS rows queries looks stored)
        set(draw_objects purrc_e2e_predict_draw_objects_${mode}_${asks})
        set(defines)
        if(asks STREQUAL "rows")
            set(defines ROWS)
        elseif(asks STREQUAL "looks")
            set(defines LOOKS HEARS)
        endif()
        set(stored)
        if(asks STREQUAL "stored")
            set(stored OBJECTS_STORED)
        endif()
        purr_add_game(${draw_objects} ${stored} EMBED SOURCES e2e/predict_draw_objects.purr NAME game DEFINES ${mode} ${defines}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_draw_objects_test.c)
        target_include_directories(${draw_objects} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${draw_objects} PRIVATE purr_schema_json=drawn_schema_json ${mode} ${defines})
        add_test(NAME ${draw_objects} COMMAND ${draw_objects})
    endforeach()
    # ...and where a system's rows make them in runs on threads: in the ticks with all rows, and not in the predicted ones
    set(draw_runs purrc_e2e_predict_draw_objects_${mode}_runs)
    purr_add_game(${draw_runs} EMBED SOURCES e2e/predict_draw_objects.purr NAME game DEFINES ${mode} RENEWS LOOKS HEARS
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_draw_objects_test.c)
    target_include_directories(${draw_runs} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${draw_runs} PRIVATE purr_schema_json=drawn_schema_json RENEWS LOOKS HEARS)
    purr_test_object_runs(${draw_runs} 4000u)
    if(PURR_PLATFORM)
        target_link_libraries(${draw_runs} PRIVATE purr_platform)
        target_compile_definitions(${draw_runs} PRIVATE PURR_DRAW_THREADS=1)
    endif()
    add_test(NAME ${draw_runs} COMMAND ${draw_runs})
    set(live_parity purrc_e2e_predict_same_live_parity_${mode})
    purr_add_game(${live_parity} SOURCES e2e/predict_same_live_parity.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_same_live_parity_test.c)
    target_include_directories(${live_parity} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${live_parity} PRIVATE PURR_TEST_SAME_LIVE)
    if(mode STREQUAL "OWNED")
        target_compile_definitions(${live_parity} PRIVATE OWNED)
    endif()
    add_test(NAME ${live_parity} COMMAND ${live_parity})
endforeach()
purr_add_game(purrc_e2e_predict_many_kinds_parity SOURCES e2e/predict_many_kinds_parity.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_many_kinds_parity_test.c)
target_include_directories(purrc_e2e_predict_many_kinds_parity PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_many_kinds_parity COMMAND purrc_e2e_predict_many_kinds_parity)
purr_add_game(purrc_e2e_predict_blend_parity SOURCES e2e/predict_blend_parity.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_blend_parity_test.c)
target_include_directories(purrc_e2e_predict_blend_parity PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_blend_parity COMMAND purrc_e2e_predict_blend_parity)
foreach(mode IN ITEMS RANGE MARKER OWNED)
    set(flight purrc_e2e_predict_flight_${mode})
    purr_add_game(${flight} EMBED SOURCES e2e/predict_flight.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_flight_test.c)
    target_include_directories(${flight} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${flight} PRIVATE DRAW_${mode})
    add_test(NAME ${flight} COMMAND ${flight})
endforeach()
purr_e2e_test(predict_menu)
purr_e2e_test(predict_rows)
purr_e2e_test(predict_state)
purr_add_game(purrc_e2e_predict_state_owned SOURCES e2e/predict_state.purr NAME game DEFINES OWNED
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_state_test.c)
target_include_directories(purrc_e2e_predict_state_owned PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_state_owned COMMAND purrc_e2e_predict_state_owned)
foreach(mode IN ITEMS RANGE OWNED) # What's far put something near under another parent
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_parents_${mode_name} SOURCES e2e/predict_parents.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_parents_test.c)
    target_include_directories(purrc_e2e_predict_parents_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_predict_parents_${mode_name} COMMAND purrc_e2e_predict_parents_${mode_name})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # Local code that only hears of confirmed things needs nothing of the predicted frames
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_heard_late_${mode_name} SOURCES e2e/predict_heard_late.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_heard_late_test.c)
    target_include_directories(purrc_e2e_predict_heard_late_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_predict_heard_late_${mode_name} COMMAND purrc_e2e_predict_heard_late_${mode_name})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # What's far is drawn under what the confirmed world has it under
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_drawn_parents_${mode_name} EMBED SOURCES e2e/predict_drawn_parents.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_drawn_parents_test.c)
    target_include_directories(purrc_e2e_predict_drawn_parents_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_predict_drawn_parents_${mode_name} COMMAND purrc_e2e_predict_drawn_parents_${mode_name})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # What's near is drawn with what it's under, and what was under something that ended where it was left
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_drawn_under_${mode_name} EMBED SOURCES e2e/predict_drawn_under.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_drawn_under_test.c)
    target_include_directories(purrc_e2e_predict_drawn_under_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_predict_drawn_under_${mode_name} COMMAND purrc_e2e_predict_drawn_under_${mode_name})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # Who a thing is under and what it has under it are the same in what's drawn, in random trees
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_drawn_links_${mode_name} EMBED SOURCES e2e/predict_drawn_links.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_drawn_links_test.c)
    target_include_directories(purrc_e2e_predict_drawn_links_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(mode STREQUAL "OWNED")
        target_compile_definitions(purrc_e2e_predict_drawn_links_${mode_name} PRIVATE OWNED)
    endif()
    add_test(NAME purrc_e2e_predict_drawn_links_${mode_name} COMMAND purrc_e2e_predict_drawn_links_${mode_name})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # Kept whoever of what's far is put under whom, in a match that reads who is under what, and in one that doesn't
    string(TOLOWER "${mode}" mode_name)
    foreach(walks IN ITEMS "" WALKS)
        set(target purrc_e2e_predict_kept_links_${mode_name})
        if(walks)
            string(APPEND target "_walks")
        endif()
        purr_add_game(${target} SOURCES e2e/predict_kept_links.purr NAME game DEFINES ${mode} ${walks}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_kept_links_test.c)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${target} PRIVATE ${mode} ${walks})
        add_test(NAME ${target} COMMAND ${target})
    endforeach()
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # ...for as long as what is left out stays as it was, and most of them where it never does
    string(TOLOWER "${mode}" mode_name)
    foreach(left IN ITEMS whole crowd)
        set(target purrc_e2e_predict_${left}_${mode_name})
        set(defines ${mode})
        if(left STREQUAL "crowd")
            list(APPEND defines CROWD)
        endif()
        purr_add_game(${target} SOURCES e2e/predict_whole.purr NAME game DEFINES ${defines}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_whole_test.c)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${target} PRIVATE ${defines})
        add_test(NAME ${target} COMMAND ${target})
    endforeach()
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # ...and whatever its tasks do, where the others go on as predicted, one after another
    string(TOLOWER "${mode}" mode_name)
    set(target purrc_e2e_predict_kept_tasks_${mode_name})
    purr_add_game(${target} SOURCES e2e/predict_kept_tasks.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_kept_tasks_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE ${mode})
    add_test(NAME ${target} COMMAND ${target})
endforeach()
foreach(mode IN ITEMS RANGE OWNED) # ...and nothing asks what a hole among the rows held
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_gone_rows_${mode_name} SOURCES e2e/predict_gone_rows.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_gone_rows_test.c)
    target_include_directories(purrc_e2e_predict_gone_rows_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_predict_gone_rows_${mode_name} COMMAND purrc_e2e_predict_gone_rows_${mode_name})
endforeach()
purr_e2e_test(predict_kept) # ...and a confirmed tick that leaves what's near as predicted keeps the predicted ticks after it
purr_e2e_test(predict_kept_objects) # ...and not one that left an object it has otherwise
# ...whichever number it has, in lists, maps, sets and others, near, far and at the edge
foreach(mode IN ITEMS RANGE OWNED)
    string(TOLOWER "${mode}" mode_name)
    purr_add_game(purrc_e2e_predict_objects_${mode_name} SOURCES e2e/predict_objects.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_objects_test.c)
    target_include_directories(purrc_e2e_predict_objects_${mode_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_e2e_predict_objects_${mode_name} PRIVATE ${mode}=1)
    add_test(NAME purrc_e2e_predict_objects_${mode_name} COMMAND purrc_e2e_predict_objects_${mode_name})
endforeach()
# ...and with chunks that a tick leaves alone ([Rests]), of kinds with a position and without: also in a build that runs
# each and ends the program where one that would have been left alone changes
foreach(mode IN ITEMS RANGE OWNED)
    string(TOLOWER "${mode}" mode_name)
    foreach(target IN ITEMS purrc_e2e_predict_rests_${mode_name} purrc_e2e_predict_rests_${mode_name}_checked)
        purr_add_game(${target} SOURCES e2e/predict_rests.purr NAME game DEFINES ${mode}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_rests_test.c)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        add_test(NAME ${target} COMMAND ${target})
    endforeach()
    target_compile_definitions(purrc_e2e_predict_rests_${mode_name}_checked PRIVATE PURR_REST_CHECKS=1)
endforeach()
# ...and shapes that it once wrote wrong C for: what nothing has, what holds others of itself, no position
foreach(mode IN ITEMS RANGE OWNED)
    foreach(shape IN ITEMS PLACED PLACELESS)
        string(TOLOWER "${mode}_${shape}" shape_name)
        purr_add_game(purrc_e2e_predict_shapes_${shape_name} SOURCES e2e/predict_shapes.purr NAME game DEFINES ${mode} ${shape}
            WARNINGS "system 'Haunt' never runs: no entity matches its parameters"
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_shapes_test.c)
        target_include_directories(purrc_e2e_predict_shapes_${shape_name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(purrc_e2e_predict_shapes_${shape_name} PRIVATE ${shape}=1 ${mode}=1)
        add_test(NAME purrc_e2e_predict_shapes_${shape_name} COMMAND purrc_e2e_predict_shapes_${shape_name})
    endforeach()
endforeach()
purr_e2e_test(predict_edge) # ...and what differs only at the edge of the range waits for them to run again for their age
purr_e2e_test(predict_edge_tasks) # ...and what a task there holds, plain or in a list
purr_add_game(purrc_e2e_predict_edge_tasks_lists SOURCES e2e/predict_edge_tasks.purr NAME game DEFINES LISTS
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_edge_tasks_test.c)
target_include_directories(purrc_e2e_predict_edge_tasks_lists PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_edge_tasks_lists COMMAND purrc_e2e_predict_edge_tasks_lists)
purr_e2e_test(predict_anew) # ...which they do a few a frame where that's too much for one
purr_e2e_test(predict_near_work) # ...and predicted ticks touch only near rows and modified lanes, single- and multi-threaded
target_link_libraries(purrc_e2e_predict_near_work PRIVATE purr_platform)
purr_e2e_test(predict_whose) # ...whatever a player with nothing near presses, and the same with Prediction.Owned
purr_add_game(purrc_e2e_predict_whose_owned SOURCES e2e/predict_whose.purr NAME game DEFINES OWNED
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_whose_test.c)
target_include_directories(purrc_e2e_predict_whose_owned PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_predict_whose_owned PRIVATE OWNED)
add_test(NAME purrc_e2e_predict_whose_owned COMMAND purrc_e2e_predict_whose_owned)
# A game's own filters say what a client predicts, in place of everything, the range or Owned (predict_filter), and when an
# answer that changes counts (predict_turns). What's left out stands still, and all of it lasts through a reload, a world
# that is sent again and a player who joins again (predict_lasts)
foreach(filter_game predict_filter predict_turns predict_lasts)
    purr_e2e_test(${filter_game})
    foreach(filter_mode OWNED RANGE LATE) # (LATE: nothing is left out at first)
        if(filter_mode STREQUAL "LATE" AND NOT filter_game STREQUAL "predict_turns")
            continue()
        endif()
        string(TOLOWER "${filter_mode}" filter_name)
        set(target purrc_e2e_${filter_game}_${filter_name})
        purr_add_game(${target} SOURCES e2e/${filter_game}.purr NAME game DEFINES ${filter_mode}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/${filter_game}_test.c)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${target} PRIVATE ${filter_mode})
        add_test(NAME ${target} COMMAND ${target})
    endforeach()
endforeach()
foreach(goes_mode OWNED RANGE FILTERS) # What has no position goes with what it names by [Together], as a joint with its bodies
    string(TOLOWER "purrc_e2e_predict_goes_${goes_mode}" target)
    purr_add_game(${target} SOURCES e2e/predict_goes.purr NAME game DEFINES ${goes_mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_goes_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE ${goes_mode})
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(predict_reads) # ...and what they may read: everything the match has, with lists and objects of their own
foreach(filter_mode PLAIN RANGE OWNED)
    string(TOLOWER "purrc_e2e_predict_makes_${filter_mode}" target)
    purr_add_game(${target} SOURCES e2e/predict_makes.purr NAME game DEFINES ${filter_mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_reads_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${target} COMMAND ${target})
endforeach()
purr_e2e_test(predict_package PACKAGES Wards "${CMAKE_CURRENT_SOURCE_DIR}/e2e/predict_package_wards.purr") # A package's filter
purr_add_game(purrc_e2e_predict_package_delay SOURCES e2e/predict_package.purr NAME game DEFINES DELAY # ...in a game that predicts nothing
    PACKAGES Wards "${CMAKE_CURRENT_SOURCE_DIR}/e2e/predict_package_wards.purr"
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_package_test.c)
target_include_directories(purrc_e2e_predict_package_delay PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_predict_package_delay PRIVATE DELAY=1)
add_test(NAME purrc_e2e_predict_package_delay COMMAND purrc_e2e_predict_package_delay)
purr_e2e_test(predict_owned)
purr_e2e_test(verified_tree) # ...and a struct that holds others of itself
purr_e2e_test(predict_owned_retag)
purr_add_game(purrc_e2e_predict_owned_retag_filters SOURCES e2e/predict_owned_retag.purr NAME game DEFINES FILTERS # ...with a filter in the game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_owned_retag_test.c)
target_include_directories(purrc_e2e_predict_owned_retag_filters PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_owned_retag_filters COMMAND purrc_e2e_predict_owned_retag_filters)
purr_e2e_test(owned_dependencies)
# A dense cyclic producer graph must stay data, rather than thousands of C
# branches that exhaust embedded Clang's stack under release optimization.
set(owned_dense_source "settings { prediction = Prediction.Owned; }\ncomponent Controlled { int value; }\nsingleton Shared { int value; }\nsingleton Unrelated { int calls; }\nscene Main;\nevent(PlayerJoined joined) Join() { Spawn(Controlled { }, Owner { player = joined.player }); }\n")
foreach(index RANGE 1 80)
    string(APPEND owned_dense_source "system Producer${index}(mut Shared value) { value.value++; }\n")
endforeach()
string(APPEND owned_dense_source "system Control(Shared shared, mut Controlled controlled) { controlled.value = shared.value; }\nsystem Waste(mut Unrelated value) { value.calls++; }\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/owned_dense.purr" "${owned_dense_source}")
purr_add_game(purrc_e2e_owned_dense SPLIT_CODE SOURCES "${CMAKE_CURRENT_BINARY_DIR}/owned_dense.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/owned_dense_test.c)
target_include_directories(purrc_e2e_owned_dense PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_owned_dense COMMAND purrc_e2e_owned_dense)
add_test(NAME purrc_owned_dense_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_owned_dense/game_part2.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/owned_dense_codegen.cmake")
purr_add_game(purrc_e2e_owned_dependencies_split SPLIT_CODE SOURCES e2e/owned_dependencies.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/owned_dependencies_test.c)
target_include_directories(purrc_e2e_owned_dependencies_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_owned_dependencies_split COMMAND purrc_e2e_owned_dependencies_split)
purr_add_game(purrc_e2e_predict_owned_split SPLIT_CODE SOURCES e2e/predict_owned.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_owned_test.c)
target_include_directories(purrc_e2e_predict_owned_split PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_predict_owned_split COMMAND purrc_e2e_predict_owned_split)
purr_add_game(purrc_e2e_predict_range_control SOURCES e2e/predict_owned.purr NAME game DEFINES RANGE
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_owned_test.c)
target_include_directories(purrc_e2e_predict_range_control PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_predict_range_control PRIVATE PURR_TEST_RANGE=1)
add_test(NAME purrc_e2e_predict_range_control COMMAND purrc_e2e_predict_range_control)
foreach(mode IN ITEMS ALL RANGE OWNED FILTERS)
    set(target purrc_e2e_predict_ghost_${mode})
    purr_add_game(${target} SOURCES e2e/predict_ghost.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" e2e/predict_ghost_test.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target} PRIVATE GHOST_${mode})
    purr_test_parallel_work(${target} 1u)
    add_test(NAME ${target} COMMAND ${target})
endforeach()
# Whether a predicted tick a client keeps is what running it again would have come to, in random matches (e2e/kept/checker.c
# says what is compared, and its options play one seed or go on for minutes). _finds: that a rule that keeps too much is found
# They read their game's C, which a phone's build leaves on this machine.
set(kept_kinds crowd shots links owners managers sight balls shards looks turns bags naps mints stored hunts carried broods chores pauses ties
    crowd_filters managers_filters sight_filters balls_filters shards_filters bags_filters naps_filters mints_filters carried_filters
    chores_filters pauses_filters ties_filters stored_filters)
if(PURR_ANDROID OR PURR_IOS)
    set(kept_kinds)
endif()
foreach(name IN LISTS kept_kinds)
    string(REPLACE "_filters" "" kind "${name}")
    set(game "${kind}")
    set(defines)
    set(filters)
    if(NOT kind STREQUAL name) # The same game with filters of its own
        set(filters FILTERS)
        list(APPEND defines FILTERS)
    endif()
    if(kind MATCHES "^(looks|turns)$") # The crowd's again, with cameras that move in every input: the match reads none, or how one is turned
        set(game crowd)
        list(APPEND defines LOOKS)
        if(kind STREQUAL "turns")
            list(APPEND defines TURNS)
        endif()
    endif()
    if(kind STREQUAL "naps") # The bags' again, with tasks that have some
        set(game bags)
        list(APPEND defines NAPS)
    endif()
    if(kind STREQUAL "mints") # ...and with things whose rows make theirs in runs on threads, on any number of them
        set(game bags)
        list(APPEND defines MINTS)
    endif()
    if(kind STREQUAL "broods") # What is carried again, of carts that come with all that's on them and end with it
        set(game carried)
        list(APPEND defines BROODS)
    endif()
    if(kind STREQUAL "pauses") # The chores' again, where nothing else goes on most of the time
        set(game chores)
        list(APPEND defines PAUSES)
    endif()
    set(stored)
    if(kind STREQUAL "stored") # ...and with every list and map an object that several things can have, as C#'s are
        set(game bags)
        set(stored OBJECTS_STORED)
    endif()
    if(kind STREQUAL "shards") # The crowd's again, in a world cut in four
        set(game crowd)
        list(APPEND defines SHARDS)
    endif()
    set(package)
    set(bridge)
    if(kind STREQUAL "balls")
        set(package PACKAGES Box3D "${PROJECT_SOURCE_DIR}/packages/box3d/box3d.purr")
        set(bridge "${PROJECT_SOURCE_DIR}/packages/box3d/bridge.c")
    endif()
    set(modes RANGE OWNED)
    if(kind STREQUAL "shards" AND NOT filters)
        list(APPEND modes ALL)
    endif()
    if(kind STREQUAL "hunts" OR filters) # A game's own filters, which need no setting
        list(APPEND modes PLAIN)
    endif()
    foreach(mode IN LISTS modes)
        string(TOLOWER "${mode}" mode_name)
        set(target purrc_kept_ticks_${name}_${mode_name})
        set(kept_c "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}/game.c")
        if(PURR_WEB) # Node gives it the folder it's run in (cmake/run_wasi.mjs)
            set(kept_c "purr/${target}/game.c")
        endif()
        purr_add_game(${target} ${stored} EMBED SOURCES e2e/kept/base.purr e2e/kept/${game}.purr ${bridge} NAME game DEFINES ${mode} ${defines}
            ${package} HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/kept/checker.c")
        if(bridge)
            target_link_libraries(${target} PRIVATE purr_box3d)
        endif()
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/engine/src" "${PROJECT_SOURCE_DIR}/tests")
        if(kind STREQUAL "mints") # (With a range: where there are more than a player has near)
            purr_test_object_runs(${target} $<IF:$<STREQUAL:${mode},OWNED>,1u,6000u>)
        else()
            purr_test_parallel_work(${target} 1u)
        endif()
        target_compile_definitions(${target} PRIVATE purr_schema_json=kept_schema_json "KEPT_GAME=\"${name} ${mode}\""
            "KEPT_C=\"${kept_c}\"" KEPT_KIND_$<UPPER_CASE:${game}>=1 KEPT_SEEDS=$<IF:$<IN_LIST:${kind},balls$<SEMICOLON>links>,3,$<IF:$<STREQUAL:${kind},mints>,4,8>> $<$<STREQUAL:${mode},OWNED>:KEPT_OWNED=1>
            $<$<STREQUAL:${mode},PLAIN>:KEPT_PLAIN=1> $<$<OR:$<STREQUAL:${kind},hunts>,$<STREQUAL:${filters},FILTERS>>:KEPT_FILTERS=1>
            $<$<STREQUAL:${kind},managers>:KEPT_COMMANDS=1>
            $<$<STREQUAL:${kind},shards>:KEPT_SHARDS=1> $<$<IN_LIST:${kind},looks$<SEMICOLON>turns>:KEPT_LOOKS=1>
            $<$<STREQUAL:${kind},turns>:KEPT_TURNS=1> $<$<STREQUAL:${kind},mints>:KEPT_MINTS=1>)
        if(PURR_PLATFORM)
            target_link_libraries(${target} PRIVATE purr_platform)
            target_compile_definitions(${target} PRIVATE KEPT_THREADS=1)
        endif()
        if(kind STREQUAL "mints")
            add_test(NAME ${target} COMMAND ${target} --pools)
            add_test(NAME ${target}_finds COMMAND ${target} --pools --broken)
            continue()
        endif()
        add_test(NAME ${target} COMMAND ${target})
        if(filters)
            if(kind MATCHES "^(crowd|bags|carried)$")
                add_test(NAME ${target}_spread COMMAND ${target} --spread --from 90001)
            endif()
            if(kind STREQUAL "carried" AND mode STREQUAL "PLAIN") # A tick puts something under what's the first to be left out
                add_test(NAME ${target}_moves COMMAND ${target} --from 610027 --seeds 1)
            elseif(kind STREQUAL "carried" AND mode STREQUAL "OWNED") # The player's own goes under what a filter says yes to
                add_test(NAME ${target}_moves COMMAND ${target} --from 500140 --seeds 1)
            endif()
            continue()
        endif()
        if(mode STREQUAL "ALL")
            target_compile_definitions(${target} PRIVATE KEPT_ALL=1)
            continue()
        endif()
        if(kind MATCHES "^(looks|turns)$")
            add_test(NAME ${target}_spread COMMAND ${target} --spread --from 90001)
            if(mode STREQUAL "RANGE") # Kept ticks go on with an old camera. With Prediction.Owned nobody else has anything near here
                add_test(NAME ${target}_finds_given COMMAND ${target} --broken-camera given)
            endif()
            if(kind STREQUAL "turns")
                add_test(NAME ${target}_finds_read COMMAND ${target} --broken-camera read) # ...and with an old turn, which the match reads
            endif()
            continue()
        endif()
        if(kind STREQUAL "shards")
            if(mode STREQUAL "RANGE")
                # A handover during the run must not reclassify the other rows from guessed positions.
                add_test(NAME ${target}_handover COMMAND ${target} --seed 270031 --tell 4)
            endif()
            # With ghost-only frames eligible, ignoring a near change must break this seed.
            add_test(NAME ${target}_finds COMMAND ${target} --broken --seeds 1 --frames 200)
        else()
            add_test(NAME ${target}_finds COMMAND ${target} --broken)
        endif()
        if(kind MATCHES "^(crowd|owners|managers|balls|shards|bags|hunts)$") # Run again for their age a few an update, with seeds where that once went wrong
            add_test(NAME ${target}_spread COMMAND ${target} --spread --from 90001)
            set_tests_properties(${target}_spread PROPERTIES ENVIRONMENT "PURR_TASKS_CHECK=1") # Each run's worlds park the tasks of what is far by themselves
        endif()
        if(kind STREQUAL "hunts") # A yes while ticks still stand by their hash, and something near under what has ended
            add_test(NAME ${target}_turns COMMAND ${target} --from 102 --seeds 6)
        endif()
        foreach(drawn guess late frame) # Drawn from the wrong worlds
            add_test(NAME ${target}_finds_${drawn} COMMAND ${target} --broken-drawn ${drawn})
        endforeach()
        if(mode STREQUAL "RANGE" AND kind MATCHES "^(crowd|links|sight)$") # What waits at the edge of the range, where enough does
            add_test(NAME ${target}_finds_inside COMMAND ${target} --broken-edge inside --seeds 20)
        endif()
        if(mode STREQUAL "RANGE" AND kind MATCHES "^(crowd|links|shards)$") # Farther from its confirmed place than may wait
            add_test(NAME ${target}_finds_astray COMMAND ${target} --broken-edge astray --seeds 40)
        endif()
        if(mode STREQUAL "RANGE" AND kind MATCHES "^(crowd|links)$")
            add_test(NAME ${target}_finds_long COMMAND ${target} --broken-edge long --seeds 20)
        endif()
    endforeach()
endforeach()
foreach(cut IN ITEMS range filters_range filters_owned ties_range ties_owned ties_filters_range ties_filters_owned) # ...and things under others in a world cut in four, where a neighbour's are read from its own memory
    if(NOT kept_kinds)
        break()
    endif()
    set(game carried)
    if(cut MATCHES "^ties_(.*)$") # ...or that name others, which one neighbour or another has
        set(game ties)
        set(cut ${CMAKE_MATCH_1})
    endif()
    set(target purrc_kept_ticks_${game}_shards_${cut})
    string(REGEX MATCH "filters" filters "${cut}")
    string(REGEX MATCH "owned" owned "${cut}")
    set(defines SHARDS)
    if(owned)
        list(APPEND defines OWNED)
    else()
        list(APPEND defines RANGE)
    endif()
    if(filters)
        list(APPEND defines FILTERS)
    endif()
    purr_add_game(${target} EMBED SOURCES e2e/kept/base.purr e2e/kept/${game}.purr NAME game DEFINES ${defines}
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/kept/checker.c")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/engine/src" "${PROJECT_SOURCE_DIR}/tests")
    purr_test_parallel_work(${target} 1u)
    set(kept_c "${CMAKE_CURRENT_BINARY_DIR}/purr/${target}/game.c")
    if(PURR_WEB)
        set(kept_c "purr/${target}/game.c")
    endif()
    target_compile_definitions(${target} PRIVATE purr_schema_json=kept_schema_json "KEPT_GAME=\"${game} ${cut} in shards\"" "KEPT_C=\"${kept_c}\""
        KEPT_KIND_$<UPPER_CASE:${game}>=1 KEPT_SHARDS=1 KEPT_SEEDS=1 $<$<BOOL:${filters}>:KEPT_FILTERS=1> $<$<BOOL:${owned}>:KEPT_OWNED=1>)
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE KEPT_THREADS=1)
    endif()
    add_test(NAME ${target} COMMAND ${target} --seeds 5 --frames 300)
    if(game STREQUAL "ties")
        set(seeds "")
        if(cut STREQUAL "range")
            add_test(NAME ${target}_came COMMAND ${target} --seed 5022 --frames 300) # One comes with what it holds, and before it
            # A tie left out as far goes along to another shard, and is near there as old as it was. And what a server handed
            # over and its client hadn't guessed (40023)
            set(seeds 7080 7086 8377 40023)
        elseif(cut STREQUAL "owned")
            set(seeds 7071 30121) # A server dropped a tick it owed, and what came from a neighbour ran one twice; over and back in predicted ticks
        elseif(cut STREQUAL "filters_owned")
            # Far as it went over; a length to what a neighbour shows (30142); in one shard's client or another's (30163); over
            # and back in predicted ticks (30189); and kept ticks with a neighbour as it was then (40012), or from before the
            # confirmed world had its thing at all (40005)
            set(seeds 30140 30142 30145 30163 30189 40005 40012)
        endif()
        foreach(seed IN LISTS seeds)
            add_test(NAME ${target}_over_${seed} COMMAND ${target} --seed ${seed} --frames 300)
        endforeach()
        add_test(NAME ${target}_finds COMMAND ${target} --broken --seeds $<IF:$<STREQUAL:${cut},owned>,8,1> --frames 200)
        continue()
    endif()
    if(filters)
        # What a filter said of something holds for the run where a neighbour's ticks hand it over: as the first predicted
        # tick runs, where it was gone for some ticks, where the neighbour's client has it otherwise, where that one heard of
        # a yes first, and (7100215) where it stood still in the neighbour's ticks, left out of them
        foreach(seed 970002 970005 970020 7100132 7100215)
            add_test(NAME ${target}_handed_${seed} COMMAND ${target} --seed ${seed} --frames 300)
        endforeach()
    else()
        add_test(NAME ${target}_ring COMMAND ${target} --seed 7106 --frames 220) # A server once went round a ring of its own for good here
    endif()
endforeach()
purr_e2e_test(predict_fields) # Attribute-only input: no custom method or repair path
purr_e2e_test(tracked) # TrackedTransform: in steps, the same everywhere, followed on in a guess
purr_e2e_test(predict_method) # Method-only input: no attribute defaults
purr_e2e_test(seen) # How late other players see what one does: from a key read to another's view
purr_e2e_test(random_net) # Generators through prediction and rollback, and the seed a server picks for its match
purr_e2e_test(blend)
purr_e2e_test(field_snap) # One field that jumped, `since.Snap()`, seen as it is while the rest blends
purr_e2e_test(view_corrections) # Tagged presentation fields: correction accumulation, rotation and private lifetime
purr_e2e_test(late_spawn) # What another player's late input spawns is drawn from where it began
foreach(mode IN ITEMS HIDDEN RANGE) # ...in a match that hides state, and with a prediction range
    string(TOLOWER ${mode} lower)
    purr_add_game(purrc_e2e_late_spawn_${lower} SOURCES e2e/late_spawn.purr NAME game DEFINES ${mode}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/late_spawn_test.c")
    target_include_directories(purrc_e2e_late_spawn_${lower} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_e2e_late_spawn_${lower} PRIVATE ${mode})
    add_test(NAME purrc_e2e_late_spawn_${lower} COMMAND purrc_e2e_late_spawn_${lower})
endforeach()
# ...and the same game's packet for another program (Godot's and Unity's runners), corrected as views are
purr_add_game(purrc_e2e_view_corrections_embed EMBED SOURCES e2e/view_corrections.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/view_corrections_embed_test.c")
target_include_directories(purrc_e2e_view_corrections_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_view_corrections_embed COMMAND purrc_e2e_view_corrections_embed)
# Why this machine left a match, kept by a class of C#'s in [Local] static fields, and in the packet with no match for
# plain C# to read (compiler/csharp/tests/identity-disconnected)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-disconnected/identity-disconnected.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/identity_disconnected/game.purr" COPYONLY)
purr_add_game(purrc_e2e_identity_disconnected EMBED SOURCES "${CMAKE_CURRENT_BINARY_DIR}/identity_disconnected/game.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_disconnected_test.c")
target_include_directories(purrc_e2e_identity_disconnected PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_identity_disconnected COMMAND purrc_e2e_identity_disconnected)
# The player's camera in every input of a game for another program, read back with PlayerCamera.Of
purr_add_game(purrc_e2e_player_camera_embed EMBED SOURCES e2e/player_camera.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_embed_test.c")
target_include_directories(purrc_e2e_player_camera_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_player_camera_embed COMMAND purrc_e2e_player_camera_embed)
# ...and the same game for no other program: its types, and zeros
purr_add_game(purrc_e2e_player_camera_plain SOURCES e2e/player_camera.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_plain_test.c")
target_include_directories(purrc_e2e_player_camera_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_player_camera_plain COMMAND purrc_e2e_player_camera_plain)
# ...and for a host whose world is z up and in centimeters
purr_add_game(purrc_e2e_player_camera_z_up EMBED SOURCES e2e/player_camera.purr e2e/player_camera_z_up.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_z_up_test.c")
target_include_directories(purrc_e2e_player_camera_z_up PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_player_camera_z_up COMMAND purrc_e2e_player_camera_z_up)
# ...and what a match doesn't read of it, given to ticks that ran: where it reads none, and where it reads one part
purr_add_game(purrc_e2e_player_camera_unread EMBED SOURCES e2e/player_camera_unread.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_unread_test.c")
purr_add_game(purrc_e2e_player_camera_unread_turn EMBED SOURCES e2e/player_camera_unread.purr e2e/player_camera_unread_turn.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_unread_test.c")
target_compile_definitions(purrc_e2e_player_camera_unread_turn PRIVATE TURNS)
foreach(game player_camera_unread player_camera_unread_turn)
    target_include_directories(purrc_e2e_${game} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${game} COMMAND purrc_e2e_${game})
endforeach()
# ...and who gets to the code that reads it: by each of the match's ways, the parts it reads (1 the place, 2 the turn, 4 the
# lens), and what only this machine's code gets to
foreach(way viewed:0 named:3 deep:5 generic:3 getter:7 setter:7 handler:7 task:7 queried:7)
    string(REPLACE ":" ";" way ${way})
    list(GET way 0 name)
    list(GET way 1 parts)
    string(TOUPPER ${name} symbol)
    purr_add_game(purrc_e2e_player_camera_reach_${name} EMBED SOURCES e2e/player_camera_reach.purr NAME game DEFINES ${symbol}
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/player_camera_reach_test.c")
    target_compile_definitions(purrc_e2e_player_camera_reach_${name} PRIVATE READS=${parts})
    target_include_directories(purrc_e2e_player_camera_reach_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_player_camera_reach_${name} COMMAND purrc_e2e_player_camera_reach_${name})
endforeach()
# ...and near ticks stand through it too, and are given it, whatever someone far off pressed
purr_add_game(purrc_e2e_predict_camera EMBED SOURCES e2e/predict_camera.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/predict_camera_test.c")
purr_add_game(purrc_e2e_predict_camera_early EMBED SOURCES e2e/predict_camera.purr NAME game DEFINES EARLY
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/predict_camera_test.c")
target_compile_definitions(purrc_e2e_predict_camera_early PRIVATE EARLY)
purr_add_game(purrc_e2e_predict_camera_helped EMBED SOURCES e2e/predict_camera.purr NAME game DEFINES HELPED # The view's own function reads it
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/predict_camera_test.c")
foreach(game predict_camera predict_camera_early predict_camera_helped)
    target_include_directories(purrc_e2e_${game} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_${game} COMMAND purrc_e2e_${game})
endforeach()
purr_e2e_test(big_world)
purr_e2e_test(crlf) # Windows line endings, kept by .gitattributes
purr_e2e_test(directives) # #if and the rest: what other versions of purr read is left out
# #define and #undef, and the build's symbols: --define's, DEBUG, and PACKAGE_<NAME> for each of its packages
purr_e2e_test(defines SOURCES e2e/defines/game.purr PACKAGES Extra e2e/defines/Extra/extra.purr DEFINES FAST WIDE SIDE=50
    BIG=-9223372036854775808 SMALL=255 SCALE=-2.5 FAR=0.1 "TITLE=Two \"words\", a \\ and a tab:\t." EMPTY= SLOW=false ARMY=Huge
    MANY=5000000000 SPOT_X=0.5 RED=0.25)
target_compile_definitions(purrc_e2e_defines PRIVATE DEFINES_DEBUG=$<IF:$<CONFIG:Debug>,1,0>)
purr_e2e_test(multi_file SOURCES e2e/multi_file/a_physics.purr e2e/multi_file/b_main.purr
    e2e/multi_file/c_combat.purr e2e/multi_file/d_items.purr)
purr_e2e_test(namespace_blocks SOURCES e2e/namespace_blocks/a_game.purr e2e/namespace_blocks/b_more.purr
    e2e/namespace_blocks/c_tools.purr) # `namespace Name { ... }`: several in a file, one opened twice, blocks in blocks
purr_e2e_test(namespace_builtin SOURCES e2e/namespace_builtin/a_game.purr
    PACKAGES Ranges e2e/namespace_builtin/Ranges/ranges.purr) # `namespace Math`: the language's names, then its own
# What a game declares itself comes before what a namespace it imports has by that name
purr_e2e_test(using_own SOURCES e2e/using_own/a_lib.purr e2e/using_own/a_other.purr e2e/using_own/b_game.purr
    e2e/using_own/c_inner.purr)
# A package's code means its own names and its imports' (an enum Side(i), another package's Box), whatever
# the game declares globally; the game's code finds a package's function past its own handler of that name
purr_e2e_test(package_own SOURCES e2e/package_own/game.purr
    PACKAGES Shapes e2e/package_own/Shapes/shapes.purr Combat e2e/package_own/Combat/combat.purr)
purr_e2e_test(type_aliases SOURCES e2e/type_aliases/a_aliases.purr e2e/type_aliases/b_game.purr
    e2e/type_aliases/c_consumer.purr e2e/type_aliases/z_types.purr) # Closed aliases retain canonical values and declaration-site name binding
purr_e2e_test(alias_assets SOURCES e2e/alias_assets.purr
    PACKAGES AliasKit e2e/alias_assets/AliasKit/kit.purr) # Mesh assets and checked references through closed aliases
add_test(NAME purrc_alias_canonical_array
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/alias_canonical_array"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/alias_canonical_array.cmake")
purr_e2e_test(extern SOURCES e2e/extern.purr e2e/extern_noise.purr e2e/extern_c.c) # C functions, from the game's C file
purr_e2e_test(extern_system SOURCES e2e/extern_system.purr e2e/extern_system_c.c) # Systems written in C, and their rows
if(PURR_PLATFORM) # ...on the platform layer's threads, where there are some
    target_link_libraries(purrc_e2e_extern_system PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_extern_system PRIVATE PURR_EXTERN_SYSTEM_THREADS=1)
endif()
purr_e2e_test(cpp SOURCES e2e/cpp.purr e2e/cpp_code.cpp) # ...and from its C++ file, with no C++ runtime
purr_e2e_test(fails SOURCES e2e/fails.purr e2e/fails_c.c) # Errors as values, and T?
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # The names `is` gives must be the debugger's typed list wrappers, as other list locals are.
    purr_add_game(purrc_e2e_fails_visualizers VISUALIZERS
        SOURCES e2e/fails.purr e2e/fails_c.c NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/fails_test.c")
    target_compile_options(purrc_e2e_fails_visualizers PRIVATE -g) # VISUALIZERS needs debug info in every preset
    target_include_directories(purrc_e2e_fails_visualizers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME purrc_e2e_fails_visualizers COMMAND purrc_e2e_fails_visualizers)
endif()
purr_e2e_test(constants SOURCES e2e/constants/a_tuning.purr e2e/constants/b_main.purr)
purr_e2e_test(constant_tables) # Array and list constants written out, read by index, count and foreach in match code, views and workers
purr_e2e_test(constant_spawns) # Blocks of spawns whose values are constants: data a loop goes through, and the lines' entities
target_link_libraries(purrc_e2e_constant_spawns PRIVATE purr_platform)
add_test(NAME purrc_constant_spawns_codegen
    COMMAND "${CMAKE_COMMAND}" "-DGAME_C=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_e2e_constant_spawns/game.c"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/constant_spawns_codegen.cmake")
purr_e2e_test(long_constants) # List constants of thousands of numbers, the pack's
purr_e2e_test(settings SOURCES e2e/settings.purr e2e/settings_more.purr) # Several blocks, in two files, are one list
purr_e2e_test(profile SOURCES e2e/profile.purr e2e/profile_combat.purr) # What ticks and frames say to a host's profiler
purr_e2e_test(handover)
purr_e2e_test(upload_lost)
purr_e2e_test(players) # 270 loopback players, including indices beyond a byte
purr_e2e_test(players_ceiling) # Exact shared ceiling, sparse highest-slot connection and recovery
purr_e2e_test(delta)
if(PURR_PLATFORM)
    # grid.Decode: the engine's PNG reader against the tests' writer, and a PNG decoded in the match
    purr_e2e_test(decode)
    target_sources(purrc_e2e_decode PRIVATE "${PROJECT_SOURCE_DIR}/tests/png_write.c")
    target_link_libraries(purrc_e2e_decode PRIVATE purr_platform)
    # await Web.Fetch, against a server on this machine (platform/tests/fetch_routes.mjs): natively through
    # the platform's HTTP client, and in a page through the page's fetch, served by the test's own server
    if(PURR_WEB)
        purr_add_game(purrc_e2e_fetch_web SOURCES e2e/fetch.purr NAME game HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/fetch_web.c")
        target_include_directories(purrc_e2e_fetch_web PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_link_libraries(purrc_e2e_fetch_web PRIVATE purr_platform)
        purr_web_page(purrc_e2e_fetch_web SHELL "${PROJECT_SOURCE_DIR}/platform/web/test_shell.html")
        add_test(NAME purrc_e2e_fetch_web
            COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/cmake/run_web_served_test.mjs" "${PURR_BROWSER}"
                "$<TARGET_FILE_DIR:purrc_e2e_fetch_web>/purrc_e2e_fetch_web.html"
                "${CMAKE_CURRENT_BINARY_DIR}/purrc_e2e_fetch_web-browser"
                --routes "${PROJECT_SOURCE_DIR}/platform/tests/fetch_routes.mjs")
        # The guard around the runner's own 100 seconds and what it asks the page after them (cmake/WebTest.cmake)
        set_tests_properties(purrc_e2e_fetch_web PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 150)
    elseif(NOT PURR_ANDROID AND NOT PURR_IOS AND PURR_NODE)
        purr_add_game(purrc_e2e_fetch SOURCES e2e/fetch.purr NAME game
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/fetch_test.c")
        target_include_directories(purrc_e2e_fetch PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_link_libraries(purrc_e2e_fetch PRIVATE purr_platform)
        add_test(NAME purrc_e2e_fetch
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/fetch.mjs" "$<TARGET_FILE:purrc_e2e_fetch>")
        set_tests_properties(purrc_e2e_fetch PROPERTIES TIMEOUT 120)
    endif()
endif()

# An endless chain of events stops the program, naming the event: here past
# 1000 deep, so it stops quickly.
purr_add_game(purrc_e2e_chain_endless SOURCES e2e/chain_endless.purr NAME game
    HOST "${CMAKE_CURRENT_SOURCE_DIR}/e2e/chain_endless_main.c")
target_compile_definitions(purrc_e2e_chain_endless PRIVATE PURR_MAX_CHAIN=1000u)
# A development build watches loops and calls that may never end, and only those; a release build watches none
add_test(NAME purrc_endless_codegen
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/endless_codegen.purr"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/endless_codegen" -P "${CMAKE_CURRENT_SOURCE_DIR}/endless_codegen.cmake")
add_test(NAME purrc_e2e_chain_endless COMMAND purrc_e2e_chain_endless)
set_tests_properties(purrc_e2e_chain_endless PROPERTIES TIMEOUT 30
    PASS_REGULAR_EXPRESSION "an endless chain of events: P[io]ng is 1000 deep in one tick")

# Safety tests: each safety/<name>.purr is a game of Purr alone that tries to
# make the generated C or the engine do something undefined: an index anywhere,
# a handle to nothing, numbers at their limits, a comparison that lies. No Purr
# code can corrupt memory, so each ends in a defined
# way: it runs to the end having said what its first lines expect, or stops
# with the engine's own message (safety/expect_safety.cmake). They mean the
# most under sanitizers (-DPURR_SANITIZE=ON), where a read or write out of
# bounds or an undefined operation is a report, and a report fails the test;
# without them they still pin what each case gives, the same on every platform.
# safety/host.c runs them as a session would: snapshots that share the world's
# pages, views between ticks, the world as bytes and back; on the platform
# layer's threads where there's one.
file(GLOB PURR_SAFETY_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/safety/*.purr")
string(REPLACE ";" "|" PURR_SAFETY_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
foreach(source IN LISTS PURR_SAFETY_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    set(target purrc_safety_${name})
    purr_add_game(${target} SOURCES safety/${name}.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/safety/host.c")
    if(PURR_PLATFORM)
        target_link_libraries(${target} PRIVATE purr_platform)
        target_compile_definitions(${target} PRIVATE PURR_SAFETY_THREADS=1)
    endif()
    add_test(NAME ${target}
        COMMAND "${CMAKE_COMMAND}"
            "-DRUN=$<TARGET_FILE:${target}>"
            "-DEMULATOR=${PURR_SAFETY_EMULATOR}"
            "-DSOURCE=${source}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/safety/expect_safety.cmake")
    set_tests_properties(${target} PROPERTIES TIMEOUT 300 LABELS safety)
endforeach()

# The error, build error, warning and schedule tests below read what purrc says, and run nothing else. In the web
# preset purrc is the same program built for this machine (cmake/HostPurrc.cmake), so a run there executes nothing as
# WebAssembly: they are native tests, and were about a sixth of the web suite's time (1,977 tests, 1,136 s). One of
# each kind but the build errors stays on the web, where purrc is built without sanitizers: an error of several files,
# a warning and a schedule, as that build of purrc gives them. The build errors' code is compiled by the same clang on
# both.
set(PURR_WEB_ERROR_KEPT duplicate_across_files)
set(PURR_WEB_WARNING_KEPT unused_local)
set(PURR_WEB_SCHEDULE_KEPT world_put_off)

# Error tests: each errors/<name>.purr must fail to compile, and purrc's output
# must contain the text on the file's first line, written as `// expect: <text>`.
# A folder errors/<name>/ is one program of several files.
add_test(NAME purrc_diagnostics_frontend_cli
    COMMAND "${CMAKE_COMMAND}"
        "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/diagnostics_frontend_cli"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics_frontend_cli.cmake")

# ...and of Purr lowered from a Unity project's C#: at the C# line, in C#'s words (csharp_diagnostics.cmake)
if(NOT PURR_WEB)
    add_test(NAME purrc_csharp_diagnostics
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/csharp_diagnostics"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/csharp_diagnostics"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/csharp_diagnostics.cmake")
endif()

# ...and of Purr lowered from GDScript, TypeScript and Godot's C#: in each one's words (host_diagnostics.cmake)
if(NOT PURR_WEB)
    add_test(NAME purrc_host_diagnostics
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/host_diagnostics"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/host_diagnostics"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/host_diagnostics.cmake")
endif()

# The names that aren't free in Purr, in each front end's own language, are purrc's (tools/purr_words.mjs)
if(PURR_NODE AND NOT PURR_WEB)
    add_test(NAME purrc_words COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tools/purr_words.mjs" --purrc "${PURRC_PATH}" --check)
endif()

file(GLOB PURR_ERROR_TESTS CONFIGURE_DEPENDS LIST_DIRECTORIES true "${CMAKE_CURRENT_SOURCE_DIR}/errors/*")
foreach(source IN LISTS PURR_ERROR_TESTS)
    if(NOT IS_DIRECTORY "${source}" AND NOT source MATCHES "\\.purr$")
        continue()
    endif()
    get_filename_component(name "${source}" NAME_WE)
    if(PURR_WEB AND NOT name STREQUAL PURR_WEB_ERROR_KEPT)
        continue()
    endif()
    add_test(NAME purrc_error_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/errors"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_error.cmake")
endforeach()

# ...and code deeper than any stack has room for, which is said where it is
string(REPEAT "if (one > 0) { one++; }\n    else " 1500 deep_chain)
string(REPEAT "!" 2000 deep_nots)
string(REPEAT "one + " 3000 deep_sum)
foreach(deep chain nots sum)
    if(deep STREQUAL "chain")
        set(code "${deep_chain}one--;")
        set(says "this is nested too deep in other code to be built")
    elseif(deep STREQUAL "nots")
        set(code "if (${deep_nots}(one > 0)) one++;")
        set(says "this value has too many parts in one another to be built")
    else()
        set(code "one = ${deep_sum}one;")
        set(says "this value has too many parts in one another to be built")
    endif()
    set(source "${CMAKE_CURRENT_BINARY_DIR}/errors_deep/deep_${deep}.purr")
    file(CONFIGURE OUTPUT "${source}" CONTENT "// expect: ${says}
event(EarlySpawned) Go(with Main)
{
    mut int one = 1;
    ${code}
}
scene Main { }
" @ONLY)
    add_test(NAME purrc_error_deep_${deep}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/errors_deep"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_error.cmake")
endforeach()

# Build code's errors that only running it finds: as the error tests, with the compiler and
# the engine's sources it's built with. Each has a folder of its own, where its program is kept.
file(GLOB PURR_BUILD_ERROR_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/build_errors/*.purr")
foreach(source IN LISTS PURR_BUILD_ERROR_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    if(PURR_WEB)
        continue()
    endif()
    add_test(NAME purrc_build_error_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_errors/${name}"
            "-DBUILD_CC=${PURR_BUILD_CC}"
            "-DBUILD_INCLUDE=${PROJECT_SOURCE_DIR}/engine/include"
            "-DBUILD_ENGINE=${PROJECT_SOURCE_DIR}/engine/src"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_error.cmake")
endforeach()

# Warning tests: each warnings/<name>.purr must compile, with as many warnings
# as its first line says, `// warnings: <count>`, and each text on its
# `// expect: <text>` lines somewhere in what purrc says: warnings and notes.
file(GLOB PURR_WARNING_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/warnings/*.purr")
foreach(source IN LISTS PURR_WARNING_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    if(PURR_WEB AND NOT name STREQUAL PURR_WEB_WARNING_KEPT)
        continue()
    endif()
    add_test(NAME purrc_warning_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/warnings"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_warnings.cmake")
endforeach()

# Scale test: a big game of many namespaces, made up at test time, which purrc
# has to compile within a generous time (see scale/scale.cmake): codegen's
# time must not grow with the game's size squared.
add_test(NAME purrc_scale
    COMMAND "${CMAKE_COMMAND}"
        "-DPURRC=${PURRC_PATH}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/scale"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/scale/scale.cmake")
set_tests_properties(purrc_scale PROPERTIES TIMEOUT 600)

# purr_add_game packs again when a file an asset glob matched is deleted or
# added (asset_deletion.cmake): a project of its own, built with Ninja.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS AND CMAKE_GENERATOR MATCHES "Ninja")
    add_test(NAME purr_add_game_asset_deletion
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DENGINE=${PROJECT_SOURCE_DIR}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/asset_deletion"
            "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}"
            "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/asset_deletion.cmake")
    set_tests_properties(purr_add_game_asset_deletion PROPERTIES TIMEOUT 600)
    # A purrc run that writes the C it wrote before compiles nothing, and the build after it has nothing to do
    # (purrc_restat.cmake): a project of its own, built with Ninja
    add_test(NAME purr_add_game_restat
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DENGINE=${PROJECT_SOURCE_DIR}"
            "-DENGINE_LIB=$<TARGET_FILE:purr>"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_restat"
            "-DCC=${CMAKE_C_COMPILER}"
            "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}"
            "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
            "-DBUILD_TYPE=${CMAKE_BUILD_TYPE}"
            "-DSANITIZE=${PURR_SANITIZE}"
            "-DNODE=${PURR_NODE}"
            "-DRUNTIME_HEADER=${PURR_RUNTIME_IDENTITY_H}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/purrc_restat.cmake")
    set_tests_properties(purr_add_game_restat PROPERTIES TIMEOUT 600)
    # With --paths-from, which a build with a compile cache gives it, two checkouts' builds of one game write the
    # same C (purrc_paths_from.cmake): native alone, as what purrc writes is the same text for the web
    add_test(NAME purrc_paths_from
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DE2E=${CMAKE_CURRENT_SOURCE_DIR}/e2e"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_paths_from" -P "${CMAKE_CURRENT_SOURCE_DIR}/purrc_paths_from.cmake")
    set_tests_properties(purrc_paths_from PROPERTIES TIMEOUT 120)
    # No generated C reads the entity table's slot count but through purr_entity_slots_used, which a row on a thread
    # may read while a system's settling adds entities (slot_count_codegen.cmake): native alone, the same text
    add_test(NAME purrc_slot_count_codegen
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DE2E=${CMAKE_CURRENT_SOURCE_DIR}/e2e"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_slot_count" -P "${CMAKE_CURRENT_SOURCE_DIR}/slot_count_codegen.cmake")
    set_tests_properties(purrc_slot_count_codegen PROPERTIES TIMEOUT 120)
    # The quick form of a system that searches by one bucket is written, and its rows run it (quick_forms_codegen.cmake)
    add_test(NAME purrc_quick_forms_codegen
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DE2E=${CMAKE_CURRENT_SOURCE_DIR}/e2e"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_quick_forms" -P "${CMAKE_CURRENT_SOURCE_DIR}/quick_forms_codegen.cmake")
    set_tests_properties(purrc_quick_forms_codegen PROPERTIES TIMEOUT 120)
    # A system whose sparse filter few entities pass has its short task, which can search (sparse_search_codegen.cmake)
    add_test(NAME purrc_sparse_search_codegen
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DE2E=${CMAKE_CURRENT_SOURCE_DIR}/e2e"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_sparse_search" -P "${CMAKE_CURRENT_SOURCE_DIR}/sparse_search_codegen.cmake")
    set_tests_properties(purrc_sparse_search_codegen PROPERTIES TIMEOUT 120)
    # A system that queues changes goes through its tables, its queue sorted after (rows_queue_codegen.cmake)
    add_test(NAME purrc_rows_queue_codegen
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/purrc_rows_queue"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/rows_queue_codegen.cmake")
    set_tests_properties(purrc_rows_queue_codegen PROPERTIES TIMEOUT 120)
    if(PURR_NODE)
        add_test(NAME purr_add_game_retarget_dependencies
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/retarget_dependencies.mjs"
                "${PURRC_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/retarget-dependencies" "${PROJECT_SOURCE_DIR}"
                "${CMAKE_COMMAND}" "${CMAKE_TOOLCHAIN_FILE}" "${CMAKE_MAKE_PROGRAM}")
        set_tests_properties(purr_add_game_retarget_dependencies PROPERTIES TIMEOUT 120)
    endif()
endif()

# Restrict lane parameters and sparse presence/fallback columns together must
# fit WebAssembly's declaration limit, even for a system of the most parameters.
if(PURR_NODE)
    set(PURR_ROWS_PARAMETER_ARGS "${PURRC_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/rows-parameters" "${PROJECT_SOURCE_DIR}")
    if(PURR_WEB)
        list(APPEND PURR_ROWS_PARAMETER_ARGS "${PURR_CLANG}" "${CMAKE_C_COMPILER_TARGET}" "${CMAKE_SYSROOT}")
    endif()
    add_test(NAME purrc_rows_parameters
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/rows/parameters.mjs" ${PURR_ROWS_PARAMETER_ARGS})
    set_tests_properties(purrc_rows_parameters PROPERTIES TIMEOUT 120)
endif()

# What a function is given, worked out by purrc, against the same game with it written out: the same C and schedule
add_test(NAME purrc_given_same
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/given" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/given_same"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/given_same.cmake")
# ...and with functions that share a name, against the same game with a name of its own for each: the same too
add_test(NAME purrc_given_twin
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/e2e/given_between.purr"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/given_twin" -P "${CMAKE_CURRENT_SOURCE_DIR}/given_twin.cmake")

# A front end's own lines are statements before their line, where that can't be told: the same C and schedule as those
add_test(NAME purrc_lines_first
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/lines_first" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lines_first"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/lines_first_same.cmake")

# Schedule tests: `purrc --schedule` on schedule/<name>.purr must print
# schedule/<name>.txt exactly.
file(GLOB PURR_SCHEDULE_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/schedule/*.purr")
foreach(source IN LISTS PURR_SCHEDULE_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    get_filename_component(dir "${source}" DIRECTORY)
    if(PURR_WEB AND NOT name STREQUAL PURR_WEB_SCHEDULE_KEPT)
        continue()
    endif()
    add_test(NAME purrc_schedule_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DEXPECTED=${dir}/${name}.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_schedule.cmake")
    # ...and a compile that generates C writes the same text beside it (purrc --schedule-to, as purr unity's build
    # has it), with --embed too, and the same C as without
    add_test(NAME purrc_schedule_to_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DEXPECTED=${dir}/${name}.txt"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/schedule_to/${name}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/schedule_to.cmake")
endforeach()

# The schedule against a run's measured times (purrc --schedule --measured): the longest chain of waits.
add_test(NAME purrc_schedule_measured
    COMMAND "${CMAKE_COMMAND}"
        "-DPURRC=${PURRC_PATH}"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/measured/measured.purr"
        "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/measured/measured.txt"
        -DMEASURED=measured.json -DRELATIVE=ON
        -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_schedule.cmake")

add_test(NAME purrc_unity_folder_names
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/unity_folder_names"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/unity_folder_names.cmake")

add_test(NAME purrc_declarations_only
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/declarations_only"
            "-DCC=${PURR_CLANG}" "-DTARGET=${CMAKE_C_COMPILER_TARGET}" "-DSYSROOT=${CMAKE_SYSROOT}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/declarations_only.cmake")
# A server for games another engine runs: one simulation with theirs (embed_players.cmake)
add_test(NAME purrc_embed_players
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/embed_players"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_players.cmake")

# [Embed]: an event of Purr's own tapped for another program where the source asks (embed_taps.cmake)
add_test(NAME purrc_embed_taps
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/embed_taps"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_taps.cmake")
add_test(NAME purrc_prefab_error_once
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/prefab_error_once"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/prefab_error_once.cmake")
add_test(NAME purrc_scene_startup
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/scene_startup"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/scene_startup.cmake")
add_test(NAME purrc_edit_errors_alone
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/edit_errors_alone"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/edit_errors_alone.cmake")

# Outline tests: `purrc --outline` on outline/<name>.purr, run in its folder so the paths it prints are the
# file's name, must print outline/<name>.json exactly.
file(GLOB PURR_OUTLINE_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/outline/*.purr")
foreach(source IN LISTS PURR_OUTLINE_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    get_filename_component(dir "${source}" DIRECTORY)
    add_test(NAME purrc_outline_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DEXPECTED=${dir}/${name}.json"
            "-DOPTION=--outline"
            "-DRELATIVE=ON"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_schedule.cmake")
endforeach()

# What the game's code does with each local field: `purrc --local-uses` on local_uses/<name>.purr must print
# local_uses/<name>.json exactly.
file(GLOB PURR_LOCAL_USES_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/local_uses/*.purr")
foreach(source IN LISTS PURR_LOCAL_USES_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    get_filename_component(dir "${source}" DIRECTORY)
    add_test(NAME purrc_local_uses_${name}
        COMMAND "${CMAKE_COMMAND}"
            "-DPURRC=${PURRC_PATH}"
            "-DSOURCE=${source}"
            "-DEXPECTED=${dir}/${name}.json"
            "-DOPTION=--local-uses"
            "-DRELATIVE=ON"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_schedule.cmake")
endforeach()

# What a shipping game's link keeps exported, where there's a linker for Mach-O (compiler/cli/tests/exports_test.mjs)
if(PURR_NODE)
    get_filename_component(compiler_bin "${PURR_CLANG}" DIRECTORY)
    find_program(PURR_LLVM_READOBJ NAMES llvm-readobj llvm-readobj-23 llvm-readobj-22 llvm-readobj-21
        llvm-readobj-20 llvm-readobj-19 llvm-readobj-18 HINTS "${compiler_bin}")
    find_program(PURR_LD64 NAMES ld64.lld HINTS "${compiler_bin}")
    if(PURR_LLVM_READOBJ AND PURR_LD64)
        add_test(NAME purr_cli_shipping_exports
            COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/cli/tests/exports_test.mjs"
                "${PURR_CLANG}" "${PURR_LLVM_READOBJ}" "${CMAKE_CURRENT_BINARY_DIR}/shipping_exports")
    endif()
endif()

# The mesh files' reader on its own (src/mesh_files.c): the numbers it reads,
# what it refuses, and that a file cut or wrong anywhere is never read past
# its bytes. The language server reads a game's files at every keystroke.
if(TARGET purrc_core)
    add_executable(purrc_recompile_tests recompile_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_recompile_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_recompile_tests PRIVATE RECOMPILE_WORK="${CMAKE_CURRENT_BINARY_DIR}/recompile")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/recompile")
    target_link_libraries(purrc_recompile_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_recompile COMMAND purrc_recompile_tests)
    add_executable(purrc_asset_usage_tests asset_usage_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_asset_usage_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_asset_usage_tests PRIVATE ASSET_USAGE_ROOT="${PROJECT_SOURCE_DIR}"
        ASSET_USAGE_WORK="${CMAKE_CURRENT_BINARY_DIR}/asset_usage")
    target_link_libraries(purrc_asset_usage_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_asset_usage COMMAND purrc_asset_usage_tests)
    add_executable(purrc_host_words_tests host_words_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_host_words_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_host_words_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_host_words COMMAND purrc_host_words_tests)
    add_executable(purrc_lexer_tests lexer_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_lexer_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_lexer_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_lexer COMMAND purrc_lexer_tests)
    # Which components a game has and what they're made of, by its files' words (src/declared.c)
    add_executable(purrc_declared_tests declared_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_declared_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_declared_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_declared COMMAND purrc_declared_tests)
    add_executable(purrc_fbx_files_tests fbx_files_test.c fbx_parity_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_fbx_files_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_fbx_files_tests PRIVATE FBX_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/e2e/fbx"
        FBX_WORK="${CMAKE_CURRENT_BINARY_DIR}/fbx_cache")
    target_link_libraries(purrc_fbx_files_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_fbx_files COMMAND purrc_fbx_files_tests)
    set_tests_properties(purrc_fbx_files PROPERTIES TIMEOUT 180)
    add_executable(purrc_asset_cache_tests asset_cache_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_asset_cache_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_asset_cache_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_asset_cache COMMAND purrc_asset_cache_tests)
    add_executable(purrc_mesh_files_tests mesh_files_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_mesh_files_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purrc_mesh_files_tests PRIVATE purr purrc_core) # The engine for the harness's clock
    add_test(NAME purrc_mesh_files COMMAND purrc_mesh_files_tests)
    # A mesh's levels of detail on their own (src/mesh_lod.c)
    add_executable(purrc_mesh_lod_tests mesh_lod_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_mesh_lod_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_mesh_lod_tests PRIVATE MESH_LOD_WORK="${CMAKE_CURRENT_BINARY_DIR}/mesh_lod")
    target_link_libraries(purrc_mesh_lod_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_mesh_lod COMMAND purrc_mesh_lod_tests)
    add_executable(purrc_model_metadata_tests test_model_metadata.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_model_metadata_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_model_metadata_tests PRIVATE MODEL_METADATA_WORK="${CMAKE_CURRENT_BINARY_DIR}/model_metadata")
    target_link_libraries(purrc_model_metadata_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_model_metadata COMMAND purrc_model_metadata_tests)
    add_executable(purrc_asset_files_tests asset_files_test.c asset_disk_cache_test.c mesh_variants_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_asset_files_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_asset_files_tests PRIVATE ASSET_FILES_WORK="${CMAKE_CURRENT_BINARY_DIR}/asset_files")
    target_link_libraries(purrc_asset_files_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_asset_files COMMAND purrc_asset_files_tests)
    if(PURR_NODE)
        add_test(NAME purrc_asset_disk_cache
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/asset_cache_test.mjs"
                "$<TARGET_FILE:purrc>" "${CMAKE_CURRENT_BINARY_DIR}/asset-cache-processes")
        # The same game in a folder deep enough that what purr keeps for it is past the 259 characters Windows'
        # plain calls take of a path, with nothing of the game's own that long: such a game kept no cache, and
        # said nothing
        set(deep "${CMAKE_CURRENT_BINARY_DIR}/asset-cache-deep")
        string(LENGTH "${deep}" deep_length)
        while(deep_length LESS 196)
            string(APPEND deep "/a-folder-below")
            string(LENGTH "${deep}" deep_length)
        endwhile()
        add_test(NAME purrc_asset_disk_cache_deep
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/asset_cache_test.mjs" "$<TARGET_FILE:purrc>" "${deep}")
    endif()
    add_executable(purrc_pack_fingerprint_tests pack_fingerprint_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_pack_fingerprint_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_pack_fingerprint_tests PRIVATE
        PACK_FINGERPRINT_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/e2e/skinned/model.glb")
    target_link_libraries(purrc_pack_fingerprint_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_pack_fingerprint COMMAND purrc_pack_fingerprint_tests)
    add_executable(purrc_psd_files_tests psd_files_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_psd_files_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_psd_files_tests PRIVATE PSD_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/e2e/assets/psds")
    target_link_libraries(purrc_psd_files_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_psd_files COMMAND purrc_psd_files_tests)
    add_executable(purrc_image_files_tests image_files_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purrc_image_files_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purrc_image_files_tests PRIVATE IMAGE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/e2e/assets/images")
    target_link_libraries(purrc_image_files_tests PRIVATE purr purrc_core)
    add_test(NAME purrc_image_files COMMAND purrc_image_files_tests)
endif()

# Debuggers stopping in Purr code (debugger/): a game built as purr's debug builds are, with its natvis in its
# .pdb, under Windows' own debugger engine on Windows, and LLDB with the game's LLDB views where there's an LLDB.
# The game's code unoptimized whatever the build type, and its generated plumbing optimized, as purr builds a game
# to debug it.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    purr_add_game(purrc_debugger_fixture VISUALIZERS SPLIT_PLUMBING SOURCES debugger/fixture.purr NAME game
        HOST "${CMAKE_CURRENT_SOURCE_DIR}/debugger/fixture_main.c")
    target_compile_options(purrc_debugger_fixture PRIVATE -O0 -g)
    if(WIN32 AND NOT MINGW)
        add_executable(purr_dbgeng_drive debugger/dbgeng_drive.c)
        target_link_libraries(purr_dbgeng_drive PRIVATE purr_flags)
        add_test(NAME purrc_debugger_natvis
            COMMAND "${CMAKE_COMMAND}" "-DDRIVE=$<TARGET_FILE:purr_dbgeng_drive>"
                "-DPROGRAM=$<TARGET_FILE:purrc_debugger_fixture>" "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/debugger/fixture.purr"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/debugger_natvis" -P "${CMAKE_CURRENT_SOURCE_DIR}/debugger/natvis_test.cmake")
    endif()
    # LLDB on Linux, where CI installs it beside clang; elsewhere with -DPURR_LLDB=<lldb>. Windows' LLDB can't
    # read the heaps' thread-locals, which the natvis test covers there.
    if(NOT WIN32 AND NOT APPLE AND NOT DEFINED PURR_LLDB)
        string(REGEX MATCH "^[0-9]+" clang_major "${CMAKE_C_COMPILER_VERSION}")
        find_program(PURR_LLDB NAMES lldb lldb-${clang_major} HINTS "$ENV{LLVM_ROOT}/bin")
    endif()
    if(PURR_LLDB)
        add_test(NAME purrc_debugger_lldb
            COMMAND "${CMAKE_COMMAND}" "-DLLDB=${PURR_LLDB}" "-DPROGRAM=$<TARGET_FILE:purrc_debugger_fixture>"
                "-DVIEWS=${CMAKE_CURRENT_BINARY_DIR}/purr/purrc_debugger_fixture/game_lldb.py"
                "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/debugger/fixture.purr"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/debugger_lldb" -P "${CMAKE_CURRENT_SOURCE_DIR}/debugger/lldb_test.cmake")
    endif()
endif()

purr_e2e_test(storage) # The server's store from match code: saves, loads, deletes and listings, the same on every machine
if(PURR_PLATFORM AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # ...and a desktop's own files, in a folder of the test's, with requests on the provider's own thread. (A page's
    # files have no thread, and are the browser's to keep: none in the page tests' runner)
    target_link_libraries(purrc_e2e_storage PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_storage PRIVATE STORAGE_PLATFORM=1)
endif()
purr_e2e_test(storage_await LAYOUT) # Match tasks that await the store's loads and listings: in the same tick on every machine
if(PURR_PLATFORM)
    # A hot reload's migration carries the waiting tasks over (purr_migrate_world)
    target_link_libraries(purrc_e2e_storage_await PRIVATE purr_platform)
    target_compile_definitions(purrc_e2e_storage_await PRIVATE STORAGE_MIGRATION=1)
endif()
purr_e2e_test(storage_await_shards) # ...and ask again on the shard their entity crosses to while they wait
purr_e2e_test(storage_shards_rerun) # A shard's tick run again keeps only what the run that stands asked of the store
purr_e2e_test(storage_await_hidden) # ...in a game that hides state, where the server's run of a task alone has its answer
purr_e2e_test(managed_store) # A hosted match's store (purr/managed_run.h, built natively) against a fake service
purr_e2e_test(managed_store_shards) # ...and a sharded world's shard: its start, and going on from its journal
# The header alone: none of the platform layer it's beside, as a managed reactor has none
target_include_directories(purrc_e2e_managed_store PRIVATE "${PROJECT_SOURCE_DIR}/platform/include")
target_include_directories(purrc_e2e_managed_store_shards PRIVATE "${PROJECT_SOURCE_DIR}/platform/include")

# Visual scripting. Every .purr file of the repository made a graph and read back: the
# same syntax tree
add_test(NAME purrc_graph_roundtrip
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DROOT=${PROJECT_SOURCE_DIR}"
        "-DLIST=${CMAKE_CURRENT_BINARY_DIR}/graph_roundtrip.txt" -P "${CMAKE_CURRENT_SOURCE_DIR}/graph_roundtrip.cmake")
# A graph's errors name its nodes: inputs with no wire at their nodes, and around them the rest is still checked: a
# call of what nothing declares at the call's node, a wrong type after a hole. A hole itself is said once.
add_test(NAME purrc_graph_errors
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGRAPH=${CMAKE_CURRENT_SOURCE_DIR}/graph/graph_errors.purrgraph"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/graph-errors"
        "-DEXPECT=graph_errors[.]purrgraph:@22: error: node 22's 'target' isn't connected.*:@23: error: node 23's argument 2 isn't connected.*:@26: error: node 26's 'cond' isn't connected.*:@15: error: unknown function 'Bonus'.*:@29: error: can't assign bool to int"
        -DERRORS=5
        -P "${CMAKE_CURRENT_SOURCE_DIR}/graph/graph_errors.cmake")
# A game written as a graph, with what converted files don't have
purr_add_game(purrc_e2e_graph_nodes SOURCES graph/graph_nodes.purrgraph NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/graph/graph_nodes_test.c")
target_include_directories(purrc_e2e_graph_nodes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purrc_e2e_graph_nodes COMMAND purrc_e2e_graph_nodes)
# End-to-end tests built from their .purr files made graphs, beside them in the build tree, and run with the same
# tests: the game a graph is behaves as its Purr does (crossplatform's pinned bits too)
function(purr_e2e_graph_test name)
    set(graph "${CMAKE_CURRENT_BINARY_DIR}/graph/${name}.purrgraph")
    add_custom_command(OUTPUT "${graph}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/graph"
        COMMAND "${PURRC_PATH}" --to-graph "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}.purr" -o "${graph}"
        DEPENDS ${PURRC_DEPENDS} "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}.purr" VERBATIM)
    set(target purrc_e2e_graph_${name})
    purr_add_game(${target} SOURCES "${graph}" NAME game
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}_test.c")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    add_test(NAME ${target} COMMAND ${target})
endfunction()
foreach(name IN ITEMS conditional structs methods overloads operators events commands enums switch_values loops strings
        lists maps generics generic_structs tasks actions sort defaults properties queries
        local_events increments crossplatform random world_functions given given_overloads)
    purr_e2e_graph_test(${name})
endforeach()

# What the C# front end lowers to, run: Unity's messages under their own names (csharp/tests/identity-messages, the
# order of Awake, OnEnable, Start, Update and OnDestroy a developer gets), and Unity's clock (identity-clock: when a
# coroutine goes on after each wait, Invoke, Destroy with a time; identity-coroutines: StartCoroutine, StopCoroutine
# and one coroutine waiting for another, and a shown line where a task passes it), and properties with code (identity-properties: read, set and changed in
# place, an entity's own and another's through a reference), and `null` as C# writes it (identity-nulls: `?.`, `??`
# and `??=` for a reference whose entity is there and gone, and for a value that may be missing), and Unity's math
# (identity-math: a search from infinity, SmoothDamp, the rolls inside a circle and a sphere, a rotation's angles,
# held against what Unity's own editor gave for the same inputs, e2e/identity_math_unity.h), and where those meet a
# read kept for a run of statements and a Transform's place in the world (identity-joins: a read after a property's
# `set`, after `??=` and after a rotation's angles are set, a Transform's angles, a Transform kept through `?.`), and
# a test of a reference with the read it guards made one look (identity-tested: each form with the entity there,
# gone, and for a reference that names nothing), and properties whose `get` is a function handed what it reaches
# (identity-getters: the reference, the Transform, another component, the clock, through a reference, on a row), and
# later calls and coroutines cancelled and stopped by their names (identity-stops), and what each kind of wait takes and
# how far a coroutine stopped by its own code goes on (identity-waits), and LINQ's chains as the loops
# they lower to (identity-chains), and .NET's lists, queues, stacks, sets, dictionaries and text
# (identity-lists), and the small forms a script has (identity-small: a parameter assigned to, a struct's
# constructor, an infinity kept and worked on, a log line with a format; identity-small-unity: a coroutine's
# parameter, the clock's speed, a log line's object), and
# coroutines that reach another entity (identity-coroutine-reach: its field changed after each wait and before the
# first, its method called, a wait made by a test of it, a reference whose entity is destroyed while the coroutine
# waits; each an async function that takes the World), and where the game's data classes,
# statics, registries, tags and Unity's searches meet .NET's collections, constructors, properties, chains and
# loops that wait (identity-meets), coroutines started on another object, by StartCoroutine or by a method that
# starts one, each the other's task (identity-other-coroutines), Unity's messages on classes that derive from one
# another (identity-inherit-messages: each class's own Awake, OnEnable after it, one Start for each entity, its class's
# Update), and another object's coroutines and later calls stopped, and coroutines that wait for another stopped
# (identity-other-stops), and objects turned off and on (identity-active: Update not run while off, `activeSelf`
# through a reference, a field turned off by a value, the searches, a snapshot taken while one is off;
# identity-active-messages: OnDisable and OnEnable as they are turned, an object saved off woken, a coroutine stopped,
# an Invoke kept; identity-active-enabled: a script's `enabled`, its Update left out while it is off and its object's
# other scripts not, OnDisable and OnEnable as it is turned, a script saved off woken and started as it is enabled;
# identity-active-helpers: turned through an extension method, `?.` and methods of the scripts' own;
# identity-active-fields: turned through plain GameObject fields, lists of them and a helper;
# identity-object-uses: such fields set, picked, kept in a local or a struct, found in a loop, asked and moved),
# and LateUpdate after every Update and FixedUpdate of the tick (identity-late: a follower reads this tick's place, a
# clamp holds after the move, each stamped after every Update),
# and a UnityEvent's listeners added by simulated scripts and lambdas subscribed to C# events, each with what it keeps
# (identity-events-unity, identity-events-lambdas), and code kept in fields, an auto-property, a parameter, a local, a
# method's result and a class of the game's data, each which method or lambda it holds, and fields `+=` adds to, each
# a list (identity-code-fields), and what code kept in a field changes of a list it's handed (identity-code-lists),
# and a method of another object that uses that object's own transform and components (identity-reach-others), and
# one that changes another object inside a larger expression, made in C#'s order
# (identity-reach-inline), and such calls under `?.` and `??`, on a query's row, in a coroutine that waits for another's,
# through an interface and in code an event or a field holds (identity-given), and properties that hand on a collection
# of their class, each the field it hands on wherever it is used (identity-collection-properties), and properties with code first named in what an override
# calls, and ones that read a field of the class above, each handed what it reaches as a method is
# (identity-reach-properties), and ones that classes under theirs override, each read of an entity its own class's
# (identity-overridden-properties), and functions handed another object's component, each handed its entity beside it
# for the component's methods: a shown line, a Send and a Destroy on the Bag's object (identity-handed-entity), and a
# struct's method and a static one that ask the object they are handed for its layer and its tag, and set them
# (identity-struct-asks), and
# changes through a reference in a loop, each turn's on the unit that turn names: by the `for`'s own variable, a local
# of its block or a `switch`'s section, a counter its incrementors or its body move on (identity-loop-edits), and
# effect prefabs, each `Instantiate` a shown line heard once as its line runs, handed the place, and no entity made
# (identity-effects), one made by a method `Invoke` runs later (identity-effects-invoked), and LINQ over entities: what
# a Select of FindAll<T>()'s rows names, each once, OfType and Cast over a list of references and one of objects, a
# lambda handed the objects OfType gives, and groups of references (identity-linq-entities), and the match's own time
# scale (identity-time-scale: a pause and a resume by a button's command, the waits that hold through it and those that
# go on, a snapshot taken while paused, a set repaired as Unity repairs its own, the fixed step at half), and a state
# machine of a class a state (data-states: what each Enter, Tick and Exit does, whose alarm plays, and from a copy of
# any tick on). Each game is
# the Purr its test's C# must lower to, so no dotnet is needed, and it runs on every
# platform the suites do.
foreach(name IN ITEMS identity_messages identity_clock identity_coroutines identity_properties identity_nulls identity_math
        identity_joins identity_tested identity_getters identity_stops identity_waits identity_chains identity_linq_entities identity_lists
        identity_small identity_small_unity identity_coroutine_reach identity_found_waits identity_meets
        identity_other_coroutines identity_inherit_messages identity_other_stops identity_active identity_active_messages
        identity_active_enabled identity_active_helpers identity_active_fields identity_object_uses identity_events identity_events_turned identity_events_unity identity_events_lambdas identity_events_inspector identity_code_fields identity_code_lists identity_late identity_reach_others identity_reach_inline identity_given
        identity_collection_properties identity_reach_properties identity_overridden_properties identity_handed_entity identity_handed_itself identity_previous_lists identity_struct_asks identity_loop_edits identity_effects
        identity_effects_invoked identity_time_scale data_states data_states_list)
    string(REPLACE "_" "-" folder "${name}")
    configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/${folder}/${folder}.purr.expected"
        "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/${name}.purr" COPYONLY)
    set(heard)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}_heard.purr") # Local handlers that hear a test's shown lines
        set(heard "e2e/${name}_heard.purr")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/e2e/${name}_baked.purr") # What a Unity project's bake would add
        list(APPEND heard "e2e/${name}_baked.purr")
    endif()
    purr_e2e_test(${name} SOURCES "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/${name}.purr" ${heard})
endforeach()
# The porter's game (csharp/tests/port/game): three MonoBehaviours as a developer wrote them, a walker, a coin that
# adds to another script's score from its Update, and a shop's button, ported by compiler/csharp/Porter and lowered
# (the `port` test pins both), run tick by tick: the walker moves, the coin is taken and the score changed through it,
# and the button's method, made a command, runs when a player sends it.
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/port/game/game.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/port_game.purr" COPYONLY)
purr_e2e_test(port_game SOURCES "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/port_game.purr")
# ...and identity-coroutines from the same C# with every shown line deleted, under the same test: what a coroutine, an
# invoked method and a handler that waits do is what they do with the lines (the made events aside, which it hasn't)
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-coroutines/identity-coroutines.without-shown.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/identity_coroutines_plain.purr" COPYONLY)
purr_add_game(purrc_e2e_identity_coroutines_plain SOURCES "${CMAKE_CURRENT_BINARY_DIR}/csharp_run/identity_coroutines_plain.purr" NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" "${CMAKE_CURRENT_SOURCE_DIR}/e2e/identity_coroutines_test.c")
target_include_directories(purrc_e2e_identity_coroutines_plain PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purrc_e2e_identity_coroutines_plain PRIVATE WITHOUT_SHOWN)
add_test(NAME purrc_e2e_identity_coroutines_plain COMMAND purrc_e2e_identity_coroutines_plain)
# ...and their hashes: the same once the tasks with a shown line in them have ended, and apart while one waits
string(REPLACE ";" "|" PURR_IDENTITY_COROUTINES_EMULATOR "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME purrc_identity_coroutines_same
    COMMAND "${CMAKE_COMMAND}" "-DSHOWN=$<TARGET_FILE:purrc_e2e_identity_coroutines>" "-DPLAIN=$<TARGET_FILE:purrc_e2e_identity_coroutines_plain>"
        "-DEMULATOR=${PURR_IDENTITY_COROUTINES_EMULATOR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/identity_coroutines_same.cmake")

# The C# front end (compiler/csharp): game C# lowered to Purr, which this purrc must then
# compile with no warning, and its errors' and quick fixes' expectations. It needs .NET 8's SDK, which purr's own
# build doesn't: without one there's no such test.
find_program(PURR_DOTNET NAMES dotnet)
# Native alone: the lowering runs in .NET and its Purr is compiled by purrc, which in the web preset is the same program
# built for this machine, so a run there executes nothing as WebAssembly
if(PURR_DOTNET AND NOT PURR_WEB)
    # purr-cs built once (purr_csharp_build), then its tests in parts run at once (purr_csharp_1 to _8): each part
    # every eighth folder of the sorted list (Cli/Program.cs, --shard), the checks before the folders the first's. They
    # ran one after another in one test, 71 s on one core under load. `ctest -R purr_csharp` selects them all, and a
    # part selected alone brings the build with it (its fixture)
    set(PURR_CSHARP_TEST "${CMAKE_COMMAND}" "-DDOTNET=${PURR_DOTNET}" "-DPURRC=${PURRC_PATH}"
        "-DSOURCE=${PROJECT_SOURCE_DIR}/compiler/csharp" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/csharp")
    add_test(NAME purr_csharp_build COMMAND ${PURR_CSHARP_TEST} -DSTEP=build -P "${CMAKE_CURRENT_SOURCE_DIR}/csharp_test.cmake")
    # purr_cli_unity_csharp builds purr-cs too, with the same intermediate files (compiler/csharp/*/obj)
    set_tests_properties(purr_csharp_build PROPERTIES RESOURCE_LOCK purr_csharp_build FIXTURES_SETUP purr_csharp)
    foreach(part RANGE 1 8)
        add_test(NAME purr_csharp_${part}
            COMMAND ${PURR_CSHARP_TEST} -DSTEP=tests -DSHARD=${part}/8 -P "${CMAKE_CURRENT_SOURCE_DIR}/csharp_test.cmake")
        set_tests_properties(purr_csharp_${part} PROPERTIES FIXTURES_REQUIRED purr_csharp)
    endforeach()
    # ...and the C each folder's Purr becomes, which the parts leave at purrc: that it compiles, with no warning
    if(PURR_NODE)
        add_test(NAME purr_csharp_constant_reads # Which of a C# game's tables it only reads (compiler/src/constant_reads.h)
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/constant_reads.mjs" --purrc "${PURRC_PATH}"
                --csharp "${PURR_DOTNET}" "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll")
        set_tests_properties(purr_csharp_constant_reads PROPERTIES FIXTURES_REQUIRED purr_csharp)
        add_test(NAME purr_csharp_shards # A game with `shards` keeps the form it has, by that setting alone
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/csharp_shards.mjs" "${PURR_DOTNET}" "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll"
                "${CMAKE_CURRENT_BINARY_DIR}/csharp_shards")
        set_tests_properties(purr_csharp_shards PROPERTIES FIXTURES_REQUIRED purr_csharp PROCESSORS 4 TIMEOUT 300)
        add_test(NAME purr_csharp_c COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tools/csharp_c.mjs" --purrc "${PURRC_PATH}" --clang "${PURR_CLANG}")
        set_tests_properties(purr_csharp_c PROPERTIES PROCESSORS 8 TIMEOUT 600)
        # A line the lowering loses is said at its place: with a lowering that is broken on purpose, which is built once, and the
        # ways it's broken in parts run at once
        set(PURR_CSHARP_LOST "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/csharp/lost_lines/run.mjs" --dotnet "${PURR_DOTNET}"
            --work "${CMAKE_CURRENT_BINARY_DIR}/csharp_lost_lines")
        add_test(NAME purr_csharp_lost_lines_build COMMAND ${PURR_CSHARP_LOST} --build "${CMAKE_CURRENT_BINARY_DIR}/csharp")
        set_tests_properties(purr_csharp_lost_lines_build PROPERTIES FIXTURES_REQUIRED purr_csharp FIXTURES_SETUP purr_csharp_lost_lines TIMEOUT 300)
        foreach(part RANGE 1 3)
            add_test(NAME purr_csharp_lost_lines_${part} COMMAND ${PURR_CSHARP_LOST} --purrc "${PURRC_PATH}" --shard ${part}/3)
            set_tests_properties(purr_csharp_lost_lines_${part} PROPERTIES FIXTURES_REQUIRED purr_csharp_lost_lines TIMEOUT 300)
        endforeach()
    endif()
    # The game's check of who joins, and the program that runs it beside a dedicated server.
    # It builds the API's projects, as purr_csharp_build does
    if(PURR_NODE)
        add_test(NAME purr_csharp_authenticator COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/compiler/csharp/Authenticator/test.mjs")
        set_tests_properties(purr_csharp_authenticator PROPERTIES RESOURCE_LOCK purr_csharp_build TIMEOUT 300)
    endif()
    # Godot 4 .NET (C#) lowering tests, DemoCSharp compile check, and shared docs examples
    add_test(NAME purr_godot_csharp_lower
        COMMAND "${PURR_DOTNET}" "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll"
            --godot-tests "${PROJECT_SOURCE_DIR}/compiler/csharp/tests-godot" --purrc "${PURRC_PATH}")
    set_tests_properties(purr_godot_csharp_lower PROPERTIES FIXTURES_REQUIRED purr_csharp LABELS "godot;godot-csharp;csharp")
    add_test(NAME purr_godot_csharp_demo
        COMMAND "${PURR_DOTNET}" "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll"
            --host godot "${PROJECT_SOURCE_DIR}/godot/DemoCSharp" --packages "${PROJECT_SOURCE_DIR}/packages" --purrc "${PURRC_PATH}")
    set_tests_properties(purr_godot_csharp_demo PROPERTIES FIXTURES_REQUIRED purr_csharp LABELS "godot;godot-csharp;csharp")
    # The developer pages' C# examples (docs/README.md), each page's lowered and compiled with this purrc, no problem
    if(PURR_NODE)
        add_test(NAME purr_docs_unity COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tools/docs.mjs" --check-unity
            --purr-cs "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll" --purrc "${PURRC_PATH}" --dotnet "${PURR_DOTNET}")
        set_tests_properties(purr_docs_unity PROPERTIES FIXTURES_REQUIRED purr_csharp LABELS "docs;unity")
        add_test(NAME purr_docs_godot_csharp COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/tools/docs.mjs" --check-godot-csharp
            --purr-cs "${CMAKE_CURRENT_BINARY_DIR}/csharp/purr-cs.dll" --purrc "${PURRC_PATH}" --dotnet "${PURR_DOTNET}")
        set_tests_properties(purr_docs_godot_csharp PROPERTIES FIXTURES_REQUIRED purr_csharp LABELS "docs;godot-csharp")
    endif()
endif()

# The games here whose C takes the sanitize preset's compiler half a minute or more (cmake/Purr.cmake)
purr_long_test_games(
    UNOPTIMIZED
        purrc_e2e_godot_character3d purrc_e2e_identity_agent_run purrc_e2e_identity_obstacle_run
        purrc_e2e_identity_wheels_run purrc_e2e_math purrc_e2e_players_ceiling purrc_e2e_prefabs
        purrc_e2e_repeated_reads_random purrc_e2e_repeated_reads_random_plain purrc_e2e_row_get
        purrc_e2e_row_get_debug purrc_e2e_view_lookup_size purrc_e2e_visibility_inputs_hides
        purrc_e2e_visibility_inputs_shuts purrc_e2e_visibility_inputs_watched
    NO_POINTER_OVERFLOW
        purrc_e2e_indexed_loops purrc_e2e_row_changes)

# Every test here whose program links the platform layer runs on its pool: the label `threads` (cmake/ThreadTests.cmake)
purr_threads_tests_linking_platform()

