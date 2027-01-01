# A field of a component that holds a reference (`Entity target`, `List<Entity> points`) names what the prefabs' text
# says for as long as nothing else can put a value in it, and then the Transforms those entities offer are the ones a
# World call through it keeps (compiler/src/transform_kept.inc, kept_from). Any one way a game's code can write the
# field makes it name any entity: every offered Transform is kept, and the schedule says where the handle comes from.
# One game with one more line for each way there is; the line it's without keeps the named entity's alone, and not one's
# that is named through an Entity<T> and can't have the T (`aim`).
#
# Each again as a game where lists are objects (--objects-stored): what is in one changes through any name it has, so there
# a second name of the field's own list is such a way too, where some code changes a list of entities.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P transform_kept_written.cmake
cmake_policy(SET CMP0054 NEW)
cmake_policy(SET CMP0057 NEW)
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
set(ways assigned added element cleared passed literal added_whole method method_mut edited spawned returned extern_mut local_any task)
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

# Of other lists of entities, and of a second name for the field's: nothing else is in the field's own
set(pool "component Pool { List<Entity> all; }")
set(ways_kept none other_list other_name)
set(way_other_list "${pool} system Way(mut Pool pool) { pool.all.Add(this); pool.all = [this]; }")
set(way_other_name "${pool} int Count(List<Entity> all) { return all.count; } system Way(mut Pool pool, Guide guide) { var mine = guide.points; if (mine.count > Count(guide.points)) pool.all = [mine[0]]; }")
# ...and the ways only an object has, each with a list that changes
set(ways_object named_changed named_handed named_given named_put named_looped)
set(way_named_changed "system Way(Guide guide) { mut var mine = guide.points; mine.Add(this); }")
set(way_named_handed "void Put(mut List<Entity> all, Entity one) { all.Add(one); } system Way(mut Guide guide) { Put(guide.points, this); }")
set(way_named_given "List<Entity> Of(Guide guide) { return guide.points; } system Way(Guide guide) { mut var all = Of(guide); all.Add(this); }")
set(way_named_put "${pool} system Way(mut Pool pool, Guide guide) { pool.all = guide.points; pool.all.Add(this); }")
set(way_named_looped "${pool} system Way(mut Pool pool, Guide guide) { foreach (var all in [pool.all, guide.points]) all.Add(this); }")

foreach(one IN LISTS ways ways_kept ways_object)
foreach(form IN ITEMS plain objects)
    set(way "${one}")
    if(form STREQUAL "plain" AND way IN_LIST ways_object)
        continue()
    endif()
    set(folder "${OUT}/${form}/${way}")
    file(REMOVE_RECURSE "${folder}")
    file(MAKE_DIRECTORY "${folder}")
    set(stored)
    set(last "")
    if(form STREQUAL "objects")
        set(stored --objects-stored)
        set(last "// plain values: \n")
    endif()
    set(turn "at = float3(0, to == default ? 1 : 0, 0);")
    if(way STREQUAL "method")
        set(turn "target = to;")
    elseif(way STREQUAL "method_mut")
        set(turn "at = float3(0, 0, 0); points.Add(to);")
    endif()
    string(REPLACE "TURN" "${turn}" text "${common}")
    file(WRITE "${folder}/game.purr" "${text}${way_${way}}\n${last}")
    file(WRITE "${folder}/objects.tprefab" "${prefabs}")
    execute_process(COMMAND "${PURRC}" game.purr objects.tprefab --schedule ${stored}
        WORKING_DIRECTORY "${folder}" RESULT_VARIABLE result OUTPUT_VARIABLE schedule ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${way} (${form}) failed: ${diagnostics}")
    endif()
    string(REPLACE "\r" "" schedule "${schedule}")
    if(way IN_LIST ways_kept)
        foreach(line IN ITEMS "3 of 4 kept\\." "Yard\\.North: world\\.LocalToWorld reaches what Guide\\.target names \\(game\\.purr:" "Yard\\.South: world\\.Get<Transform> reaches what Guide\\.points names \\(game\\.purr:")
            if(NOT schedule MATCHES "${line}")
                message(FATAL_ERROR "${way} (${form}): nothing writes the references, and the schedule doesn't say '${line}':\n${schedule}")
            endif()
        endforeach()
    elseif(NOT schedule MATCHES "every one of the match's is kept: [^\n]* is of an entity that can be any")
        message(FATAL_ERROR "${way} (${form}): the reference can name any entity, and not every offered Transform is kept:\n${schedule}")
    endif()
endforeach()
endforeach()
