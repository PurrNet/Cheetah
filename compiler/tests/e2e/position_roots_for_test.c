// A for's variable, declared with a Spawn and stepped to other entities (position_roots_for.purr): the entities it
// names after its first turn come under a Transform and get a component, and the compiler has to have reckoned
// with both. Taken for the Spawn it was declared with, the movers' position was compiled as their localPosition
// (wrong for the four under the hull, with no word), and the Add stopped the program ("an entity got or lost Flag
// where purrc reckoned none could").

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#define TICKS 6

// A pool that's one thread saying it has eight: thread 1 first, which takes every task, then the caller's
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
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

static bool same_bits(const purr_float3 a, const purr_float3 b)
{
    return memcmp(&a.x, &b.x, sizeof a.x) == 0 && memcmp(&a.y, &b.y, sizeof a.y) == 0 && memcmp(&a.z, &b.z, sizeof a.z) == 0;
}

static purr_entity listed(const purr_world *w, const purr_list list, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, list, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

// position is what World.LocalToWorld says, bit for bit, every tick: the hull's place added for the four movers
// the loop put under it, and the mover's own localPosition for the four it didn't
PURR_TEST(position_roots_for_a_stepped_variable_parents_any_entity)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    PURR_REQUIRE(purr_list_count(world.Fleet.movers) == 8);
    int under = 0, alone = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        for (int32_t k = 0; k < 8; k++) {
            const purr_entity e = listed(&world, world.Fleet.movers, k);
            const Mover m = purr_get_Mover(&world, e);
            const purr_float3 local = purr_get_Transform(&world, e).localPosition;
            PURR_CHECK(same_bits(m.at, m.matrix));
            if (tick >= 3 && k < 4) {
                PURR_CHECK(same_bits(m.at, purr_f3(local.x + 10.0f, local.y + 20.0f, local.z + 30.0f)));
                under++;
            } else if (tick >= 3) {
                PURR_CHECK(same_bits(m.at, local));
                alone++;
            }
        }
    }
    PURR_CHECK(under == 4 * (TICKS - 3) && alone == 4 * (TICKS - 3));
    purr_world_free(&world);
}

// ...and gets a component: the last four movers hold a Flag from tick 3's end, counted each tick after it
PURR_TEST(position_roots_for_a_stepped_variable_adds_to_any_entity)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int tick = 0; tick < TICKS; tick++) purr_world_tick(&world);
    for (int32_t k = 0; k < 8; k++) PURR_CHECK(purr_has_Flag(&world, listed(&world, world.Fleet.movers, k)) == (k >= 4));
    PURR_CHECK(world.Fleet.flagged == (1 + 2 + 3 + 4) * (TICKS - 4));
    purr_world_free(&world);
}

// On threads it is the world one thread makes
PURR_TEST(position_roots_for_threads_change_nothing)
{
    static purr_world one, eight;
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_bytes(&one, &eight));
    }
    purr_world_free(&eight);
    purr_world_free(&one);
}
