// A task started with the component an Edit changes is the edited entity's (task_for_entity.purr). Every target has
// 50 health, and every striker strikes in tick 2 (the ticks are `time.tick`'s, which is 0 in the first one run).
// Worked out by hand:
//
//   tick 2  1, 2, 3, 6, 7: the block adds 100, the task's first step takes 7 and counts a wound there and then, the
//           block reads 143 and adds 1000: 1143. 4, through a function: 43. 5 starts a task of its own, which
//           waits: 50 still. 8 adds 5 and starts Watch: 55. 9 strikes itself: 43.
//   tick 3  Each striker counts its own tasks and its target's: none and one, but 5 (its own Later, and nothing of
//           its target's yet) and 9 (the Wound is its own; it has no target). Target 2 and striker 3 are destroyed,
//           target 6's tasks are ended and 7's is cancelled by its handle. As the tick ends Watch reads 55, and
//           5's Later wounds its target: 43.
//   tick 4  As it ends, the Wounds of tick 2 go on, two ticks after they started: 1's, 3's (its striker is gone),
//           4's and 9's. Not 2's (its target is gone), 6's or 7's. A flash each, the health as it is, and their
//           places on the board: 1 + 100 + 1000 + 100000000.
//   tick 5  5's goes on: 10000 more.
//
// The marker's target has 4 plates of Armor. In tick 2 the block sets `later` to 3 and starts Brand, whose first
// step reads 4 plates and, through its World, its own `later` as the block left it: 7. It adds 1 to the marker's
// `back`, which the marker's system holds, and the system adds 100 on top: 101. As tick 3 ends it goes on:
// `later` is 7 + 4, and `back` 111.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity strikers[10], targets[10], marker, marked;

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Marker(&world, e)) {
            marker = e;
            marked = purr_get_Marker(&world, e).target;
        }
        if (!purr_has_Striker(&world, e)) continue;
        const Striker s = purr_get_Striker(&world, e);
        strikers[s.id] = e;
        targets[s.id] = s.id == 9 ? e : s.target;
    }
}

static Health health(const int id)
{
    return purr_get_Health(&world, targets[id]);
}

static Striker striker(const int id)
{
    return purr_get_Striker(&world, strikers[id]);
}

PURR_TEST(a_task_started_with_an_edits_component_is_the_edited_entitys)
{
    purr_world_init(&world, 1.0f / 30.0f);
    find();
    for (int id = 1; id <= 9; id++) PURR_CHECK(purr_has_Health(&world, targets[id]) && health(id).value == 50);
    for (int tick = 0; tick < 2; tick++) { // `time.tick` is 0 in the first tick run, so these are ticks 0 and 1
        purr_world_tick(&world);
        for (int id = 1; id <= 9; id++) PURR_CHECK(health(id).value == 50 && health(id).wounds == 0);
    }

    purr_world_tick(&world); // Tick 2: every strike
    static const int struck[] = {1, 2, 3, 6, 7};
    for (int i = 0; i < 5; i++) {
        const int id = struck[i];
        PURR_CHECK(striker(id).took == 143); // What the block read after the start: the first step's change
        PURR_CHECK(health(id).value == 1143 && health(id).wounds == 1 && health(id).flashes == 0);
    }
    PURR_CHECK(health(4).value == 43 && health(4).wounds == 1);
    PURR_CHECK(health(5).value == 50 && health(5).wounds == 0);
    PURR_CHECK(health(8).value == 55 && health(8).wounds == 0);
    PURR_CHECK(health(9).value == 43 && health(9).wounds == 1);
    PURR_CHECK(world.Board.flashes == 0 && world.Board.watched == 0);
    PURR_CHECK(purr_get_Marked(&world, marked).first == 7 && purr_get_Marked(&world, marked).later == 3);
    PURR_CHECK(purr_get_Marker(&world, marker).back == 101);

    purr_world_tick(&world); // Tick 3: whose the tasks are
    static const int alive[] = {1, 2, 4, 6, 7, 8};
    for (int i = 0; i < 6; i++) PURR_CHECK(striker(alive[i]).mine == 0 && striker(alive[i]).theirs == 1);
    PURR_CHECK(striker(5).mine == 1 && striker(5).theirs == 0);
    PURR_CHECK(striker(9).mine == 1 && striker(9).theirs == 0);
    PURR_CHECK(!purr_entity_alive(&world.entities, targets[2]));
    PURR_CHECK(!purr_entity_alive(&world.entities, strikers[3]) && purr_entity_alive(&world.entities, targets[3]));
    PURR_CHECK(world.Board.watched == 55);
    PURR_CHECK(health(5).value == 43 && health(5).wounds == 1 && health(5).flashes == 0);
    PURR_CHECK(world.Board.flashes == 0);
    PURR_CHECK(purr_get_Marked(&world, marked).first == 7 && purr_get_Marked(&world, marked).later == 11);
    PURR_CHECK(purr_get_Marker(&world, marker).back == 111);

    purr_world_tick(&world); // Tick 4: the tasks of tick 2 go on, for the entities they belong to
    PURR_CHECK(world.Board.flashes == 100001101);
    PURR_CHECK(health(1).flashes == 1 && health(1).seen == 1143);
    PURR_CHECK(health(3).flashes == 1 && health(3).seen == 1143); // Its striker is gone, and it is not the striker's
    PURR_CHECK(health(4).flashes == 1 && health(4).seen == 43);
    PURR_CHECK(health(9).flashes == 1 && health(9).seen == 43);
    PURR_CHECK(health(6).flashes == 0 && health(6).wounds == 1 && health(6).value == 1143); // Ended with its entity's
    PURR_CHECK(health(7).flashes == 0 && health(7).wounds == 1 && health(7).value == 1143); // Cancelled by its handle
    PURR_CHECK(health(5).flashes == 0);

    purr_world_tick(&world); // Tick 5
    PURR_CHECK(world.Board.flashes == 100011101);
    PURR_CHECK(health(5).flashes == 1 && health(5).seen == 43);

    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Board.flashes == 100011101 && world.Board.watched == 55);
    PURR_CHECK(health(1).flashes == 1 && health(6).flashes == 0 && health(7).flashes == 0);
    purr_world_free(&world);
}
