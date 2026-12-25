// Transform.position in event handlers that run for an entity (position_handlers.purr). A handler runs at the
// tick's end, on one thread, for the entity its event was sent to: there is no wait and no thread for a rule to
// give it, and what is left is the lookup, which a handler of entities that are never under a Transform doesn't
// make. What each handler read is the world as the tick left it, on one thread and on many, and a world from
// bytes goes on the same.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#define TICKS 12

// The world's hash once TICKS ticks have run, on every platform; and in the build whose handlers all ask
// (purrc_e2e_position_handlers_bare), which is the field and the lookup giving the same world
#define HASH UINT64_C(0x3f35f55e11cd7a39)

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

// Every handler that ran this tick read its entity's position as the tick left it: a buoy's is its localPosition,
// signed zeros and all, and a turret's is that under its hull. Run on `jobs` (NULL: one thread).
static void handlers_hold(const purr_jobs *jobs)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    const int32_t count = purr_list_count(world.Fleet.hulls);
    PURR_REQUIRE(count == 96 && purr_list_count(world.Fleet.turrets) == count && purr_list_count(world.Fleet.buoys) == count);
    static int32_t buoy_pings[96], turret_pings[96];
    memset(buoy_pings, 0, sizeof buoy_pings);
    memset(turret_pings, 0, sizeof turret_pings);
    int buoys_heard = 0, turrets_heard = 0, moved = 0, refused = 0, gone = 0, echoes = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        if (jobs) purr_world_tick_on(&world, jobs);
        else purr_world_tick(&world);
        for (int32_t k = 0; k < count; k++) {
            const purr_entity buoy = listed(&world, world.Fleet.buoys, k);
            if (!purr_entity_alive(&world.entities, buoy)) {
                gone++;
            } else {
                const Buoy b = purr_get_Buoy(&world, buoy);
                const purr_float3 place = purr_get_Transform(&world, buoy).localPosition;
                echoes += b.echo.y != 0.0f; // (The handler that goes on a tick later read it too)
                if (b.pings != buoy_pings[k]) {
                    PURR_CHECK(b.pings == buoy_pings[k] + 1);
                    buoy_pings[k] = b.pings;
                    PURR_CHECK(same_bits(b.heard, place));
                    PURR_CHECK(same_bits(b.through, place));
                    // Set twice from where it was, or left there where the sum is past the floats' range
                    const purr_float3 push = {k % 4 == 1 ? 3.0e38f : 0.5f, 0.0f, (float)(k % 4)};
                    const purr_float3 once = purr_add_f3(b.before, push), twice = purr_add_f3(once, push);
                    if (same_bits(place, twice)) {
                        moved++;
                    } else {
                        PURR_CHECK(k % 4 == 1 && same_bits(place, b.before));
                        refused++;
                    }
                    buoys_heard++;
                }
            }
            const purr_entity turret = listed(&world, world.Fleet.turrets, k);
            const Turret t = purr_get_Turret(&world, turret);
            if (t.pings != turret_pings[k]) {
                PURR_CHECK(t.pings == turret_pings[k] + 1);
                turret_pings[k] = t.pings;
                const purr_float3 at = purr_transform_f4x4(matrix_of(&world, listed(&world, world.Fleet.hulls, k)),
                                                           purr_get_Transform(&world, turret).localPosition);
                PURR_CHECK(same_bits(t.heard, at));
                PURR_CHECK(same_bits(t.through, at));
                turrets_heard++;
            }
        }
        // The buoys that went, all in one tick: the last of them was where its localPosition says
        PURR_CHECK(world.Fleet.sunk == 0 || world.Fleet.sunk == 6);
        PURR_CHECK(same_bits(world.Fleet.sunk_at, world.Fleet.sunk_local));
    }
    // What the match is made of got used
    PURR_CHECK(buoys_heard > 300 && turrets_heard > 250 && moved > 200 && refused > 20 && world.Fleet.sunk == 6 && gone >= 6);
    PURR_CHECK(echoes > 300);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&world);
}

PURR_TEST(position_handlers_read_the_world_as_the_tick_left_it)
{
    handlers_hold(NULL);
}

PURR_TEST(position_handlers_read_the_same_on_threads)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    handlers_hold(&fake);
}

PURR_TEST(position_handlers_on_threads_are_one_threads)
{
    static purr_world one, eight;
    purr_world_init(&one, 1.0f);
    purr_world_init(&eight, 1.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_bytes(&one, &eight));
    }
    PURR_CHECK(purr_world_hash(&eight) == HASH);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes give the same world back, and it goes on as the one it was taken from: no buoy is under a
// Transform in a world of this build, and its own world is taken
PURR_TEST(position_handlers_bytes_give_the_world_back)
{
    static purr_world world, back;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 7; i++) purr_world_tick(&world);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));
    for (int i = 7; i < TICKS; i++) {
        purr_world_tick(&world);
        purr_world_tick(&back);
        PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&world) && same_bytes(&world, &back));
    }
    PURR_CHECK(purr_world_hash(&world) == HASH);
    purr_world_free(&back);
    purr_world_free(&world);
}
