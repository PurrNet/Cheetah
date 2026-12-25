// A plain function starts a task with its component parameter (task_from_function.purr). Every unit and every
// target has 50 health, a unit's body has mass 4, and every unit acts in tick 2 (the ticks are `time.tick`'s, which
// is 0 in the first one run). Worked out by hand:
//
//   tick 2  1 and 8: the system adds 10, Hit adds 100, Wound's first step takes 7 and counts a wound, Hit adds 1000
//           on top, and the system reads 1153. 2, through two functions: 1143. 3 adds 5 and hands the health as a
//           value: Watch's first step reads 55. 4, its target's in an Edit: 1143, which the block reads. 5 adds 6
//           to its target's and hands it as a value: Watch reads 56, 111 with 3's. 6: Shove takes the body's mass,
//           46, and the body is shoved 2; the system adds 1, Around's Watch reads 47, 158 with 3's and 5's, and
//           the block adds 2: 49. 7: Wound takes 3, and Bleed returns the 47 left. 9 starts a task of its
//           own, which waits: 50 still. 10's target gets a Wound through Hit, 1143, and a Watch, which reads that:
//           1301 with the others.
//   tick 3  Each unit counts its own tasks and its target's: one and none, but 6, which has two, and 4 and 5,
//           whose tasks are their targets'. Unit 4 is destroyed and 8's tasks are ended. As the tick ends the three
//           Watches read 55, 56 and 49, Shove adds the 49 to the body's 2, and 9's Later calls Hit: 1143. Unit 10
//           finds two tasks of its target's and ends the Wound by its function's name: one is left, no Wound, and
//           the Watch that is left reads 1143 as the tick ends, 1303 with the three.
//   tick 4  As it ends, the Wounds of tick 2 go on: 1's, 2's, 4's target's (its unit is gone), 7's. Not 8's, and not
//           10's target's, which was ended. Their
//           places on the board: 1 + 10 + 1000 + 1000000.
//   tick 5  9's goes on: 100000000 more.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity units[11], targets[11];

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Unit(&world, e)) continue;
        const Unit u = purr_get_Unit(&world, e);
        units[u.id] = e;
        targets[u.id] = u.target;
    }
}

static Health own(const int id)
{
    return purr_get_Health(&world, units[id]);
}

static Health theirs(const int id)
{
    return purr_get_Health(&world, targets[id]);
}

static Unit unit(const int id)
{
    return purr_get_Unit(&world, units[id]);
}

PURR_TEST(a_function_starts_a_task_with_its_component_for_the_entity_it_is_of)
{
    purr_world_init(&world, 1.0f / 30.0f);
    find();
    for (int tick = 0; tick < 2; tick++) { // `time.tick` is 0 in the first tick run, so these are ticks 0 and 1
        purr_world_tick(&world);
        for (int id = 1; id <= 10; id++) PURR_CHECK(own(id).value == 50 && theirs(id).value == 50);
    }

    purr_world_tick(&world); // Tick 2: every unit acts
    PURR_CHECK(own(1).value == 1153 && own(1).wounds == 1 && unit(1).took == 1153);
    PURR_CHECK(own(8).value == 1153 && own(8).wounds == 1 && unit(8).took == 1153);
    PURR_CHECK(own(2).value == 1143 && own(2).wounds == 1);
    PURR_CHECK(own(3).value == 55 && own(3).wounds == 0);
    PURR_CHECK(own(4).value == 50 && theirs(4).value == 1143 && theirs(4).wounds == 1 && unit(4).took == 1143);
    PURR_CHECK(own(5).value == 50 && theirs(5).value == 56);
    PURR_CHECK(world.Board.first == 1301 && world.Board.watched == 0 && world.Board.flashes == 0);
    PURR_CHECK(own(6).value == 49 && purr_get_Body(&world, units[6]).shoved == 2);
    PURR_CHECK(own(7).value == 47 && own(7).wounds == 1 && unit(7).took == 47);
    PURR_CHECK(own(9).value == 50 && own(9).wounds == 0);
    PURR_CHECK(own(10).value == 50 && theirs(10).value == 1143 && theirs(10).wounds == 1);
    for (int id = 1; id <= 9; id++) PURR_CHECK(id == 4 || id == 5 || theirs(id).value == 50);

    purr_world_tick(&world); // Tick 3: whose the tasks are
    for (int id = 1; id <= 10; id++) {
        if (id == 4) continue; // Destroyed in this tick
        const int target = id == 5 ? 1 : id == 10 ? 2 : 0; // Whose tasks are their targets'
        PURR_CHECK(unit(id).mine == (target ? 0 : id == 6 ? 2 : 1) && unit(id).theirs == target);
    }
    // The target's Wound ended by its function's name, where it was called: one task left of two, and no Wound
    PURR_CHECK(unit(10).left == 10);
    PURR_CHECK(!purr_entity_alive(&world.entities, units[4]) && purr_entity_alive(&world.entities, targets[4]));
    PURR_CHECK(world.Board.watched == 1303 && world.Board.first == 1301); // The Watch of 10's target among them
    PURR_CHECK(purr_get_Body(&world, units[6]).shoved == 51);
    PURR_CHECK(own(9).value == 1143 && own(9).wounds == 1 && own(9).flashes == 0);
    PURR_CHECK(world.Board.flashes == 0);

    purr_world_tick(&world); // Tick 4: the tasks of tick 2 go on, for the entities they belong to
    PURR_CHECK(world.Board.flashes == 1001011);
    PURR_CHECK(own(1).flashes == 1 && own(1).seen == 1153);
    PURR_CHECK(own(2).flashes == 1 && own(2).seen == 1143);
    PURR_CHECK(theirs(4).flashes == 1 && theirs(4).seen == 1143); // Its unit is gone, and it is not the unit's
    PURR_CHECK(own(7).flashes == 1 && own(7).seen == 47);
    PURR_CHECK(own(8).flashes == 0 && own(8).value == 1153); // Ended with its entity's
    PURR_CHECK(own(9).flashes == 0);
    PURR_CHECK(theirs(10).flashes == 0 && theirs(10).value == 1143); // Ended by its function's name

    purr_world_tick(&world); // Tick 5
    PURR_CHECK(world.Board.flashes == 101001011);
    PURR_CHECK(own(9).flashes == 1 && own(9).seen == 1143);

    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Board.flashes == 101001011 && world.Board.watched == 1303 && world.Board.first == 1301);
    PURR_CHECK(theirs(10).flashes == 0);
    purr_world_free(&world);
}
