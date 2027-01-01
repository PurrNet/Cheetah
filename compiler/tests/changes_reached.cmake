# The kinds of entity a game has go by what its code can do, and not by what a package it names could: an Add in a
# function nobody calls makes none, and one in a function that a system calls with its own entity makes that entity's
# (compiler/src/changes_reached.inc). Navigation's SetGround and SetObstacle are such functions: each doubled the
# kinds of every game that asks for a way. One on a query's rows makes the kinds the query asks for, and no others': a
# loop that gives its trees something gave it to the units, the rock and the scene as well.
# compiler/tests/e2e/changes_reached.purr plays the rest.
#
# cmake -DPURRC=<purrc> -DPACKAGES=<packages> -DOUT=<a folder> -P changes_reached.cmake
set(game [=[
scene Main { }
component Unit { float3 to; }
component Tree { }
component Rock { }
event(EarlySpawned) Setup(with Main)
{
    Spawn(Unit, Transform);
    Spawn(Tree, Transform);
    Spawn(Rock);
}
]=])
set(plain "")
set(asks [=[
[Tick]
system Asks(mut Unit unit)
{
    mut List<float3> corners = default;
    if (Navigation.BakedPath("", float3(0), float3(1, 0, 0), -1, corners) == Navigation.PathStatus.Complete) unit.to = corners[0];
}
]=])
set(sets [=[
[Tick]
system Blocks(with Tree, without Navigation.Obstacle) { Navigation.SetObstacle(this, Navigation.Obstacle { radius = 1 }); }
]=])
set(rows [=[
component Cut { }
[Tick]
system Cuts(query (with Tree, without Cut) trees) { foreach (var tree in trees) tree.entity.Add(Cut); }
]=])
foreach(kind IN ITEMS plain asks sets rows)
    file(MAKE_DIRECTORY "${OUT}/${kind}")
    file(WRITE "${OUT}/${kind}.purr" "${game}${${kind}}")
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" --packages "${PACKAGES}" -o "${OUT}/${kind}" --name game
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/game.c" generated)
    if(NOT generated MATCHES "#define PURR_ARCHETYPE_COUNT ([0-9]+)u")
        message(FATAL_ERROR "${kind} doesn't say how many kinds of entity it has")
    endif()
    set(${kind}_kinds ${CMAKE_MATCH_1})
endforeach()
if(NOT plain_kinds EQUAL 4) # The unit, the tree, the rock and Main
    message(FATAL_ERROR "the game has ${plain_kinds} kinds of entity, not 4")
endif()
if(NOT asks_kinds EQUAL plain_kinds)
    message(FATAL_ERROR "a game that asks for a way and gives nothing a ground or an obstacle has ${asks_kinds} kinds of "
        "entity, and ${plain_kinds} without Navigation: a function nobody calls made the rest")
endif()
math(EXPR with_one "${plain_kinds} + 1")
if(NOT rows_kinds EQUAL with_one)
    message(FATAL_ERROR "a game that cuts the trees a query finds has ${rows_kinds} kinds of entity, not one more than ${plain_kinds}")
endif()
if(NOT sets_kinds EQUAL with_one)
    message(FATAL_ERROR "a game that gives its trees an obstacle has ${sets_kinds} kinds of entity, not one more than ${plain_kinds}")
endif()
