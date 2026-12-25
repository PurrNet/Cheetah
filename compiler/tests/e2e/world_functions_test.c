#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

// The index-th entity Main's Setup spawns: the Main scene itself is the first entity.
static purr_entity slot(const uint32_t index)
{
    return purr_entity_in_slot(&world.entities, index + 1);
}

enum { A, B, C, PROBE, HEALER, NOBODY, ROSTER, MEDIC, COPY, FIRST, SECOND, CALLER };

static bool said(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// The world after its first tick: every system ran once.
static void start(void)
{
    purr_world_free(&world);
    world = (purr_world){0};
    purr_world_init(&world, 0.1f);
    purr_world_tick(&world);
}

PURR_TEST(world_functions_read_through_their_callers_world)
{
    start();
    const Healer healer = purr_get_Healer(&world, slot(HEALER));
    PURR_CHECK(healer.has);
    PURR_CHECK(healer.found == 7);
    PURR_CHECK(healer.seen == 7); // Through a function that passes it on
    const Healer nobody = purr_get_Healer(&world, slot(NOBODY));
    PURR_CHECK(!nobody.has);
    PURR_CHECK(nobody.found == 10); // None to find: the default
    PURR_CHECK(nobody.seen == -1);
    PURR_CHECK(world.Stats.total == 6);
    PURR_CHECK(world.Stats.picked == 1);  // A method's World
    PURR_CHECK(world.Stats.inlined == 1); // A function copied into its call
}

PURR_TEST(world_functions_set_through_a_mut_world)
{
    start();
    const Health b = purr_get_Health(&world, slot(B));
    PURR_CHECK(b.value == 22);
    PURR_CHECK(said(b.name, "healed to 22"));
    PURR_CHECK(purr_get_Health(&world, slot(A)).value == 7);
}

PURR_TEST(world_functions_compare_through_it)
{
    start();
    const Roster roster = purr_get_Roster(&world, slot(ROSTER));
    PURR_REQUIRE(purr_list_read_count(&world.heap, roster.all) == 3);
    const purr_entity *lowest = purr_list_read(&world.heap, roster.all, 0, sizeof(purr_entity));
    const purr_entity *middle = purr_list_read(&world.heap, roster.all, 1, sizeof(purr_entity));
    const purr_entity *highest = purr_list_read(&world.heap, roster.all, 2, sizeof(purr_entity));
    PURR_CHECK(purr_entity_equal(*lowest, slot(A)) && purr_entity_equal(*middle, slot(C)) && purr_entity_equal(*highest, slot(B)));
    PURR_CHECK(roster.lowest == 7);
    PURR_CHECK(roster.highest == 22);
}

// A system that changes a component and reads it through a function runs as
// on one thread: the second entity sees the first's as the system left it.
PURR_TEST(world_functions_count_as_the_systems_own_reads)
{
    start();
    const Score first = purr_get_Score(&world, slot(FIRST));
    const Score second = purr_get_Score(&world, slot(SECOND));
    PURR_CHECK(first.value == 6 && first.seen == 0);
    const bool rival_was_visited = purr_entity_compare(slot(FIRST), slot(SECOND)) < 0;
    PURR_CHECK(second.value == 9 && second.seen == (rival_was_visited ? 6 : 5));
}

PURR_TEST(world_functions_in_parallel_steps_and_in_their_turn)
{
    start();
    for (int i = 0; i < 4; i++) {
        const int32_t *slot_value = purr_list_read(&world.heap, world.Board.slots, i, sizeof(int32_t));
        PURR_CHECK(slot_value && *slot_value == 7 + i);
    }
    PURR_CHECK(world.Stats.order == 100101); // Peek(probe) * 1000 + Bump(probe): read, then set
    PURR_CHECK(world.Stats.after == 102102); // Bump(probe) * 1000 + Peek(probe): set, then read
    PURR_CHECK(purr_get_Health(&world, slot(PROBE)).value == 102);
}

PURR_TEST(world_try_get)
{
    start();
    PURR_CHECK(world.Stats.tried == 7);
    PURR_CHECK(world.Stats.missing == 10); // No such entity: the component's default
    const Health copy = purr_get_Health(&world, slot(COPY)); // Into the system's own component, text and all
    PURR_CHECK(copy.value == 22);
    PURR_CHECK(said(copy.name, "healed to 22"));
}

PURR_TEST(world_functions_by_name_overloaded_and_with_defaults)
{
    start();
    const Caller caller = purr_get_Caller(&world, slot(CALLER)); // Of c, which is at 12 once its Hit landed
    PURR_CHECK(caller.named == 12); // Its arguments by name, the World among them
    PURR_CHECK(caller.over == 1202); // The one that takes the World, and the one that doesn't
    PURR_CHECK(caller.least == 1250); // A default after the World, left out and given
    PURR_CHECK(caller.deep == 15); // Passed on to itself, three deep
}

PURR_TEST(world_functions_in_handlers_tasks_and_views)
{
    start();
    PURR_CHECK(world.Stats.hitSeen == 13);
    PURR_CHECK(purr_get_Health(&world, slot(C)).value == 12);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.later == 1212); // Before its wait and after it
    purr_local_free(&local);
    local = (purr_local){0};
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.value == 6); // A view reads the match through a function: 7, and -1 for nobody
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.frames == 2);
    PURR_CHECK(local.Seen.life == 2); // ...and sets this machine's own through a mut World
}

PURR_TEST(world_functions_the_same_world_every_run)
{
    start();
    purr_world_tick(&world);
    const uint64_t first = purr_world_hash(&world);
    start();
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == first);
}
