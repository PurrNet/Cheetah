// The package's PurrRigidbody.constraints and freezeRotation set and read from simulated code, in a game written in C#
// (compiler/csharp/tests/identity-constraints, whose lowered Purr this is), run with the Box3D package: the locks the
// code sets hold the body from the step of the tick they're set in, read back as Unity's numbers, and any number the
// code gives is read back as the six locks it has. Every number below is worked out by hand from Freezer's comments:
// 50 ticks a second, gravity 10 down.

#include <limits.h>
#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity freezer(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Freezer(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Freezer read(void)
{
    return purr_get_Freezer(&world, freezer());
}

// Ticked until Freezer's code has counted `to` ticks
static void tick_to(const int to)
{
    while (read().ticks < to) purr_world_tick(&world);
}

static bool unturned(void)
{
    const purr_float4 q = purr_get_Box3D_Body(&world, freezer()).rotation.value;
    return q.x == 0 && q.y == 0 && q.z == 0 && q.w == 1;
}

// Locked along y and every turn from the first tick's step: going 1 along x, 0.02 a tick, at y 5 and not turned,
// whatever the push along y and the spin; read back as 116 with `freezeRotation` true. Then x locked and the turns
// freed (6) stops it where tick 9 left it; y freed (2) lets it fall
PURR_TEST(identity_constraints_run_locks_set_and_read)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Freezer(&world, freezer()) && purr_has_Box3D_BodySettings(&world, freezer()));
    PURR_CHECK(read().ticks == 1 && read().constraints == 0 && !read().frozen);
    float x = 0;
    for (int tick = 1; tick <= 9; tick++) {
        tick_to(tick);
        x += 0.02f;
        const Freezer f = read();
        if (f.place.x != x || f.place.y != 5.0f || f.moving.y != 0 || !unturned())
            printf("    tick %d: at (%.9g, %.9g, %.9g) going (%g, %g, %g)\n", tick, (double)f.place.x, (double)f.place.y,
                   (double)f.place.z, (double)f.moving.x, (double)f.moving.y, (double)f.moving.z);
        PURR_REQUIRE(f.place.x == x && f.place.y == 5.0f && f.place.z == 0);
        PURR_REQUIRE(f.moving.x == 1.0f && f.moving.y == 0 && f.moving.z == 0);
        PURR_REQUIRE(unturned());
        if (tick > 1) PURR_REQUIRE(f.constraints == 116 && f.frozen && !f.xLocked);
    }
    tick_to(10);
    PURR_CHECK(read().constraints == 116 && read().frozen);
    PURR_CHECK(read().place.x == x && read().moving.x == 0 && read().place.y == 5.0f);
    tick_to(11);
    PURR_CHECK(read().constraints == 6 && !read().frozen && read().xLocked);
    if (read().place.x != x || fabsf(read().moving.y + 0.2f) > 1e-6f)
        printf("    tick 11: at (%.9g, %.9g) going (%.9g, %.9g)\n", (double)read().place.x, (double)read().place.y,
               (double)read().moving.x, (double)read().moving.y);
    PURR_CHECK(read().place.x == x && fabsf(read().moving.y + 0.2f) <= 1e-6f && read().place.y < 5.0f);
    tick_to(12);
    PURR_CHECK(read().constraints == 2 && read().xLocked);
    PURR_CHECK(read().place.x == x && read().moving.y < -0.39f);
    // The world as the twelfth tick ends, the same bits native and on the web
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0xfaa1f72e6b1b65ceull) printf("    the world's hash is 0x%016llxull\n", (unsigned long long)hash);
    PURR_CHECK(hash == 0xfaa1f72e6b1b65ceull);
    purr_world_free(&world);
}

// Any number given as constraints (`(RigidbodyConstraints)bits`) is the locks of Unity's six bits it has, and nothing
// else: read back the next tick as those bits alone
PURR_TEST(identity_constraints_run_any_number_is_its_locks)
{
    static const int given[] = {-1, 1, INT_MIN, INT_MAX, 0x55, 128, 126, 0};
    static const int read_back[] = {126, 0, 0, 126, 84, 0, 126, 0};
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(19);
    for (int i = 0; i < (int)(sizeof given / sizeof given[0]); i++) {
        Freezer f = read();
        f.bits = given[i];
        PURR_REQUIRE(purr_set_Freezer(&world, freezer(), f));
        purr_world_tick(&world); // set...
        purr_world_tick(&world); // ...and read as this tick starts
        if (read().constraints != read_back[i]) printf("    %d read back as %d\n", given[i], read().constraints);
        PURR_CHECK(read().constraints == read_back[i]);
        PURR_CHECK(read().frozen == ((read_back[i] & 112) == 112));
    }
    purr_world_free(&world);
}
