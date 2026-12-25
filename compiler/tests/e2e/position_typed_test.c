// A system that asks where another entity is through a reference that says what the entity has
// (world.LocalToWorld(target) and world.ParentToWorld(target) through an Entity<Enemy>) waits for the systems that
// write Transform of the enemies and of what can be above them, and for no others; and one that changes its own
// Transform by it has its rows on threads where none of them is an entity it reads (position_typed.purr). The world
// is the one the compiler made before it knew any of that, when each such system ran on one thread after every
// writer of a Transform: HASH and MIDWAY are that compiler's, on one thread. On threads it is one thread's, tick by
// tick, in its hash, its bytes and its deltas, and what each entity read is what was there as the systems it waited
// for left it. And a row that moves what is above its entity between two reads of where it is finds it moved.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_POSITION_TYPED_THREADS
#include "purr/platform.h"
#endif

#define TICKS 10
#define COUNT 320

// The world's hash once 6 and TICKS ticks have run, on every platform: what the compiler gave before the rule
#define MIDWAY UINT64_C(0x2c3901e75f87a109)
#define HASH UINT64_C(0x06878a899992ff00)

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

static purr_float4x4 matrix_from(const Transform t)
{
    return purr_trs_f4x4(t.localPosition, purr_normalize_q(t.localRotation), t.localScale);
}

static purr_float4x4 matrix_of(const purr_world *w, const purr_entity e)
{
    return matrix_from(purr_get_Transform(w, e));
}

static purr_float3 start_of(const purr_float4x4 m)
{
    return (purr_float3){m.c3.x, m.c3.y, m.c3.z};
}

// What every tower and hunter read of its target is the Transforms there as the tick left them: the systems that
// write those had run. Bit for bit, with the engine's own arithmetic. Run on `jobs` (NULL: one thread).
static void reads_hold(const purr_jobs *jobs)
{
    static purr_world world;
    static bool was[COUNT];
    purr_world_init(&world, 1.0f);
    PURR_REQUIRE(purr_list_count(world.Field.carriers) == COUNT && purr_list_count(world.Field.enemies) == COUNT);
    PURR_REQUIRE(purr_list_count(world.Field.towers) == COUNT && purr_list_count(world.Field.hunters) == COUNT);
    PURR_REQUIRE(purr_list_count(world.Field.branches) == COUNT / 4 && purr_list_count(world.Field.leaves) == COUNT / 4);
    const purr_float3 nowhere = {0};
    int carriers_moved = 0, under = 0, under_late = 0, loose = 0, none = 0, just_gone = 0, nudged = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_float3 before[4];
        for (int32_t k = 0; k < 4; k++) before[k] = purr_get_Transform(&world, listed(&world, world.Field.carriers, k)).localPosition;
        // What a reference to each enemy finds while the tick runs: an enemy, or nothing
        for (int32_t k = 0; k < COUNT; k++) {
            const purr_entity enemy = listed(&world, world.Field.enemies, k);
            was[k] = purr_entity_alive(&world.entities, enemy) && purr_has_Enemy(&world, enemy);
        }
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        for (int32_t k = 0; k < 4; k++) carriers_moved += !same_bits(before[k], purr_get_Transform(&world, listed(&world, world.Field.carriers, k)).localPosition);
        for (int32_t k = 0; k < COUNT; k++) {
            const purr_entity carrier = listed(&world, world.Field.carriers, k), enemy = listed(&world, world.Field.enemies, k);
            const Tower tower = purr_get_Tower(&world, listed(&world, world.Field.towers, k));
            const purr_entity hunter_entity = listed(&world, world.Field.hunters, k);
            const Hunter hunter = purr_get_Hunter(&world, hunter_entity);
            // A hunter is under nothing: where it is, read after it was set, is its localPosition
            PURR_CHECK(same_bits(hunter.at, purr_get_Transform(&world, hunter_entity).localPosition));
            if (!was[k]) { // No enemy any more, or no entity: the reference reads nothing
                PURR_CHECK(same_bits(tower.at, nowhere) && same_bits(tower.above, nowhere) && purr_entity_is_null(tower.up));
                PURR_CHECK(same_bits(hunter.saw, nowhere));
                none++;
                continue;
            }
            if (!purr_entity_alive(&world.entities, enemy)) { // Destroyed at this tick's end: read while it ran
                just_gone++;
                continue;
            }
            // The link as the tick found it: under its carrier, or under nothing
            PURR_CHECK(purr_entity_is_null(tower.up) || purr_entity_equal(tower.up, carrier));
            const purr_float4x4 own = matrix_of(&world, enemy);
            if (purr_entity_is_null(tower.up)) {
                PURR_CHECK(same_bits(tower.at, start_of(own)) && same_bits(tower.above, nowhere));
                PURR_CHECK(same_bits(hunter.saw, start_of(own)));
                loose++;
            } else {
                const purr_float4x4 above = matrix_of(&world, carrier);
                PURR_CHECK(same_bits(tower.at, start_of(purr_mul_f4x4(above, own))) && same_bits(tower.above, start_of(above)));
                PURR_CHECK(same_bits(hunter.saw, start_of(purr_mul_f4x4(above, own))));
                under++;
                under_late += k % 2 != 0;
            }
        }
        // A leaf found its branch where it was, moved it, and found it moved
        for (int32_t k = 0; k < COUNT / 4; k++) {
            const Leaf leaf = purr_get_Leaf(&world, listed(&world, world.Field.leaves, k));
            Transform branch = purr_get_Transform(&world, listed(&world, world.Field.branches, k));
            PURR_CHECK(same_bits(leaf.after, purr_transform_f4x4(matrix_from(branch), leaf.local)));
            branch.localPosition.x -= 1.0f;
            branch.localPosition.z -= 0.5f;
            PURR_CHECK(same_bits(leaf.before, purr_transform_f4x4(matrix_from(branch), leaf.local)));
            nudged += !same_bits(leaf.before, leaf.after);
        }
        if (tick == 5) PURR_CHECK(purr_world_hash(&world) == MIDWAY);
        if (tick == 5 && purr_world_hash(&world) != MIDWAY) printf("    midway the world's hash is 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    }
    // What the match is made of got used: carriers moved under what reads them, links were made while it ran, and
    // references came to read nothing both ways
    PURR_CHECK(carriers_moved == 4 * TICKS && under > 1500 && under_late > 200 && loose > 800 && none > 200 && just_gone == 32);
    PURR_CHECK(nudged == COUNT / 4 * TICKS);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    if (purr_world_hash(&world) != HASH) printf("    the world's hash is 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    purr_world_free(&world);
}

PURR_TEST(position_typed_reads_are_what_is_there)
{
    reads_hold(NULL);
}

PURR_TEST(position_typed_reads_are_what_is_there_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    reads_hold(&fake);
}

// Pools of two and of eight: the world of each, tick by tick, is one thread's
PURR_TEST(position_typed_on_threads_are_one_threads)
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
        if (i == 5) PURR_CHECK(purr_world_hash(&one) == MIDWAY);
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
// the systems' schedule goes by are this build's own, and a world of its own is taken, with the links made and the
// enemies gone since the snapshot
PURR_TEST(position_typed_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake);

    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));

    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &fake); // Enemies go under carriers, stop being enemies, are destroyed
    PURR_CHECK(purr_world_hash(&world) == MIDWAY);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));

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

#ifdef PURR_POSITION_TYPED_THREADS
// On the platform's threads, where a system that didn't wait for the one that writes what it reads would read it
// half written: the carriers' and the enemies' rows are long, and the systems that read them would be done first
PURR_TEST(position_typed_on_the_pool_are_one_threads)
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

// ...and what each read there is what the tick left, as on one thread
PURR_TEST(position_typed_reads_are_what_is_there_on_the_pool)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) return;
    reads_hold(pool);
}
#endif
