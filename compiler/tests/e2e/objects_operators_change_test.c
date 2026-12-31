#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_operators_change)
{
    static purr_world world, before;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_world_tick(&world);
    purr_world_copy(&before, &world);
    uint64_t after = 0;
    for (int round = 0; round < 2; round++) { // ...and again, after a rollback
        for (int i = 0; i < 4; i++) purr_world_tick(&world);
        // What C# gives for the same lines
        PURR_CHECK(world.Out.a == 9 && world.Out.b == 49 && world.Out.c == 18 && world.Out.d == 8 && world.Out.e == 26);
        PURR_CHECK(world.Out.f == 40 && world.Out.g == 97 && world.Out.h == 2);
        PURR_CHECK(world.Out.i == 50 && world.Out.j == 110050);
        PURR_CHECK(world.Out.k == (13 * 100 + 13) * 10 + 4);
        PURR_CHECK(world.Out.l == 12 * 1000 + 18 * 10 + 7 && world.Out.m == 13 && world.Out.n == 11 * 100 + 12);
        if (round) PURR_CHECK(purr_world_hash(&world) == after);
        after = purr_world_hash(&world);
        if (!round) purr_world_copy(&world, &before);
    }
    purr_world_free(&before);
    purr_world_free(&world);
}
