# A field of a component that holds a reference (`Entity target`, `List<Entity> points`) names what the prefabs' text
# says for as long as nothing else can put a value in it, and then the Transforms those entities offer are the ones a
# World call through it keeps (compiler/src/transform_kept.inc, kept_from). Any one way a game's code can write the
# field makes it name any entity: every offered Transform is kept, and the schedule says where the handle comes from.
# One game with one more line for each way there is; the line it's without keeps the named entity's alone, and not one's
# that is named through an Entity<T> and can't have the T (`aim`).
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P transform_kept_written.cmake
cmake_policy(SET CMP0054 NEW)
set(prefabs [=[
prefab Yard
{
    offered Transform;
    Guide { target = North, points = [South], aim = Fence };
    entity North { offered Transform; Health; }
    entity South { offered Transform; Health; }
    entity Fence { offered Transform; Health; }
}
]=])
set(common [=[
component Health { int hp = 3; }
component Guide
{
    Entity target;
    List<Entity> points = [];
    Entity aim;
    float3 at;
    mut void Turn(Entity to) { TURN }
}
singleton Ledger { Entity last; }
scene Main { }
event(EarlySpawned) Setup(with Main)
{
    Spawn(Yard);
}
float3 PlaceOf(World world, Entity who)
{
    return world.LocalToWorld(who).c3.xyz;
}
system Look(mut Guide guide, World world)
{
    mut var place = PlaceOf(world, guide.target);
    foreach (var point in guide.points) place += world.Get<Transform>(point).localPosition;
    if (world.Has<Guide>(guide.aim)) place += world.LocalToWorld(Entity<Guide>(guide.aim)).c3.xyz;
    guide.at = place;
}
system Hurt(mut Health health)
{
    health.hp -= 1;
}
]=])
# What each adds, and the body of Guide's own method
set(ways none assigned added element cleared passed literal added_whole method method_mut edited spawned returned extern_mut local_any task)
set(way_none "")
set(way_assigned "system Way(mut Guide guide) { guide.target = this; }")
set(way_added "system Way(mut Guide guide) { guide.points.Add(this); }")
set(way_element "system Way(mut Guide guide) { if (guide.points.count > 0) guide.points[0] = this; }")
set(way_cleared "system Way(mut Guide guide) { guide.points.Clear(); }")
set(way_passed "void Put(mut Entity into, Entity one) { into = one; } system Way(mut Guide guide) { Put(guide.target, this); }")
set(way_literal "system Way(mut Guide guide) { guide = Guide { target = this }; }")
set(way_added_whole "system Way(with Health, without Guide) { this.Add(Guide { points = [this] }); }")
set(way_method "system Way(mut Guide guide) { guide.Turn(this); }")
set(way_method_mut "system Way(mut Guide guide) { guide.Turn(this); }")
set(way_edited "system Way(with Health, mut World world, Ledger ledger) { world.Edit<Guide>(ledger.last, guide) { guide.target = ledger.last; } }")
set(way_spawned "system Way(Time time) { if (time.tick == 2) Spawn(Yard, Guide { target = Spawn(Yard) }); }")
# C that is handed the component can write any of it
set(way_extern_mut "component Arrow { Entity target; float3 at; } extern void Aim(mut Arrow arrow); system Way(mut Arrow arrow, World world) { Aim(arrow); arrow.at = PlaceOf(world, arrow.target); }")
# Not the field: a handle beside it that comes from what some code writes
set(way_returned "Entity Pick(Ledger ledger) { return ledger.last; } system Way(mut Health health, Ledger ledger, World world) { health.hp = int(PlaceOf(world, Pick(ledger)).x); }")
set(way_local_any "system Way(mut Health health, Ledger ledger, World world) { mut var who = this; if (health.hp > 2) who = ledger.last; health.hp = int(PlaceOf(world, who).x); }")
set(way_task "async void Later(Entity who, World world, mut Ledger ledger) { await Wait.Ticks(1); if (PlaceOf(world, who).x > 1) ledger.last = who; } system Way(mut Health health, World world, mut Ledger ledger) { if (health.hp == 1) Later(ledger.last, world, ledger); }")

foreach(way IN LISTS ways)
    file(REMOVE_RECURSE "${OUT}/${way}")
    file(MAKE_DIRECTORY "${OUT}/${way}")
    set(turn "at = float3(0, to == default ? 1 : 0, 0);")
    if(way STREQUAL "method")
        set(turn "target = to;")
    elseif(way STREQUAL "method_mut")
        set(turn "at = float3(0, 0, 0); points.Add(to);")
    endif()
    string(REPLACE "TURN" "${turn}" text "${common}")
    file(WRITE "${OUT}/${way}/game.purr" "${text}${way_${way}}\n")
    file(WRITE "${OUT}/${way}/objects.tprefab" "${prefabs}")
    execute_process(COMMAND "${PURRC}" game.purr objects.tprefab --schedule
        WORKING_DIRECTORY "${OUT}/${way}" RESULT_VARIABLE result OUTPUT_VARIABLE schedule ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${way} failed: ${diagnostics}")
    endif()
    string(REPLACE "\r" "" schedule "${schedule}")
    if(way STREQUAL "none")
        foreach(line IN ITEMS "3 of 4 kept\\." "Yard\\.North: world\\.LocalToWorld reaches what Guide\\.target names \\(game\\.purr:" "Yard\\.South: world\\.Get<Transform> reaches what Guide\\.points names \\(game\\.purr:")
            if(NOT schedule MATCHES "${line}")
                message(FATAL_ERROR "nothing writes the references, and the schedule doesn't say '${line}':\n${schedule}")
            endif()
        endforeach()
    elseif(NOT schedule MATCHES "every one of the match's is kept: [^\n]* is of an entity that can be any")
        message(FATAL_ERROR "${way}: the reference can name any entity, and not every offered Transform is kept:\n${schedule}")
    endif()
endforeach()
