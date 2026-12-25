# What a reach of an entity's place in the world keeps of the Transforms GameObjects offer, for games lowered from
# C# simulated identities (FIXTURES is compiler/csharp/tests; each folder's <name>.purr.expected is the Purr its C#
# lowers to and <name>.identities.expected names its classes), with a prefab for each identity as `purr unity`
# writes a GameObject: its Transform is the GameObject's own, `offered`.
#
#   identity-places-own  the code's own (`transform.forward`, `transform.rotation`, `TransformPoint`, `lossyScale`),
#                        in the method that runs each tick and in methods it calls: the entity's own Transform and
#                        no other. A class whose code never names `transform` has none, and neither has one that
#                        asks what is above it (`transform.parent`, `transform.root`, `IsChildOf`).
#   identity-places-any  another entity's (`target.transform.position`): the Transforms of the entities that can have
#                        the reference's class and no other's, as the reference says its class (`Entity<Mark>`).
#                        (Every one, while a reference was a plain Entity that could name any entity.)
#   identity-hierarchy   what is above an entity, read or given as a parent (`transform.parent.position`,
#                        `transform.SetParent(target.transform.parent)`): every one, as what is above can be any entity.
#
# cmake -DPURRC=<purrc> -DFIXTURES=<compiler/csharp/tests> -DOUT=<a folder> -P transform_kept_places.cmake

function(kept_schedule fixture)
    file(READ "${FIXTURES}/${fixture}/${fixture}.identities.expected" facts)
    string(JSON count LENGTH "${facts}" identities)
    math(EXPR last "${count} - 1")
    set(prefabs "// As `purr unity` writes them: one GameObject for each identity, its Transform its own\n")
    set(spawns "event(EarlySpawned) TransformKeptSpawns(with Main)\n{\n")
    set(names "")
    foreach(i RANGE ${last})
        string(JSON name GET "${facts}" identities ${i} name)
        string(JSON transform GET "${facts}" identities ${i} transform)
        string(APPEND prefabs "prefab ${name}Object\n{\n    offered Transform { localPosition = float3(${i}, 0, 0) };\n    ${name};\n}\n")
        string(APPEND spawns "    Spawn(${name}Object);\n")
        list(APPEND names "${name}")
        set(${name}_transform "${transform}" PARENT_SCOPE)
    endforeach()
    string(APPEND spawns "}\n")
    file(REMOVE_RECURSE "${OUT}/${fixture}")
    file(MAKE_DIRECTORY "${OUT}/${fixture}")
    configure_file("${FIXTURES}/${fixture}/${fixture}.purr.expected" "${OUT}/${fixture}/game.purr" COPYONLY)
    file(WRITE "${OUT}/${fixture}/objects.tprefab" "${prefabs}")
    file(WRITE "${OUT}/${fixture}/spawns.purr" "${spawns}")
    execute_process(COMMAND "${PURRC}" game.purr spawns.purr objects.tprefab --schedule
        WORKING_DIRECTORY "${OUT}/${fixture}" RESULT_VARIABLE result OUTPUT_VARIABLE schedule ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${fixture} failed: ${diagnostics}")
    endif()
    string(REPLACE "\r" "" schedule "${schedule}")
    set(schedule "${schedule}" PARENT_SCOPE)
    set(names "${names}" PARENT_SCOPE)
    set(count "${count}" PARENT_SCOPE)
endfunction()

# Its own: the entity's and no other
kept_schedule(identity-places-own)
set(kept 0)
foreach(name IN LISTS names)
    if(${name}_transform)
        if(NOT schedule MATCHES "Spawn\\(${name}Object\\) \\(spawns\\.purr:[0-9]+\\): 1 of 1 kept\n +${name}Object: system ${name}_[A-Za-z0-9_]+ takes Transform\n")
            message(FATAL_ERROR "identity-places-own: ${name} reads its own place, and its entity's Transform isn't kept by a system of its own:\n${schedule}")
        endif()
        math(EXPR kept "${kept} + 1")
    elseif(NOT schedule MATCHES "Spawn\\(${name}Object\\) \\(spawns\\.purr:[0-9]+\\): none of 1 kept\n")
        message(FATAL_ERROR "identity-places-own: ${name}'s code never names 'transform', and its entity keeps one: a read of an entity's own place in the world reaches other entities' Transforms\n${schedule}")
    endif()
endforeach()
if(NOT kept EQUAL 2 OR NOT count EQUAL 4)
    message(FATAL_ERROR "identity-places-own: ${kept} of its ${count} identities name 'transform'; the game has two that do and two that don't")
endif()
if(NOT schedule MATCHES "\nTransforms that prefabs offer \\([^\n]*\\): 2 of 4 kept\\.")
    message(FATAL_ERROR "identity-places-own: two of its four identities read their own place, and the schedule counts otherwise:\n${schedule}")
endif()

# Another entity's: the Transform of what the reference can name, a Mark, and no other
kept_schedule(identity-places-any)
if(Still_transform OR Mark_transform)
    message(FATAL_ERROR "identity-places-any: Still and Mark never name 'transform', and the facts say one does")
endif()
if(NOT schedule MATCHES "\nTransforms that prefabs offer \\([^\n]*\\): 1 of ${count} kept\\."
   OR NOT schedule MATCHES "Spawn\\(MarkObject\\) \\(spawns\\.purr:[0-9]+\\): 1 of 1 kept\n +MarkObject: world\\.LocalToWorld of an Entity<Mark> reaches it, which can have Mark"
   OR NOT schedule MATCHES "Spawn\\(StillObject\\) \\(spawns\\.purr:[0-9]+\\): none of 1 kept\n"
   OR NOT schedule MATCHES "Spawn\\(WatcherObject\\) \\(spawns\\.purr:[0-9]+\\): none of 1 kept\n")
    message(FATAL_ERROR "identity-places-any: a read of another entity's place through a reference that says its class (Entity<Mark>) keeps the Transform of the entities that can be a Mark and no other, and the schedule says otherwise. (It kept every one while the reference was a plain Entity):\n${schedule}")
endif()
set(any "${count}")

# What is above an entity, read (`transform.parent.position`), and a parent given that is itself what is above another
# (`transform.SetParent(target.transform.parent)`): every one, as what is above an entity can be any entity. (The
# first reach the schedule names was the SetParent a called method makes of its own entity, while that entity was a
# plain Entity there: it is said to be its class now, `Entity<Climber>(self).SetParent(...)`, and names no reach.)
kept_schedule(identity-hierarchy)
if(NOT schedule MATCHES "\nTransforms that prefabs offer \\([^\n]*\\): ${count} of ${count} kept\\.[^\n]*\n[^\n]*world\\.LocalToWorld \\(game\\.purr:[0-9]+\\) is of an entity that can be any")
    message(FATAL_ERROR "identity-hierarchy: a read of the place of what is above an entity kept every offered Transform, and the schedule says otherwise:\n${schedule}")
endif()
message(STATUS "its own place keeps its own Transform (2 of 4); another entity's, through a reference that says its class, keeps that class's (1 of ${any}); what is above an entity keeps every one (${count} of ${count})")
