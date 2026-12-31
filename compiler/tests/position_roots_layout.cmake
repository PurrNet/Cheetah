# A build that compiles Transform.position as localPosition for entities nothing puts under a Transform says
# which archetypes can be under one in its header, so a build whose code gives parents differently is another
# layout: its worlds are carried over by name and checked as they're taken (purr_parents_fit), never kept in
# place. Two games that differ in one SetParent alone, and one whose systems all keep the lookup.
set(common [=[
component Mover { float3 velocity; }
component Hull { float3 at; }
component Crate { Entity hull; }
scene Main { }
system Drift(mut Transform transform, Mover mover, Time time)
{
    transform.position += mover.velocity * time.dt;
}
]=])
set(alone [=[
event(EarlySpawned) Setup(with Main)
{
    Spawn(Transform, Mover { });
    var hull = Spawn(Transform, Hull { });
    Spawn(Transform, Crate { hull = hull });
}
]=])
set(carried [=[
event(EarlySpawned) Setup(with Main)
{
    Spawn(Transform, Mover { });
    var hull = Spawn(Transform, Hull { });
    var crate = Spawn(Transform, Crate { hull = hull });
    crate.SetParent(hull);
}
]=])
# Any entity read from a field can be the child: every archetype can be under a Transform, and no position is a
# localPosition. A mover can be under a crate and under nothing else, and no mover is a crate: Drift waits for the
# systems that write crates' Transforms, and the build says who can be under whom (below)
set(towed [=[
event(EarlySpawned) Setup(with Main)
{
    Spawn(Transform, Mover { });
    var hull = Spawn(Transform, Hull { });
    Spawn(Transform, Crate { hull = hull });
}
system Tow(Crate crate)
{
    crate.hull.SetParent(this);
}
]=])
foreach(kind IN ITEMS alone carried towed)
    file(MAKE_DIRECTORY "${OUT}/${kind}")
    file(WRITE "${OUT}/${kind}.purr" "${common}${${kind}}")
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" -o "${OUT}/${kind}" --name game
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/game.c" ${kind}_generated)
    file(READ "${OUT}/${kind}/game.h" ${kind}_header)
    string(REGEX MATCH "\\.hash = 0x[0-9A-F]+" ${kind}_hash "${${kind}_generated}")
    if(NOT ${kind}_hash)
        message(FATAL_ERROR "${kind} has no game hash")
    endif()
    # The header but for its first line, which names files, and for what it says of parents
    string(FIND "${${kind}_header}" "\n" first) # (A REPLACE of "^..." takes every line)
    string(SUBSTRING "${${kind}_header}" ${first} -1 rest)
    string(REGEX REPLACE "// archetypes whose entities can be under one:[^\n]*\n" "" rest "${rest}")
    string(REGEX REPLACE "// \\.\\.\\.and those a parent holds one in, or can come under one in:[^\n]*\n" "" rest "${rest}")
    set(${kind}_rest "${rest}")
endforeach()

foreach(kind IN ITEMS alone carried)
    if(NOT ${kind}_header MATCHES "// archetypes whose entities can be under one:")
        message(FATAL_ERROR "${kind}: the header doesn't say which archetypes can be under a Transform")
    endif()
    if(NOT ${kind}_generated MATCHES "ok = ok && purr_parents_fit\\(w, true\\);" OR NOT ${kind}_generated MATCHES "purr_property_Transform_set_rootPosition\\(&")
        message(FATAL_ERROR "${kind}: Drift's position isn't its localPosition, or a world from bytes isn't checked")
    endif()
    # ...and a build that checks holds each tick's links against the same (PURR_PARENT_CHECKS)
    if(NOT ${kind}_generated MATCHES "#ifdef PURR_PARENT_CHECKS\n    if \\(!purr_parents_fit\\(w, false\\)\\)")
        message(FATAL_ERROR "${kind}: a tick's end isn't checked in a build that checks")
    endif()
endforeach()
if(NOT alone_header MATCHES "// archetypes whose entities can be under one:\n" OR NOT carried_header MATCHES "// archetypes whose entities can be under one: [0-9]+\n")
    message(FATAL_ERROR "alone has an archetype under a Transform, or carried has none")
endif()
if(NOT alone_rest STREQUAL carried_rest)
    message(FATAL_ERROR "alone and carried differ in more than what they say of parents")
endif()
if(alone_hash STREQUAL carried_hash)
    message(FATAL_ERROR "one SetParent more, and the same game hash: a reload would keep a world with a link the new build never makes")
endif()
if(towed_header MATCHES "can be under one:" OR towed_generated MATCHES "set_rootPosition\\(&")
    message(FATAL_ERROR "towed: a mover can be given a parent, and its position was compiled as its localPosition")
endif()

# A build whose systems wait by who can be above their entities says, for each archetype, the archetypes its
# parent can be in: one SetParent more that puts a drone under a turret, where drones could already be under a
# Transform and turrets already held one, is another layout. And a world from bytes is checked against the same.
set(crewed [=[
component Hull { float3 velocity; }
component Turret { float3 at; }
component Drone { float3 at; }
scene Main { }
system MoveHulls(mut Transform transform, Hull hull, Time time)
{
    transform.localPosition += hull.velocity * time.dt;
}
system Guide(mut Transform transform, mut Drone drone)
{
    transform.position = transform.position + float3(0, 1, 0);
    drone.at = transform.position;
}
]=])
set(hulled [=[
event(EarlySpawned) Setup(with Main)
{
    var hull = Spawn(Transform, Hull { });
    var turret = Spawn(Transform, Turret { });
    turret.SetParent(hull);
    var drone = Spawn(Transform, Drone { });
    drone.SetParent(hull);
    var other = Spawn(Transform, Drone { });
    other.SetParent(hull);
}
]=])
set(turreted [=[
event(EarlySpawned) Setup(with Main)
{
    var hull = Spawn(Transform, Hull { });
    var turret = Spawn(Transform, Turret { });
    turret.SetParent(hull);
    var drone = Spawn(Transform, Drone { });
    drone.SetParent(hull);
    var other = Spawn(Transform, Drone { });
    other.SetParent(turret);
}
]=])
foreach(kind IN ITEMS hulled turreted)
    file(MAKE_DIRECTORY "${OUT}/${kind}")
    file(WRITE "${OUT}/${kind}.purr" "${crewed}${${kind}}")
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" -o "${OUT}/${kind}" --name game
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/game.c" ${kind}_generated)
    file(READ "${OUT}/${kind}/game.h" ${kind}_header)
    string(REGEX MATCH "\\.hash = 0x[0-9A-F]+" ${kind}_hash "${${kind}_generated}")
    if(NOT ${kind}_hash)
        message(FATAL_ERROR "${kind} has no game hash")
    endif()
    # The header but for its first line, which names files, and for the lines that say who can be under whom
    string(FIND "${${kind}_header}" "\n" first) # (A REPLACE of "^..." takes every line)
    string(SUBSTRING "${${kind}_header}" ${first} -1 rest)
    string(REGEX REPLACE "//   [0-9]+ under[^\n]*\n" "" rest "${rest}")
    set(${kind}_rest "${rest}")
    string(REGEX MATCHALL "//   [0-9]+ under[^\n]*\n" ${kind}_pairs "${${kind}_header}")
    if(NOT ${kind}_header MATCHES "those its parent can be in:\n//   [0-9]+ under [0-9]+")
        message(FATAL_ERROR "${kind}: the header doesn't say who can be under whom")
    endif()
    if(${kind}_header MATCHES "archetypes whose entities can be under one:" OR ${kind}_generated MATCHES "set_rootPosition\\(&")
        message(FATAL_ERROR "${kind}: a drone can be under a Transform, and its position was compiled as its localPosition")
    endif()
    if(NOT ${kind}_generated MATCHES "ok = ok && purr_parents_fit\\(w, true\\);" OR NOT ${kind}_generated MATCHES "static const uint64_t purr_parents_children\\[")
        message(FATAL_ERROR "${kind}: a world from bytes isn't checked against who can be under whom")
    endif()
    if(NOT ${kind}_generated MATCHES "#ifdef PURR_PARENT_CHECKS\n    if \\(!purr_parents_fit\\(w, false\\)\\)")
        message(FATAL_ERROR "${kind}: a tick's end isn't checked in a build that checks")
    endif()
endforeach()
if("${hulled_pairs}" STREQUAL "${turreted_pairs}")
    message(FATAL_ERROR "a drone under a turret in one build alone, and both say the same of who can be under whom: ${hulled_pairs}")
endif()
if(NOT hulled_rest STREQUAL turreted_rest)
    message(FATAL_ERROR "hulled and turreted differ in more than what they say of who can be under whom")
endif()
if(hulled_hash STREQUAL turreted_hash)
    message(FATAL_ERROR "a drone under a turret in one build alone, and the same game hash: a reload would keep a world with a link the new build never makes")
endif()
# ...as towed is: its Drift keeps the lookup, and waits by what can be above a mover
if(NOT towed_header MATCHES "those its parent can be in:\n//   [0-9]+ under [0-9]+" OR NOT towed_generated MATCHES "ok = ok && purr_parents_fit\\(w, true\\);")
    message(FATAL_ERROR "towed: Drift waits by who can be above a mover, and the build doesn't say who, or doesn't check a world from bytes")
endif()
