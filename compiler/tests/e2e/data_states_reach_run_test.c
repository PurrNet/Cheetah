// What a state of a class a state asks of its object and has it do (compiler/csharp/tests/data-states-reach, whose lowered
// Purr this is), run with the Box3D package: the clock, a ray, a search, a move, another component of the object's, a
// method its class overrides. Every number is from the C#: the cat rests five ticks, looks, walks a meter a tick until its
// sheep is 1.5 away, bites it twice (twice its 2 hp, so it's gone from the search), and rests again.
// A shepherd has a fear of its own, as the cat has: each function it hands the cat to is for the cat's.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

enum { REST = 1, LOOK = 2, CHASE = 3 };

static purr_world world;

#define FIND(Type, out) \
    for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
        const purr_entity e = purr_entity_in_slot(&world.entities, i); \
        if (purr_entity_alive(&world.entities, e) && purr_has_##Type(&world, e)) out = e; \
    }

PURR_TEST(data_states_reach_run)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_entity cat = {0}, shepherd = {0};
    for (int i = 0; i < 4 && purr_entity_is_null(cat); i++) {
        purr_world_tick(&world);
        FIND(Cat, cat)
    }
    FIND(Shepherd, shepherd)
    PURR_REQUIRE(!purr_entity_is_null(cat) && !purr_entity_is_null(shepherd));
    int rested = 0, looked = 0, steps = 0, bites = 0, meals = 0, kind = REST;
    for (int t = 0; t < 60; t++) {
        const Cat was = purr_get_Cat(&world, cat);
        const float x = purr_get_Transform(&world, cat).localPosition.x;
        const int food = purr_get_Stomach(&world, cat).food, fear = purr_get_Animal(&world, cat).fear;
        PURR_CHECK(was.mode.kind == kind);
        purr_world_tick(&world);
        const Cat now = purr_get_Cat(&world, cat);
        const float to = purr_get_Transform(&world, cat).localPosition.x;
        int scared = 0;
        if (kind == REST) {
            rested++;
            PURR_CHECK(to == x && (rested >= 5 || now.mode.kind == REST));
            if (now.mode.kind == LOOK) {
                PURR_CHECK(now.left == was.left + 1 && now.entered == was.entered + 1 && now.mode.ticks == 0 && now.since > was.since);
                rested = 0;
            } else PURR_CHECK(rested < 7 && now.mode.kind == REST && now.mode.ticks == was.mode.ticks + 1);
        } else if (kind == LOOK) {
            looked++;
            PURR_CHECK(to == x);
            if (meals == 2) PURR_CHECK(now.mode.kind == LOOK && purr_entity_is_null(now.target)); // Neither sheep has any hp left
            else {
                PURR_CHECK(now.mode.kind == CHASE && now.entered == was.entered + 1);
                PURR_REQUIRE(purr_has_Sheep(&world, now.target));
                PURR_CHECK(purr_get_Transform(&world, now.target).localPosition.x == (meals ? 8.0f : 3.0f)); // The nearest one
            }
        } else if (8.0f - (meals ? 0.0f : 5.0f) - x > 1.5f) {
            steps++;
            PURR_CHECK(to == x + 1 && now.mode.kind == CHASE && purr_get_Stomach(&world, cat).food == food);
        } else {
            bites++;
            PURR_CHECK(to == x && purr_get_Stomach(&world, cat).food == food + 1);
            PURR_CHECK(purr_get_Sheep(&world, was.target).hp == 2 - (bites % 2 ? 1 : 2));
            PURR_CHECK(now.mode.kind == (bites % 2 ? CHASE : REST));
            if (bites % 2 == 0) {
                meals++;
                scared = 2; // Cat's own Scare, twice what it's given
            }
        }
        // The shepherd's functions change and read the cat's fear, and never the shepherd's
        PURR_CHECK(purr_get_Animal(&world, cat).fear == fear + 100 + scared);
        PURR_CHECK(purr_get_Animal(&world, shepherd).fear == 0);
        const int heard = purr_get_Shepherd(&world, shepherd).heard;
        PURR_CHECK(heard == fear + 100 || heard == fear + 100 + scared);
        kind = now.mode.kind;
    }
    printf("    %d steps, %d bites, %d meals, looked %d times\n", steps, bites, meals, looked);
    PURR_CHECK(steps == 7 && bites == 4 && meals == 2 && looked > 10);
    purr_world_free(&world);
}

// The state is the match's: from a copy taken at any tick, as a rollback goes back to one, it goes on to the same hash
PURR_TEST(data_states_reach_goes_back_and_on)
{
    static purr_world copy;
    purr_world_init(&world, 1.0f / 50.0f);
    for (int at = 0; at < 30; at++) {
        purr_world_copy(&copy, &world);
        for (int i = 0; i < 6; i++) purr_world_tick(&world);
        const uint64_t hash = purr_world_hash(&world);
        purr_world_copy(&world, &copy);
        for (int i = 0; i < 6; i++) purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&world) == hash);
        purr_world_copy(&world, &copy);
        purr_world_tick(&world);
        purr_world_free(&copy);
    }
    purr_world_free(&world);
}
