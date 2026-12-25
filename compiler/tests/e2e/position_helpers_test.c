// Transform.position in functions and a method that a system hands its own Transform (position_helpers.purr): the
// system waits for the writers of the Transforms above its entities and for no others, splits where none of its
// own is above another, and where none is ever under a Transform calls the functions' root forms. The world on
// threads is one thread's, tick by tick, in its hash and its bytes, and what each entity read through the
// functions is the Transforms above it as the systems it waited for left them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_POSITION_HELPERS_THREADS
#include "purr/platform.h"
#endif

#define TICKS 10

// The world's hash once TICKS ticks have run, on every platform
#define HASH UINT64_C(0x259deb68d230abb8)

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

// What every entity read of its position through the functions, and so what it set, is the Transforms above it as
// the tick left them, applied to its localPosition, or that localPosition itself where nothing is above it. Bit
// for bit, with the engine's own arithmetic. Run on `jobs` (NULL: one thread).
static void chains_hold(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.hulls);
    PURR_REQUIRE(count == 320 && purr_list_count(world.Fleet.turrets) == count && purr_list_count(world.Fleet.buoys) == count);
    PURR_REQUIRE(purr_list_count(world.Fleet.scouts) == count && purr_list_count(world.Fleet.links) == 240);
    PURR_REQUIRE(purr_list_count(world.Fleet.guns) == 640 && purr_list_count(world.Fleet.marks) == 16);
    int hulls_moved = 0, refused = 0, stepped = 0, still = 0, zeros = 0, links_after = 0, links_before = 0, moved_since = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_float3 before[4], flagged_before[8];
        for (int32_t k = 0; k < 4; k++) before[k] = purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition;
        for (int32_t k = 0; k < 8; k++) flagged_before[k] = purr_get_Transform(&world, listed(&world, world.Fleet.turrets, k * 40)).localPosition;
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        for (int32_t k = 0; k < 4; k++) hulls_moved += !same_bits(before[k], purr_get_Transform(&world, listed(&world, world.Fleet.hulls, k)).localPosition);
        for (int32_t k = 0; k < count; k++) {
            // A turret under its hull, through Step and Settled
            const purr_entity hull = listed(&world, world.Fleet.hulls, k), turret = listed(&world, world.Fleet.turrets, k);
            const purr_float4x4 above = matrix_of(&world, hull);
            PURR_CHECK(same_bits(purr_get_Turret(&world, turret).at, under(&world, above, turret)));
            // A buoy, never under anything: what the functions and the method read is its localPosition, signed
            // zeros and all; a write past the floats' range was refused, and the others were made
            const purr_entity buoy = listed(&world, world.Fleet.buoys, k);
            const Buoy b = purr_get_Buoy(&world, buoy);
            const purr_float3 place = purr_get_Transform(&world, buoy).localPosition;
            PURR_CHECK(same_bits(b.at, purr_add_f3(place, (purr_float3){0.0f, 0.0f, 0.0f}))); // (Lifted adds its `by`)
            PURR_CHECK(same_bits(b.seen, place));
            if (k % 7 == 3) {
                PURR_CHECK(same_bits(b.kept, place));
                refused++;
            } else if (k % 4 > 1) {
                PURR_CHECK(!same_bits(b.kept, place));
                stepped++;
            } else {
                PURR_CHECK(same_bits(b.kept, place));
                still++;
            }
            const float zero = -0.0f;
            zeros += memcmp(&place.x, &zero, sizeof zero) == 0;
            // A scout: its own place through a function, and its hull's through the World, which MoveHulls wrote
            const purr_entity scout = listed(&world, world.Fleet.scouts, k);
            const Scout s = purr_get_Scout(&world, scout);
            PURR_CHECK(same_bits(s.at, purr_get_Transform(&world, scout).localPosition));
            PURR_CHECK(same_bits(s.saw, purr_transform_f4x4(above, (purr_float3){0.0f, 0.0f, 0.0f})));
            // ...and a flagged turret's through a query's row, handed to the function and to a method of the scout:
            // the turret's position, under its hull, where the scout's own is its localPosition
            const int32_t flagged = k % 8 * 40;
            const purr_float3 spotted = under(&world, matrix_of(&world, listed(&world, world.Fleet.hulls, flagged)),
                                              listed(&world, world.Fleet.turrets, flagged));
            PURR_CHECK(same_bits(s.spotted, spotted));
            PURR_CHECK(same_bits(s.sighted, spotted));
            // ...and the same turret's row as the tick started: where it was then in its hull, under the hull as
            // it is now
            PURR_CHECK(same_bits(s.recalled, purr_transform_f4x4(matrix_of(&world, listed(&world, world.Fleet.hulls, flagged)),
                                                                 flagged_before[k % 8])));
            moved_since += !same_bits(s.recalled, spotted);
        }
        // A link under the links before it, through Step and Where: as in position_above, some read their parent as
        // this tick left it and some as the last did, the same ones however many threads there are
        purr_float4x4 chain = purr_identity_f4x4();
        for (int32_t k = 0; k < purr_list_count(world.Fleet.links); k++) {
            const purr_entity link = listed(&world, world.Fleet.links, k);
            const purr_float3 at = purr_get_Link(&world, link).at;
            if (k % 4 == 0) PURR_CHECK(same_bits(at, purr_get_Transform(&world, link).localPosition));
            else if (same_bits(at, under(&world, chain, link))) links_after++;
            else links_before++;
            chain = k % 4 == 0 ? matrix_of(&world, link) : purr_mul_f4x4(chain, matrix_of(&world, link));
        }
        // A mark: the last gun that names it wrote it last, with the gun's own place, as its rows in order do
        for (int32_t k = 0; k < 16; k++) {
            const Mark m = purr_get_Mark(&world, listed(&world, world.Fleet.marks, k));
            const int32_t last = 639 - (639 - k) % 16;
            PURR_CHECK(m.by == last && m.hits > 0);
            PURR_CHECK(same_bits(m.last, purr_get_Transform(&world, listed(&world, world.Fleet.guns, last)).localPosition));
        }
    }
    // What the match is made of got used
    PURR_CHECK(hulls_moved == 4 * TICKS && refused > 400 && stepped > 1000 && still > 1000 && zeros > 500);
    PURR_CHECK(links_after > 100 && links_before > 100 && moved_since > 1000);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&world);
}

PURR_TEST(position_helpers_positions_are_the_chains)
{
    chains_hold(NULL);
}

PURR_TEST(position_helpers_positions_are_the_chains_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    chains_hold(&fake);
}

PURR_TEST(position_helpers_on_threads_are_one_threads)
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

// A world's bytes give the same world back, and it goes on as the one it was taken from: no entity of the
// functions' root forms is under a Transform in a world of this build, and its own world is taken
PURR_TEST(position_helpers_bytes_give_the_world_back)
{
    static purr_world world, back;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 6; i++) purr_world_tick_on(&world, &fake);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));
    for (int i = 6; i < TICKS; i++) {
        purr_world_tick_on(&world, &fake);
        purr_world_tick(&back);
        PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));
    }
    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&back);
    purr_world_free(&world);
}

#ifdef PURR_POSITION_HELPERS_THREADS
// On the platform's threads, where a system that didn't wait for the one that writes what it reads would read
// it half written: MoveHulls' rows are long, and the turrets' would be done first
PURR_TEST(position_helpers_on_the_pool_are_one_threads)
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
PURR_TEST(position_helpers_positions_are_the_chains_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    chains_hold(pool);
}
#endif
