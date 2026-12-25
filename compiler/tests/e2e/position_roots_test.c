// Transform.position reads the Transforms of its entity's ancestors, which another system writes
// (position_roots.purr): the schedule counts that read, so the world on threads is one thread's, tick by tick,
// in its hash, its bytes and its deltas.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_POSITION_ROOTS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 12

// The world's hash once TICKS ticks have run, on every platform
#define HASH UINT64_C(0x3507e2af8ede42d2)

// A pool that's one thread saying it has eight: a round runs its work as
// thread 1 first, which takes every task there is, and then as the caller's.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

// The world as bytes: its length, in memory the caller frees.
static uint8_t *packed(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    uint32_t na, nb;
    uint8_t *x = packed(a, &na), *y = packed(b, &nb);
    const bool same = x && y && na && na == nb && memcmp(x, y, na) == 0;
    free(x);
    free(y);
    return same;
}

static purr_entity listed(const purr_world *w, const purr_list list, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, list, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

// What the match is made of got used: loose ones docked (where they are in the world is no longer where their
// Transform says) and marked, and a hull's turret is where the hull has gone
PURR_TEST(position_roots_match_parents_and_moves)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.loose);
    PURR_REQUIRE(count == 600 && purr_list_count(world.Fleet.movers) == count);
    int docked = 0, marked = 0, moved = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&world);
        for (int32_t k = 0; k < count; k++) {
            const purr_entity loose = listed(&world, world.Fleet.loose, k);
            const purr_float3 at = purr_get_Loose(&world, loose).at, local = purr_get_Transform(&world, loose).localPosition;
            docked += purr_abs_f(at.x - local.x) + purr_abs_f(at.y - local.y) + purr_abs_f(at.z - local.z) > 0.5f;
            marked += purr_has_Marked(&world, loose);
            const purr_entity mover = listed(&world, world.Fleet.movers, k);
            moved += k % 8 >= 4 && purr_get_Mover(&world, mover).at.x > (float)(k % 29) * 3.5f + 0.5f;
        }
    }
    PURR_CHECK(docked > 200 && marked > 500 && moved > 2000);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&world);
}

static bool same_bits(const purr_float3 a, const purr_float3 b)
{
    return memcmp(&a.x, &b.x, sizeof a.x) == 0 && memcmp(&a.y, &b.y, sizeof a.y) == 0 && memcmp(&a.z, &b.z, sizeof a.z) == 0;
}

static purr_float4x4 matrix_of(const purr_world *w, const purr_entity e)
{
    const Transform t = purr_get_Transform(w, e);
    return purr_trs_f4x4(t.localPosition, purr_normalize_q(t.localRotation), t.localScale);
}

// What position is, bit for bit, against its definition worked out here with the engine's own arithmetic: the
// entity's localPosition where nothing above it holds a Transform, whether its archetype's entities can have a
// parent or never can, and else the product of the Transforms above it, root to leaf, applied to its
// localPosition, with no identity multiplied in. World.LocalToWorld's translation is the same bits.
PURR_TEST(position_roots_positions_are_the_chains)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.loose);
    PURR_REQUIRE(count == 600 && purr_list_count(world.Fleet.hulls) == count && purr_list_count(world.Fleet.turrets) == count);
    PURR_REQUIRE(purr_list_count(world.Fleet.boxes) == 120 && purr_list_count(world.Fleet.buoys) == 8);
    PURR_REQUIRE(purr_list_count(world.Fleet.skiffs) == 150);
    int signs = 0, docked = 0; // Roots whose position a multiply by the identity would change, and loose ones under a hull
    int berthed = 0;           // Skiffs no longer moored and still under the hull they were given while they were
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&world);
        for (int32_t k = 0; k < count; k++) {
            // A mover is never under anything
            const purr_entity mover = listed(&world, world.Fleet.movers, k);
            const purr_float3 at = purr_get_Mover(&world, mover).at, local = purr_get_Transform(&world, mover).localPosition;
            PURR_CHECK(same_bits(at, local));
            signs += !same_bits(purr_transform_f4x4(purr_identity_f4x4(), local), local);
            // A loose one can be, and is only while it's docked: one that isn't is as a mover is, and the odd
            // ones, which stay where they were made unless they're held, are where the mover made beside them is
            const purr_entity loose = listed(&world, world.Fleet.loose, k);
            const Loose l = purr_get_Loose(&world, loose);
            PURR_CHECK(same_bits(l.at, l.matrix));
            const bool docks = k % 8 >= 4 && k % 3 == 0;
            if (!docks) PURR_CHECK(same_bits(l.at, purr_get_Transform(&world, loose).localPosition));
            else docked += !same_bits(l.at, purr_get_Transform(&world, loose).localPosition);
            if (k % 8 < 4 && k % 5 != 0) PURR_CHECK(same_bits(l.at, at));
            // A turret under its hull, and under a towed hull's tug: the first Transform as it is, times the next
            const purr_entity hull = listed(&world, world.Fleet.hulls, k), turret = listed(&world, world.Fleet.turrets, k);
            const purr_float4x4 above = k % 6 == 5 ? purr_mul_f4x4(matrix_of(&world, listed(&world, world.Fleet.hulls, k - 1)), matrix_of(&world, hull))
                                                   : matrix_of(&world, hull);
            PURR_CHECK(same_bits(purr_get_Turret(&world, turret).at,
                                 purr_transform_f4x4(above, purr_get_Transform(&world, turret).localPosition)));
        }
        // A box has a parent, a shelf, and nothing above it holds a Transform
        for (int32_t k = 0; k < purr_list_count(world.Fleet.boxes); k++) {
            const purr_entity box = listed(&world, world.Fleet.boxes, k);
            const Crate crate = purr_get_Crate(&world, box);
            PURR_CHECK(same_bits(crate.at, purr_get_Transform(&world, box).localPosition) && same_bits(crate.at, crate.matrix));
        }
        // A buoy under its pier, under its mooring: every coordinate a zero with its sign set, which an identity
        // multiplied in before the mooring's Transform would lose
        for (int32_t k = 0; k < purr_list_count(world.Fleet.buoys); k++) {
            const purr_entity buoy = listed(&world, world.Fleet.buoys, k), pier = listed(&world, world.Fleet.piers, k);
            const purr_float4x4 mooring = matrix_of(&world, listed(&world, world.Fleet.moorings, k));
            const Buoy b = purr_get_Buoy(&world, buoy);
            const purr_float3 local = purr_get_Transform(&world, buoy).localPosition;
            PURR_CHECK(same_bits(b.at, purr_transform_f4x4(purr_mul_f4x4(mooring, matrix_of(&world, pier)), local)));
            PURR_CHECK(same_bits(b.at, b.matrix) && same_bits(b.at, purr_f3(-0.0f, -1.5f, -0.0f)));
            const purr_float4x4 lost = purr_mul_f4x4(purr_mul_f4x4(purr_identity_f4x4(), mooring), matrix_of(&world, pier));
            PURR_CHECK(!same_bits(b.at, purr_transform_f4x4(lost, local)));
        }
        // A skiff that isn't moored, through the property and through the World: the same bits, and not its
        // localPosition where it's still under the hull it was given while it was moored
        for (int32_t k = 0; k < purr_list_count(world.Fleet.skiffs); k++) {
            const purr_entity skiff = listed(&world, world.Fleet.skiffs, k);
            const Skiff s = purr_get_Skiff(&world, skiff);
            PURR_CHECK(same_bits(s.at, s.matrix));
            berthed += !purr_has_Moored(&world, skiff) && !same_bits(s.at, purr_get_Transform(&world, skiff).localPosition);
        }
    }
    PURR_CHECK(signs > 1000 && docked > 200 && berthed > 100);
    purr_world_free(&world);
}

PURR_TEST(position_roots_on_threads_are_one_threads)
{
    static purr_world one, eight, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &eight); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_bytes(&one, &eight));
    }
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick was worth threads
    PURR_CHECK(purr_world_hash(&eight) == HASH);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, and both go on as one; a
// snapshot taken between ticks is the world it was when the world has gone on, and run again it is that world
PURR_TEST(position_roots_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 5; i++) purr_world_tick_on(&world, &fake);
    const uint64_t hash = purr_world_hash(&world);

    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_bytes(&world, &back));

    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake);
    PURR_CHECK(purr_world_hash(&snapshot) == hash && same_bytes(&snapshot, &back));
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));

    // Rolled back to the snapshot and run again, on one thread: the same three ticks
    static purr_world again;
    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick(&again);
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world) && same_bytes(&again, &world));
    purr_world_free(&again);

    for (int i = 0; i < 4; i++) {
        purr_world_tick_on(&world, &fake);
        purr_world_tick(&later);
        PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));
    }
    PURR_CHECK(purr_world_hash(&world) == HASH); // TICKS ticks in all
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

#ifdef PURR_POSITION_ROOTS_THREADS
// On the platform's threads, where a system that didn't wait for the one that writes what it reads would read
// it half written: MoveHulls is one long task, and the turrets' systems would be done before it
PURR_TEST(position_roots_on_the_pool_are_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many, kept;
    for (int attempt = 0; attempt < 4; attempt++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(same_bytes(&one, &many));
        }
        PURR_CHECK(purr_world_hash(&many) == HASH);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif
