# An entity keeps the Transform its prefab offers only where code can reach it (compiler/src/transform_kept.inc), so
# an edit to the code can change which entities a build makes with one. A reload must not keep a world where it is
# then, nor carry it over as if nothing had changed:
# - the header says a fingerprint of the entities some Spawn makes without their Transform, so two builds that differ
#   in that alone are two layouts, with two game hashes;
# - the layout description (--layout) names every such entity, with whether the build makes it with the Transform
#   and without, which is what purr_migrate_world goes by (platform/tests/migrate.c);
# - a build that keeps every one (--keep-transforms), like a game with no offered Transform, says neither.
#
# Three games that differ in what their code does with a rock alone. Their archetypes are the same: a rock with its
# Transform is laid out as the entity Setup spawns with one, and a rock without as the one it spawns without.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P transform_kept_reload.cmake
set(prefabs [=[
prefab Rock
{
    offered Transform { localPosition = float3(1, 0, 2) };
    Health;
    entity Chip
    {
        offered Transform { localPosition = float3(0, 1, 0) };
        Health;
    }
}
]=])
set(common [=[
component Health { int hp = 3; }
singleton Seen { int rocks; }
scene Main { }
system Hurt(mut Health health)
{
    health.hp -= 1;
}
]=])
# Nothing reaches a rock's Transform
set(none [=[
event(EarlySpawned) Setup(with Main, mut Seen seen, World world)
{
    Spawn(Transform, Health { });
    Spawn(Health { });
    var rock = Spawn(Rock);
    if (world.Has<Health>(rock)) seen.rocks += 1;
}
]=])
# The handler asks whether the rock it made has one
set(reached [=[
event(EarlySpawned) Setup(with Main, mut Seen seen, World world)
{
    Spawn(Transform, Health { });
    Spawn(Health { });
    var rock = Spawn(Rock);
    if (world.Has<Transform>(rock)) seen.rocks += 1;
}
]=])
# One Spawn gives its rock a Transform of its own, and the other doesn't
set(given [=[
event(EarlySpawned) Setup(with Main, mut Seen seen, World world)
{
    Spawn(Transform, Health { });
    Spawn(Health { });
    var rock = Spawn(Rock);
    if (world.Has<Health>(rock)) seen.rocks += 1;
    Spawn(Rock, Transform { localPosition = float3(5, 0, 5) });
}
]=])
set(none_names "    {\"Rock\", false, true},\n    {\"Rock.Chip\", false, true},\n")
set(reached_names "    {\"Rock\", true, false},\n    {\"Rock.Chip\", false, true},\n")
set(given_names "    {\"Rock\", true, true},\n    {\"Rock.Chip\", false, true},\n")

file(REMOVE_RECURSE "${OUT}")
foreach(kind IN ITEMS none reached given all)
    file(MAKE_DIRECTORY "${OUT}/${kind}/c")
    file(WRITE "${OUT}/${kind}/rocks.tprefab" "${prefabs}")
    set(option "")
    if(kind STREQUAL "all")
        file(WRITE "${OUT}/${kind}/game.purr" "${common}${none}")
        set(option --keep-transforms)
    else()
        file(WRITE "${OUT}/${kind}/game.purr" "${common}${${kind}}")
    endif()
    execute_process(COMMAND "${PURRC}" game.purr rocks.tprefab -o c --name game --layout ${option}
        WORKING_DIRECTORY "${OUT}/${kind}" RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/c/game.c" ${kind}_generated)
    file(READ "${OUT}/${kind}/c/game.h" ${kind}_header)
    string(REGEX MATCH "\\.hash = 0x[0-9A-F]+" ${kind}_hash "${${kind}_generated}")
    if(NOT ${kind}_hash)
        message(FATAL_ERROR "${kind} has no game hash")
    endif()
    string(REGEX MATCH "// ones made without: [0-9a-f]+\n" ${kind}_print "${${kind}_header}")
    # The header but for its first line, which names files, and for the fingerprint
    string(FIND "${${kind}_header}" "\n" first) # (A REPLACE of "^..." takes every line)
    string(SUBSTRING "${${kind}_header}" ${first} -1 rest)
    string(REGEX REPLACE "// ones made without: [0-9a-f]+\n" "" rest "${rest}")
    set(${kind}_rest "${rest}")
endforeach()

foreach(kind IN ITEMS none reached given)
    if(NOT ${kind}_print)
        message(FATAL_ERROR "${kind}: the header has no fingerprint of the entities made without their Transform")
    endif()
    string(FIND "${${kind}_generated}" "static const purr_layout_offered purr_layout_offered_names[] = {\n${${kind}_names}};\n" at)
    if(at LESS 0)
        message(FATAL_ERROR "${kind}: the layout description doesn't say of Rock and Rock.Chip what the build makes of them:\n${${kind}_names}")
    endif()
    if(NOT ${kind}_generated MATCHES "PURR_LAYOUT_LOCAL, 2, purr_layout_offered_names};")
        message(FATAL_ERROR "${kind}: the layout doesn't hold its two offered entities")
    endif()
endforeach()
# What the code does with a rock is all that differs, and it makes another layout each time
foreach(pair IN ITEMS "none;reached" "none;given" "reached;given")
    list(GET pair 0 a)
    list(GET pair 1 b)
    if(NOT ${a}_rest STREQUAL ${b}_rest)
        message(FATAL_ERROR "${a} and ${b} differ in more than the fingerprint: ${OUT}/${a}/c/game.h, ${OUT}/${b}/c/game.h")
    endif()
    if(${a}_print STREQUAL ${b}_print OR ${a}_hash STREQUAL ${b}_hash)
        message(FATAL_ERROR "${a} and ${b} make other rocks, and are one layout (${${a}_hash}, ${${b}_hash}): a reload would keep where it is a world whose rocks the new build never makes")
    endif()
endforeach()
# Every one kept: nothing is said, as in a game whose prefabs offer none
if(all_print OR all_generated MATCHES "purr_layout_offered_names" OR NOT all_generated MATCHES "PURR_LAYOUT_LOCAL, 0, NULL};")
    message(FATAL_ERROR "all: every offered Transform is kept, and the build says which aren't")
endif()
message(STATUS "three layouts: ${none_hash}, ${reached_hash}, ${given_hash}")
