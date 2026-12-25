// A system that asks its World what is above the entity it runs for (world.ParentToWorld(this), world.Parent(this))
// and changes that entity's Transform waits for the systems that write the Transforms above its entities and for no
// others, and its rows go on threads where none of its entities can be above another (position_own.purr). The world
// is the one the compiler made before it knew any of that, when each such system ran on one thread after every
// writer of a Transform: HASH and MIDWAY are that compiler's, on one thread. On threads it is one thread's, tick by
// tick, in its hash, its bytes and its deltas, and what each entity read is what was above it as the systems it
// waited for left it.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_POSITION_OWN_THREADS
#include "purr/platform.h"
#endif

#define TICKS 12

// The world's hash once 7 and TICKS ticks have run, on every platform: what the compiler gave before the rule
#define MIDWAY UINT64_C(0xec529163385c814e)
#define HASH UINT64_C(0x1bb1bf43499cd3a6)

// A pool that's one thread saying it has eight, or two: a round runs its work as thread 1 first, which takes every
// task there is, and then as the caller's.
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

// Where what is under an entity starts: the last column of its matrix, as world.ParentToWorld of one under it has it
static purr_float3 place_of(const purr_world *w, const purr_entity e)
{
    const purr_float4x4 m = matrix_of(w, e);
    return (purr_float3){m.c3.x, m.c3.y, m.c3.z};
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

// What every entity read above it is the Transforms there as the tick left them: the systems that write those had
// run. Bit for bit, with the engine's own arithmetic. Run on `jobs` (NULL: one thread).
static void reads_hold(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.hulls);
    PURR_REQUIRE(count == 320 && purr_list_count(world.Fleet.gunners) == count && purr_list_count(world.Fleet.tags) == count);
    PURR_REQUIRE(purr_list_count(world.Fleet.riders) == 80 && purr_list_count(world.Fleet.piers) == 20);
    PURR_REQUIRE(purr_list_count(world.Fleet.walkers) == count && purr_list_count(world.Fleet.links) == 240);
    PURR_REQUIRE(purr_list_count(world.Fleet.trucks) == 80 && purr_list_count(world.Fleet.cabs) == 80);
    const purr_float3 nowhere = {0};
    int hulls_moved = 0, under_hull = 0, under_tether = 0, loose = 0, armed = 0, held = 0, let_go = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_float3 before[4];
        for (int32_t k = 0; k < 4; k++) before[k] = purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition;
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        for (int32_t k = 0; k < 4; k++) hulls_moved += !same_bits(before[k], purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition);
        for (int32_t k = 0; k < count; k++) {
            // A gunner under its hull, which had moved
            const purr_entity hull = listed(&world, world.Fleet.hulls, k), gunner = listed(&world, world.Fleet.gunners, k);
            PURR_CHECK(same_bits(purr_get_Gunner(&world, gunner).above, place_of(&world, hull)));
            // A walker under nothing: the identity, by which a point is multiplied all the same (a zero's sign)
            const purr_entity walker = listed(&world, world.Fleet.walkers, k);
            const purr_float3 local = purr_get_Transform(&world, walker).localPosition;
            PURR_CHECK(same_bits(purr_get_Walker(&world, walker).at, purr_transform_f4x4(purr_identity_f4x4(), local)));
            // A tag under its hull, until half are let go: the link as the tick found it
            const purr_entity tag = listed(&world, world.Fleet.tags, k);
            const bool gone = k % 2 == 0 && tick > 6;
            PURR_CHECK(purr_entity_equal(purr_get_Tag(&world, tag).up, gone ? (purr_entity){0} : hull));
            // ...and where it was when Place's row began, through its own Transform as the table had it: the row's
            // change (an eighth along x, which no rounding touches here) was written when the row ended
            Transform found = purr_get_Transform(&world, tag);
            found.localPosition.x -= 0.125f;
            const purr_float4x4 own = purr_trs_f4x4(found.localPosition, purr_normalize_q(found.localRotation), found.localScale);
            const purr_float4x4 whole = gone ? own : purr_mul_f4x4(matrix_of(&world, hull), own);
            PURR_CHECK(same_bits(purr_get_Tag(&world, tag).at, (purr_float3){whole.c3.x, whole.c3.y, whole.c3.z}));
            held += !gone;
            let_go += gone;
            // A drone, launched while the match ran: under its hull, then armed, another archetype's with the same
            // parent, then under its tether or under nothing
            const int kind = drone_under(k, tick);
            if (kind == NOT_YET) continue;
            const purr_entity drone = purr_get_Hull(&world, hull).drone;
            PURR_REQUIRE(purr_has_Drone(&world, drone));
            const Drone d = purr_get_Drone(&world, drone);
            armed += purr_has_Armed(&world, drone);
            if (kind == UNDER_HULL) {
                PURR_CHECK(same_bits(d.above, place_of(&world, hull)) && purr_entity_equal(d.up, hull));
                under_hull++;
            } else if (kind == UNDER_TETHER) {
                PURR_REQUIRE(purr_has_Tether(&world, d.tether));
                PURR_CHECK(same_bits(d.above, place_of(&world, d.tether)) && purr_entity_equal(d.up, d.tether));
                PURR_CHECK(!same_bits(d.above, place_of(&world, hull)));
                under_tether++;
            } else {
                PURR_CHECK(same_bits(d.above, nowhere) && purr_entity_is_null(d.up));
                PURR_CHECK(same_bits(d.at, purr_get_Transform(&world, drone).localPosition));
                loose++;
            }
        }
        // A rider under its pier, whose Transform nothing writes
        for (int32_t k = 0; k < purr_list_count(world.Fleet.riders); k++) {
            const purr_entity rider = listed(&world, world.Fleet.riders, k), pier = listed(&world, world.Fleet.piers, k / 4);
            PURR_CHECK(same_bits(purr_get_Rider(&world, rider).above, place_of(&world, pier)));
        }
        if (tick == 6) PURR_CHECK(purr_world_hash(&world) == MIDWAY);
        if (tick == 6 && purr_world_hash(&world) != MIDWAY) printf("    midway the world's hash is 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    }
    // What the match is made of got used: hulls moved under what reads them, and every kind of link was there
    PURR_CHECK(hulls_moved == 4 * TICKS && under_hull > 500 && under_tether > 50 && loose > 10 && armed > 300);
    PURR_CHECK(held == 3040 && let_go == 800);
    int pinged = 0;
    for (int32_t k = 0; k < count; k++) {
        pinged += purr_get_Walker(&world, listed(&world, world.Fleet.walkers, k)).pings > 0;
        pinged += purr_get_Gunner(&world, listed(&world, world.Fleet.gunners, k)).pings > 0;
    }
    PURR_CHECK(pinged == 2 * count);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    if (purr_world_hash(&world) != HASH) printf("    the world's hash is 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    purr_world_free(&world);
}

PURR_TEST(position_own_reads_are_what_is_above)
{
    reads_hold(NULL);
}

PURR_TEST(position_own_reads_are_what_is_above_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    reads_hold(&fake);
}

// Pools of two and of eight: the world of each, tick by tick, is one thread's
PURR_TEST(position_own_on_threads_are_one_threads)
{
    static purr_world one, two, eight, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&two, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs pair = {.threads = 2u, .run = second_first};
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &eight); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&two, &pair);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight) && purr_world_hash(&one) == purr_world_hash(&two));
        PURR_CHECK(same_bytes(&one, &eight) && same_bytes(&one, &two));
        if (i == 6) PURR_CHECK(purr_world_hash(&one) == MIDWAY);
    }
    PURR_CHECK(rounds >= 2u * (uint32_t)TICKS); // Every tick was worth threads, to both
    PURR_CHECK(purr_world_hash(&eight) == HASH && purr_world_hash(&two) == HASH && purr_world_hash(&one) == HASH);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&two);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, and both go on as one: the links
// the systems' schedule goes by are this build's own, and a world of its own is taken. A snapshot taken between
// ticks is the world it was when the world has gone on, and run again it is that world: a rollback
PURR_TEST(position_own_pack_delta_and_rollback_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 7; i++) purr_world_tick_on(&world, &fake); // Drones are launched, some are armed, tags are let go
    const uint64_t hash = purr_world_hash(&world);
    PURR_CHECK(hash == MIDWAY);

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

    // Rolled back to the snapshot and run again, on one thread and on threads: the same three ticks
    static purr_world again;
    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick(&again);
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world) && same_bytes(&again, &world));
    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&again, &fake);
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

#ifdef PURR_POSITION_OWN_THREADS
// On the platform's threads, where a system that didn't wait for the one that writes what it reads would read
// it half written: MoveHulls' rows are long, and the systems that read the hulls' Transforms would be done first
PURR_TEST(position_own_on_the_pool_are_one_threads)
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

// ...and what each entity read there is what the tick left above it, as on one thread
PURR_TEST(position_own_reads_are_what_is_above_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) return;
    reads_hold(pool);
}
#endif
