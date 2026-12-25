// What holds with the physics step as a game's code pauses its match (compiler/csharp/tests/identity-time-scale-held,
// whose lowered Purr this is, with identity-controller's glue.purr), run with the Box3D package at 50 ticks a second: a
// CharacterController walked by SimpleMove goes as far as the match's own time does, OnTriggerStay
// runs a step, and a wait begun as its object is spawned is as long as any other.
#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static uint32_t sequence;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Strider)
FIND(Zone)

static void ticks(const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// A command of the zone's, as the host sends one: it counts from the tick after
static void press(const uint32_t id)
{
    const purr_entity zone = find_Zone();
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, id, 16);
    purr_bits_put(&b, (uint32_t)zone.birth, 32);
    purr_bits_put(&b, (uint32_t)(zone.birth >> 32), 32);
    purr_bits_put(&b, (uint32_t)zone.lineage, 32);
    purr_bits_put(&b, (uint32_t)(zone.lineage >> 32), 32);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, ++sequence, bytes, size));
    ticks(1);
}

typedef struct Seen {
    float x;
    int walked, stays, steps;
    float held;
} Seen;

static Seen look(void)
{
    const Zone zone = purr_get_Zone(&world, find_Zone());
    return (Seen){purr_get_Transform(&world, find_Strider()).localPosition.x, purr_get_Strider(&world, find_Strider()).ticks, zone.stays, zone.steps,
                  zone.held};
}

static bool moved(const char *when, const Seen a, const Seen b, const float x, const int walked, const int stays, const float held)
{
    printf("    %s: %.4f m in %d ticks, %d Stays of %.4f s, %d steps\n", when, (double)(b.x - a.x), b.walked - a.walked, b.stays - a.stays,
           (double)(b.held - a.held), b.steps - a.steps);
    return fabsf(b.x - a.x - x) < 1e-3f && b.walked - a.walked == walked && b.stays - a.stays == stays && b.steps - a.steps == stays
           && fabsf(b.held - a.held - held) < 1e-4f;
}

PURR_TEST(identity_time_scale_held_run)
{
    sequence = 0;
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(10);
    Seen before = look();
    ticks(50);
    Seen after = look();
    PURR_CHECK(moved("at 1", before, after, 3, 50, 50, 1));
    const Zone zone = purr_get_Zone(&world, find_Zone());
    printf("    a wait of 0.1 s begun at its spawn: over at step %d, and five of a tick at step %d\n", zone.waited, zone.counted);
    PURR_CHECK(zone.waited > 0 && zone.waited == zone.counted);

    press(PURR_COMMAND_ID_Zone_Pause);
    before = look();
    ticks(50);
    after = look();
    PURR_CHECK(moved("paused", before, after, 0, 50, 0, 0));

    // At half, half as far in as many ticks, and a step every second tick, each as long as ever
    press(PURR_COMMAND_ID_Zone_Halve);
    before = look();
    ticks(50);
    after = look();
    PURR_CHECK(moved("at a half", before, after, 1.5f, 50, 25, 0.5f));

    press(PURR_COMMAND_ID_Zone_Resume);
    before = look();
    ticks(50);
    after = look();
    PURR_CHECK(moved("resumed", before, after, 3, 50, 50, 1));
    purr_world_free(&world);
}
