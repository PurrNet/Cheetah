// A run of a system's rows keeps the links' view and what is above the parent it last walked up to, and the rows of
// an archetype nothing puts under a Transform are run by the system's root form (position_kept.purr). None of it
// changes a bit: each crate and node recorded what its row read and left, and the test works the same out from the
// world with the engine's own arithmetic, as position's accessors are written. On threads the world is one
// thread's, tick by tick.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#define TICKS 6
#define CARTS 96
#define PER_CART 24
#define NODES 60
#define PALLETED 24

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

static bool finite3(const purr_float3 v)
{
    return purr_abs_f(v.x) <= 3.4028234663852886e38f && purr_abs_f(v.y) <= 3.4028234663852886e38f && purr_abs_f(v.z) <= 3.4028234663852886e38f;
}

static purr_float4x4 matrix_of(const Transform t)
{
    return purr_trs_f4x4(t.localPosition, purr_normalize_q(t.localRotation), t.localScale);
}

static bool is_identity(const purr_float4x4 m)
{
    return m.c0.x == 1 && m.c0.y == 0 && m.c0.z == 0 && m.c1.x == 0 && m.c1.y == 1 && m.c1.z == 0
        && m.c2.x == 0 && m.c2.y == 0 && m.c2.z == 1 && m.c3.x == 0 && m.c3.y == 0 && m.c3.z == 0;
}

// What setting position to `value` leaves of a localPosition `local`, under a parent whose matrix is `above`: as
// Transform.position's setter is written
static purr_float3 set_under(const purr_float4x4 above, const purr_float3 local, const purr_float3 value)
{
    if (!finite3(value)) return local;
    if (is_identity(above)) return value;
    if (purr_determinant_f4x4(above) == 0.0f) return local;
    const purr_float3 candidate = purr_transform_f4x4(purr_inverse_f4x4(above), value);
    return finite3(candidate) ? candidate : local;
}

static purr_float3 step_of(const int32_t id)
{
    return (purr_float3){0.25f, 0.0f, 0.125f * (float)(1 + id % 3)};
}

// Every crate read where it was through its cart as MoveCarts left it, set a step from there through the same
// matrix, and read that back; a loose crate's is its localPosition each time; and each node read its parent as the
// rows before its own had left it, and set a step from there through that. Run on `jobs` (NULL: one thread).
static void rows_hold(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    PURR_REQUIRE(purr_list_count(world.Yard.carts) == CARTS && purr_list_count(world.Yard.crates) == CARTS * PER_CART);
    PURR_REQUIRE(purr_list_count(world.Yard.loose) == CARTS && purr_list_count(world.Yard.nodes) == NODES);
    PURR_REQUIRE(purr_list_count(world.Yard.palleted) == PALLETED);
    static purr_float3 before[CARTS * PER_CART], loose_before[CARTS], palleted_before[PALLETED];
    static Transform nodes_before[NODES];
    int moved = 0, still = 0, flat = 0, plain = 0, carts_moved = 0, signed_zeros = 0, swayed = 0;
    const float negative = -0.0f;
    for (int tick = 0; tick < TICKS; tick++) {
        for (int32_t k = 0; k < CARTS * PER_CART; k++) before[k] = purr_get_Transform(&world, listed(&world, world.Yard.crates, k)).localPosition;
        for (int32_t k = 0; k < CARTS; k++) loose_before[k] = purr_get_Transform(&world, listed(&world, world.Yard.loose, k)).localPosition;
        for (int32_t k = 0; k < PALLETED; k++) palleted_before[k] = purr_get_Transform(&world, listed(&world, world.Yard.palleted, k)).localPosition;
        for (int32_t k = 0; k < NODES; k++) nodes_before[k] = purr_get_Transform(&world, listed(&world, world.Yard.nodes, k));
        const purr_float3 cart_before = purr_get_Transform(&world, listed(&world, world.Yard.carts, 1)).localPosition;
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        carts_moved += !same_bits(cart_before, purr_get_Transform(&world, listed(&world, world.Yard.carts, 1)).localPosition);
        for (int32_t k = 0; k < CARTS * PER_CART; k++) {
            const purr_entity crate = listed(&world, world.Yard.crates, k), cart = listed(&world, world.Yard.carts, k / PER_CART);
            const purr_float4x4 above = matrix_of(purr_get_Transform(&world, cart));
            const Crate c = purr_get_Crate(&world, crate);
            PURR_REQUIRE(c.id == k);
            PURR_CHECK(same_bits(c.at, purr_transform_f4x4(above, before[k])));
            const purr_float3 left = set_under(above, before[k], purr_add_f3(c.at, step_of(c.id)));
            PURR_CHECK(same_bits(purr_get_Transform(&world, crate).localPosition, left));
            PURR_CHECK(same_bits(c.put, purr_transform_f4x4(above, left)));
            moved += !same_bits(left, before[k]);
            still += same_bits(left, before[k]);
            flat += purr_determinant_f4x4(above) == 0.0f;
            plain += is_identity(above);
        }
        for (int32_t k = 0; k < CARTS; k++) {
            const purr_entity crate = listed(&world, world.Yard.loose, k);
            const Crate c = purr_get_Crate(&world, crate);
            PURR_CHECK(same_bits(c.at, loose_before[k]));
            const purr_float3 left = purr_add_f3(c.at, step_of(c.id));
            PURR_CHECK(same_bits(purr_get_Transform(&world, crate).localPosition, left) && same_bits(c.put, left));
        }
        // A crate under a pallet has a parent and nothing above it with a Transform: it read its localPosition, a
        // zero's sign with it (in the first tick two of the three are -0), and was set to what it was given
        for (int32_t k = 0; k < PALLETED; k++) {
            const purr_entity crate = listed(&world, world.Yard.palleted, k);
            const Crate c = purr_get_Crate(&world, crate);
            signed_zeros += memcmp(&palleted_before[k].z, &negative, sizeof negative) == 0;
            PURR_CHECK(same_bits(c.at, palleted_before[k]));
            const purr_float3 left = purr_add_f3(c.at, step_of(c.id));
            PURR_CHECK(same_bits(purr_get_Transform(&world, crate).localPosition, left) && same_bits(c.put, left));
        }
        // The nodes, in the order their rows ran, which is their keys': the first of three under a parent that
        // hadn't moved yet, the parent under nothing, the last under the parent where its own row had just left it
        for (int32_t k = 0; k < NODES; k += 3) {
            const purr_entity first = listed(&world, world.Yard.nodes, k), middle = listed(&world, world.Yard.nodes, k + 1);
            const purr_entity final = listed(&world, world.Yard.nodes, k + 2);
            PURR_REQUIRE(purr_entity_compare(first, middle) < 0 && purr_entity_compare(middle, final) < 0);
            Transform parent = nodes_before[k + 1];
            const purr_float3 sway = {0.5f, 0.0f, 0.25f};
            purr_float4x4 above = matrix_of(parent);
            purr_float3 at = purr_transform_f4x4(above, nodes_before[k].localPosition);
            purr_float3 left = set_under(above, nodes_before[k].localPosition, purr_add_f3(at, sway));
            PURR_CHECK(same_bits(purr_get_Node(&world, first).at, at));
            PURR_CHECK(same_bits(purr_get_Transform(&world, first).localPosition, left));
            swayed += !same_bits(left, nodes_before[k].localPosition);
            PURR_CHECK(same_bits(purr_get_Node(&world, middle).at, parent.localPosition));
            parent.localPosition = purr_add_f3(parent.localPosition, sway);
            PURR_CHECK(same_bits(purr_get_Transform(&world, middle).localPosition, parent.localPosition));
            above = matrix_of(parent);
            at = purr_transform_f4x4(above, nodes_before[k + 2].localPosition);
            left = set_under(above, nodes_before[k + 2].localPosition, purr_add_f3(at, sway));
            PURR_CHECK(same_bits(purr_get_Node(&world, final).at, at));
            PURR_CHECK(same_bits(purr_get_Transform(&world, final).localPosition, left));
            swayed += !same_bits(left, nodes_before[k + 2].localPosition);
        }
    }
    // What the match is made of got used: carts moved under their crates, some crates were set through a matrix,
    // some through the identity, and some could not be set at all
    PURR_CHECK(carts_moved == TICKS && plain == PER_CART * TICKS && flat == (CARTS / 8) * PER_CART * TICKS);
    PURR_CHECK(still == flat && moved == CARTS * PER_CART * TICKS - flat);
    PURR_CHECK(signed_zeros == PALLETED && swayed == NODES / 3 * 2 * TICKS);
    purr_world_free(&world);
}

PURR_TEST(position_kept_rows_read_and_leave_what_each_would_alone)
{
    rows_hold(NULL);
}

PURR_TEST(position_kept_rows_read_and_leave_what_each_would_alone_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rows_hold(&fake);
}

// Pools of two and of eight: the world of each, tick by tick, is one thread's, with its pages shared every tick
PURR_TEST(position_kept_on_threads_is_one_threads)
{
    static purr_world one, two, eight, kept;
    purr_world_init(&one, 1.0f);
    purr_world_init(&two, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs pair = {.threads = 2u, .run = second_first};
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &eight);
        purr_world_tick(&one);
        purr_world_tick_on(&two, &pair);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight) && purr_world_hash(&one) == purr_world_hash(&two));
        PURR_CHECK(same_bytes(&one, &eight) && same_bytes(&one, &two));
    }
    PURR_CHECK(rounds >= 2u * (uint32_t)TICKS); // Every tick was worth threads, to both
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&two);
    purr_world_free(&one);
}

// The world as bytes, and as a delta from a snapshot of it, is taken and goes on as the one it was made from: the
// build holds its worlds to which entities can be under which, for the rows that ask nothing
PURR_TEST(position_kept_bytes_and_deltas_are_taken)
{
    static purr_world world, snapshot, back, later;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));
    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size));
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));
    for (int i = 0; i < 2; i++) {
        purr_world_tick(&world);
        purr_world_tick(&later);
        PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));
    }
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
