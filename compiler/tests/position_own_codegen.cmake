# The C of a game whose systems and handlers ask their World what is above the entity they run for
# (e2e/position_own.purr). Where nothing can put that entity under a Transform, world.ParentToWorld(this) is the
# identity, written as the constant: no walk up, no lookup, and what is multiplied by it is multiplied all the same
# (a zero's sign is the product's). Where something can, the code asks: a system's row once, by the row's walk
# (purr_row_above and Transform's rowPosition accessors, with the row's purr_above_row), a handler each time. The same
# game with its walkers given a parent (TOWED) asks for them too. And TYPED_C, the C of e2e/position_typed.purr: the
# place of another entity is one walk and a column, and a row that writes a Transform through its World walks each
# time it asks. And KEPT_C, the C of e2e/position_kept.purr: a system's rows of an archetype that is never under a
# Transform call its root form, the others are handed what their run keeps, and the setter asks the row for the
# inverse.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated position_own C file")
endif()
if(NOT DEFINED PURRC OR NOT DEFINED SOURCE OR NOT DEFINED PREFABS OR NOT DEFINED OUT)
    message(FATAL_ERROR "PURRC, SOURCE, PREFABS and OUT are required")
endif()
file(READ "${GAME_C}" generated)
include("${CMAKE_CURRENT_LIST_DIR}/calls_as_written.cmake")
calls_as_written(generated)
foreach(required IN ITEMS
    # The walkers' system: the line, a turn about the world's axes and a point through the matrix, with no lookup
    "purr_property_Transform_set_rootPosition(&((*transform)), PURR_IN_MATCH, purr_add_f3(transform->localPosition, purr_mul_f3(purr_forward_q(purr_mul_q(purr_function_RotationOf(purr_identity_f4x4()), transform->localRotation)), purr_f3_splat((y * time->dt)))));"
    "transform->localRotation = purr_function_Turned(purr_identity_f4x4(), transform->localRotation, purr_euler_q((purr_float3){0.0f, 0.2f, 0.0f}));"
    "walker->at = purr_transform_f4x4(purr_identity_f4x4(), transform->localPosition);"
    # ...and their handler
    "walker->heard = purr_add_f3(purr_transform_f4x4(purr_identity_f4x4(), transform->localPosition), ping->push);"
    # The gunners', under hulls, ask. Their system's row walks up once, for the line's three asks and the read after
    "purr_above_here.known = false;"
    "purr_property_Transform_set_rowPosition(purr_w, &((*transform)), PURR_IN_MATCH, purr_this, purr_above, purr_add_f3(purr_property_Transform_get_rowPosition(purr_w, (*transform), purr_this, purr_above), purr_mul_f3(purr_forward_q(purr_mul_q(purr_function_RotationOf(purr_row_above(purr_above, purr_w, purr_this)), transform->localRotation)),"
    "gunner->at = purr_property_Transform_get_rowPosition(purr_w, (*transform), purr_this, purr_above);"
    # ...by what its rows' run keeps: the links found once, and a hull's matrix for the gunners under it
    "purr_above_here.run = purr_run;"
    "const purr_entity parent = run ? purr_map0_cget(&run->nodes, w->purr_hierarchy.nodes, e).parent : purr_hierarchy_get(w, e).parent;"
    # ...and a row under nothing sets its localPosition before any matrix is made; one under a parent has the
    # matrix's inverse from its walk
    "if (!purr_row_chain(purr_above, purr_w, purr_this)) {"
    "if (purr_row_flat(purr_above, purr_w, purr_this)) {"
    "const purr_float3 candidate = purr_transform_f4x4(purr_row_inverse(purr_above, purr_w, purr_this), value);"
    # A truck is never under anything and a cab is under a truck: one system, a form of its code for each
    "// system Roll, for the rows whose entities are never under a Transform: position of their own is their localPosition"
    "purr_rooted_Roll(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, &purr_w->Time, purr_scn[purr_i], NULL);"
    "purr_system_Roll(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, &purr_w->Time, purr_scn[purr_i], &purr_run_here);"
    "mover->at = transform->localPosition;"
    "transform->localRotation = purr_mul_q(purr_inverse_q(purr_function_RotationOf(purr_row_above(purr_above, purr_w, purr_this))), facing);"
    # ...and their handler asks as before
    "gunner->heard = purr_add_f3(purr_transform_f4x4(purr_parent_to_world(purr_w, purr_this), transform->localPosition), ping->push);"
    # ...and so do the links', one under another, and the riders', under piers
    "link->at = purr_transform_f4x4(purr_row_above(purr_above, purr_w, purr_this), transform->localPosition);"
    "const purr_float4x4 ownParents = purr_row_above(purr_above, purr_w, purr_this);"
    # The link up is read once for the row's two asks
    "const purr_entity purr_same1 = purr_parent_of(purr_w, purr_this);"
    "tag->up = purr_same1;"
    # The build's worlds are held to which entities can be under which: whole, and a delta by what it changed
    "ok = ok && purr_parents_fit(w, true);"
    "ok = ok && purr_parents_fit_from(w, base);")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_own is missing: ${required}")
    endif()
endforeach()
# No system's row asks the old way
foreach(absent IN ITEMS "purr_function_RotationOf(purr_parent_to_world(purr_w, purr_this))"
        "link->at = purr_transform_f4x4(purr_parent_to_world(purr_w, purr_this)"
        "gunner->at = purr_property_Transform_get_position(")
    string(FIND "${generated}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_own has a row that walks up for each ask: ${absent}")
    endif()
endforeach()
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${PURRC}" "${SOURCE}" "${PREFABS}" -o "${OUT}" --name game --define TOWED
    RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "position_own with TOWED failed: ${diagnostics}")
endif()
file(READ "${OUT}/game.c" towed)
calls_as_written(towed)
# (The trucks' rows still have it, in their system's root form: the walkers' line is told from theirs by its speed)
foreach(absent IN ITEMS "purr_function_RotationOf(purr_identity_f4x4()), transform->localRotation)), purr_f3_splat((y * time->dt)))));"
        "purr_function_Turned(purr_identity_f4x4()" "purr_transform_f4x4(purr_identity_f4x4(), transform->localPosition)" "purr_rooted_Walk(")
    string(FIND "${towed}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_own with its walkers under hulls has what only an entity under nothing has: ${absent}")
    endif()
endforeach()
foreach(required IN ITEMS
    "walker->at = purr_transform_f4x4(purr_row_above(purr_above, purr_w, purr_this), transform->localPosition);"
    "walker->heard = purr_add_f3(purr_transform_f4x4(purr_parent_to_world(purr_w, purr_this), transform->localPosition), ping->push);")
    string(FIND "${towed}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_own with TOWED is missing: ${required}")
    endif()
endforeach()
if(DEFINED TYPED_C)
    if(NOT EXISTS "${TYPED_C}")
        message(FATAL_ERROR "TYPED_C must name the generated position_typed C file")
    endif()
    file(READ "${TYPED_C}" typed)
    calls_as_written(typed)
    foreach(required IN ITEMS
        # Where another entity is: the matrix once, and its column
        "tower->at = purr_column_xyz(purr_local_to_world(purr_w, purr_through_Enemy(purr_w, tower->target)).c3);"
        "tower->above = purr_column_xyz(purr_parent_to_world(purr_w, purr_through_Enemy(purr_w, tower->target)).c3);"
        "hunter->saw = purr_column_xyz(purr_local_to_world(purr_w, purr_through_Enemy(purr_w, hunter->target)).c3);"
        # A hunter's own position is by its row's walk, beside the place of its target
        "hunter->at = purr_property_Transform_get_rowPosition(purr_w, (*transform), purr_this, purr_above);"
        # A leaf moves the branch above it through its World between two asks: each walks up
        "leaf->before = purr_property_Transform_get_position(purr_w, purr_bindings, (*transform), purr_this);"
        "leaf->after = purr_property_Transform_get_position(purr_w, purr_bindings, (*transform), purr_this);"
        "purr_property_Transform_set_position(purr_w, purr_bindings, &((*transform)), PURR_IN_MATCH, purr_this, purr_add_f3(leaf->after, (purr_float3){0.0f, 0.25f, 0.0f}));")
        string(FIND "${typed}" "${required}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR "position_typed is missing: ${required}")
        endif()
    endforeach()
endif()
# Stack has both loose crates and crates under carts. One layout table must
# feed both row loops, for the split task and the entity-ordered PLAIN build.
function(shared_stack source)
    foreach(required IN ITEMS
        "purr_sys_arch_Stack purr_arches_Stack[]"
        "if (purr_sa->rooted) {")
        string(FIND "${${source}}" "${required}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR "${source}: Stack should share chunk setup across Transform walks (missing ${required})")
        endif()
    endforeach()
endfunction()

if(DEFINED KEPT_C)
    if(NOT EXISTS "${KEPT_C}")
        message(FATAL_ERROR "KEPT_C must name the generated position_kept C file")
    endif()
    file(READ "${KEPT_C}" kept)
    calls_as_written(kept)
    shared_stack(kept)
    foreach(required IN ITEMS
        # The loose crates' rows: the line with no ask, called by their rows alone
        "crate->at = transform->localPosition;"
        "purr_rooted_Stack(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, purr_scn[purr_i], NULL);"
        # The crates under carts: by their row's walk, which their rows' run keeps from one to the next
        "purr_system_Stack(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, purr_scn[purr_i], &purr_run_here);"
        "purr_above_run_start(&purr_run_here, true);"
        # The nodes, one above another in one table: each walks up for itself
        "purr_system_Sway(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, purr_scn[purr_i], &purr_run_here);"
        "purr_above_run_start(&purr_run_here, false);"
        # What the loose crates' rows go by, that nothing puts one under a Transform, a world taken from bytes is held to
        "    ok = ok && purr_parents_fit(w, true);")
        string(FIND "${kept}" "${required}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR "position_kept is missing: ${required}")
        endif()
    endforeach()
    # ...and the build says so where its layout is, as one with a settled system does: a build that takes something
    # else of parents is another layout
    string(REGEX REPLACE "game[.]c$" "game.h" kept_header "${KEPT_C}")
    file(READ "${kept_header}" kept_h)
    string(FIND "${kept_h}" "// Transform.position is compiled as localPosition for entities nothing puts under a Transform. The" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "position_kept's header doesn't say that position is localPosition for the entities nothing puts under a Transform")
    endif()
    # Sway's nodes can all be under one another: it has no root form
    string(FIND "${kept}" "purr_rooted_Sway(" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_kept has a root form of a system all of whose entities can be under a Transform")
    endif()
endif()
# ...and with a crate's cart given by a plain Entity, which can name any entity: a crate can be above a crate as far
# as the compiler knows, so no run keeps, and the loose crates' rows are still their root form's
if(DEFINED KEPT_SOURCE)
    file(MAKE_DIRECTORY "${OUT}/kept_plain")
    execute_process(COMMAND "${PURRC}" "${KEPT_SOURCE}" -o "${OUT}/kept_plain" --name game --define PLAIN
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "position_kept with PLAIN failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/kept_plain/game.c" plain)
    calls_as_written(plain)
    shared_stack(plain)
    foreach(required IN ITEMS
        "purr_slot_Stack[purr_loc.archetype]"
        "purr_rooted_Stack(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, purr_scn[purr_i], NULL);"
        "purr_system_Stack(purr_w, purr_ent[purr_i], &purr_v0, &purr_v1, purr_scn[purr_i], &purr_run_here);"
        "purr_above_run_start(&purr_run_here, false);"
        "    ok = ok && purr_parents_fit(w, true);"
        "    ok = ok && purr_parents_fit_from(w, base);")
        string(FIND "${plain}" "${required}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR "position_kept with PLAIN is missing: ${required}")
        endif()
    endforeach()
    string(FIND "${plain}" "purr_above_run_start(&purr_run_here, true);" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "position_kept with PLAIN keeps what is above a parent where what can be above it isn't known")
    endif()
endif()
