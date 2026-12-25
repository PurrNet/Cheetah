// A system that reads and sets Transform.position of its own entities waits for the systems that write the
// Transforms above them, and for no others, and its rows go on threads where none of its entities can be above
// another (position_above.purr): the world on threads is one thread's, tick by tick, in its hash, its bytes and
// its deltas, and what each entity read is the Transforms above it as the systems it waited for left them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_POSITION_ABOVE_THREADS
#include "purr/platform.h"
#endif

#define TICKS 12

// The world's hash once TICKS ticks have run, on every platform
#define HASH UINT64_C(0xe08e54eda3eb8660)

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

static bool same_bits(const purr_float3 a, const purr_float3 b)
{
    return memcmp(&a.x, &b.x, sizeof a.x) == 0 && memcmp(&a.y, &b.y, sizeof a.y) == 0 && memcmp(&a.z, &b.z, sizeof a.z) == 0;
}

static purr_float4x4 matrix_of(const purr_world *w, const purr_entity e)
{
    const Transform t = purr_get_Transform(w, e);
    return purr_trs_f4x4(t.localPosition, purr_normalize_q(t.localRotation), t.localScale);
}

// Where an entity under `above` is, as position works it out
static purr_float3 under(const purr_world *w, const purr_float4x4 above, const purr_entity e)
{
    return purr_transform_f4x4(above, purr_get_Transform(w, e).localPosition);
}

// What a drone is under while a tick runs: its hull, the tether it spawned, or nothing. As Launch, Hitch and the
// tick's end make it: a link given in tick t is there from tick t + 1 on
enum { NOT_YET, UNDER_HULL, UNDER_TETHER, LOOSE };

static int drone_under(const int32_t hull, const int tick)
{
    if (hull % 3 != 0 || tick <= 2 + hull % 4) return NOT_YET;
    if (hull % 9 == 3 && tick >= 11) return LOOSE;
    if (hull % 6 == 0 && tick >= 10) return UNDER_TETHER;
    return UNDER_HULL;
}

// What every entity read of its position, and so what it set, is the Transforms above it as the tick left them,
// root to leaf, applied to its localPosition: the systems that write those Transforms had run. Bit for bit, with
// the engine's own arithmetic. Run on `jobs` (NULL: one thread).
static void chains_hold(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.hulls);
    PURR_REQUIRE(count == 320 && purr_list_count(world.Fleet.turrets) == count && purr_list_count(world.Fleet.barrels) == count);
    PURR_REQUIRE(purr_list_count(world.Fleet.boats) == 80 && purr_list_count(world.Fleet.piers) == 20);
    PURR_REQUIRE(purr_list_count(world.Fleet.links) == 240);
    int hulls_moved = 0, under_hull = 0, under_tether = 0, loose = 0, armed = 0, links_after = 0, links_before = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_float3 before[4];
        for (int32_t k = 0; k < 4; k++) before[k] = purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition;
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        for (int32_t k = 0; k < 4; k++) hulls_moved += !same_bits(before[k], purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition);
        for (int32_t k = 0; k < count; k++) {
            // A turret under its hull, and a barrel under its mount under its hull
            const purr_entity hull = listed(&world, world.Fleet.hulls, k), turret = listed(&world, world.Fleet.turrets, k);
            const purr_entity mount = listed(&world, world.Fleet.mounts, k), barrel = listed(&world, world.Fleet.barrels, k);
            const purr_float4x4 above = matrix_of(&world, hull);
            PURR_CHECK(same_bits(purr_get_Turret(&world, turret).at, under(&world, above, turret)));
            PURR_CHECK(same_bits(purr_get_Barrel(&world, barrel).at, under(&world, purr_mul_f4x4(above, matrix_of(&world, mount)), barrel)));
            // A drone, launched while the match ran: under its hull, then armed, another archetype's with the same
            // parent, then under its tether or under nothing
            const int kind = drone_under(k, tick);
            if (kind == NOT_YET) continue;
            const purr_entity drone = purr_get_Hull(&world, hull).drone;
            PURR_REQUIRE(purr_has_Drone(&world, drone));
            const Drone d = purr_get_Drone(&world, drone);
            armed += purr_has_Armed(&world, drone);
            if (kind == UNDER_HULL) {
                PURR_CHECK(same_bits(d.at, under(&world, above, drone)));
                under_hull++;
            } else if (kind == UNDER_TETHER) {
                PURR_REQUIRE(purr_has_Tether(&world, d.tether));
                PURR_CHECK(same_bits(d.at, under(&world, matrix_of(&world, d.tether), drone)));
                PURR_CHECK(!same_bits(d.at, under(&world, above, drone)));
                under_tether++;
            } else {
                PURR_CHECK(same_bits(d.at, purr_get_Transform(&world, drone).localPosition));
                loose++;
            }
        }
        // A boat under its pier, whose Transform nothing writes
        for (int32_t k = 0; k < purr_list_count(world.Fleet.boats); k++) {
            const purr_entity boat = listed(&world, world.Fleet.boats, k), pier = listed(&world, world.Fleet.piers, k / 4);
            PURR_CHECK(same_bits(purr_get_Boat(&world, boat).at, under(&world, matrix_of(&world, pier), boat)));
        }
        // A link under the links before it: a root is where its Transform says, and one under it read the links
        // above it as its system had left them when its turn came, which the same system writes. One thread goes
        // through them in their entities' order, so some read their parent as this tick left it and some as the
        // last did: the same ones however many threads there are (the hash), and never all of either
        purr_float4x4 chain = purr_identity_f4x4();
        for (int32_t k = 0; k < purr_list_count(world.Fleet.links); k++) {
            const purr_entity link = listed(&world, world.Fleet.links, k);
            const purr_float3 at = purr_get_Link(&world, link).at;
            if (k % 4 == 0) PURR_CHECK(same_bits(at, purr_get_Transform(&world, link).localPosition));
            else if (same_bits(at, under(&world, chain, link))) links_after++;
            else links_before++;
            chain = k % 4 == 0 ? matrix_of(&world, link) : purr_mul_f4x4(chain, matrix_of(&world, link));
        }
    }
    // What the match is made of got used: hulls moved under what reads them, and every kind of link was there
    PURR_CHECK(hulls_moved == 4 * TICKS && under_hull > 500 && under_tether > 50 && loose > 10 && armed > 300);
    PURR_CHECK(links_after > 100 && links_before > 100);    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&world);
}

PURR_TEST(position_above_positions_are_the_chains)
{
    chains_hold(NULL);
}

PURR_TEST(position_above_positions_are_the_chains_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    chains_hold(&fake);
}

PURR_TEST(position_above_on_threads_are_one_threads)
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

// A world's bytes, and a delta from a snapshot of it, give the same world back, and both go on as one: the links
// the systems' schedule goes by are this build's own, and a world of its own is taken. A snapshot taken between
// ticks is the world it was when the world has gone on, and run again it is that world
PURR_TEST(position_above_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 7; i++) purr_world_tick_on(&world, &fake); // Drones are launched, and some are armed
    const uint64_t hash = purr_world_hash(&world);

    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_bytes(&world, &back));

    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake); // ...and some go under their tethers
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

    for (int i = 0; i < 2; i++) {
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

#ifdef PURR_POSITION_ABOVE_THREADS
// On the platform's threads, where a system that didn't wait for the one that writes what it reads would read
// it half written: MoveHulls' rows are long, and the systems that read the hulls' Transforms would be done first
PURR_TEST(position_above_on_the_pool_are_one_threads)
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

// ...and what each entity read there is the chain the tick left, as on one thread
PURR_TEST(position_above_positions_are_the_chains_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) return;
    chains_hold(pool);
}
#endif
