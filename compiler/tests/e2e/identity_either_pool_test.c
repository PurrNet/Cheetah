// A pool and a line the Inspector decides in one class, for a game written in C# (compiler/csharp/tests/identity-either-pool,
// whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the prefabs and
// identity_either_pool_scene.purr for the scene). Every number below is Unity's, worked out by hand from the C#.
//
// Each Depot's Start makes two Crates, each turned off on the line after and kept in its pool, and a Lamp turned off
// and kept by nothing: all three are entities made off (the turn is the entity's, whatever else the line asks), each
// sent its Awake and its Start held. In its fourth tick each Depot turns its first Crate on, which then hears its
// Start. Every third tick each makes a puff where it is, destroyed a fifth of a second on: Dock's `puff` holds the
// bake's mark of an effect's prefab, so its line is heard once each time, handed its place, and makes no entity;
// Yard's holds Spark, a prefab of the simulation's, so its line spawns an Ember there, destroyed six ticks on at thirty
// a second.
#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_event_log events;

static void tick(void)
{
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// The Depot at x
static purr_entity depot_at(const float x)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Depot(&world, e) && purr_get_Transform(&world, e).localPosition.x == x) return e;
    }
    return (purr_entity){0};
}

// The Cargos (the Crates and the Lamps): how many, how many are off, and how many are off with their Start held, sent
// their Awake once, and started
typedef struct { int all, off, held, awoken, started; } cargo_counts;

static cargo_counts cargos(void)
{
    int all = 0, off = 0, held = 0, awoken = 0, started = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Cargo(&world, e)) continue;
        all += 1;
        const bool is_off = purr_has_UnityEngine_InactiveSelf(&world, e) && purr_has_UnityEngine_Inactive(&world, e);
        off += is_off;
        held += is_off && purr_has_UnityEngine_Unstarted(&world, e);
        awoken += purr_get_Cargo(&world, e).awakes == 1;
        started += purr_get_Cargo(&world, e).starts;
    }
    return (cargo_counts){all, off, held, awoken, started};
}

static int embers(void)
{
    int count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Ember(&world, e)) {
            count += 1;
            PURR_CHECK(purr_get_Transform(&world, e).localPosition.x == 2.0f); // ...each made at Yard's place
        }
    }
    return count;
}

// The entities alive: an effect adds none
static int alive(void)
{
    int count = 0;
    for (uint32_t i = 0; i < purr_entity_slots_used(&world.entities); i++)
        count += purr_entity_slot_of(&world.entities, i)->state == PURR_ENTITY_ALIVE;
    return count;
}

PURR_TEST(identity_either_pool_spawns_made_off_beside_a_line_the_inspector_decides)
{
    // From each Depot's third tick to its ninth: the puffs it made, the lines heard, the Embers alive
    static const struct { int puffs, heard, embers; } after[] = {
        {1, 1, 1}, // 3: Dock's line heard, Yard's Ember made
        {1, 1, 1}, // 4
        {1, 1, 1}, // 5
        {2, 2, 2}, // 6
        {2, 2, 2}, // 7
        {2, 2, 2}, // 8
        {3, 3, 2}, // 9: the first Ember destroyed, its fifth of a second (six ticks) gone
    };
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    tick(); // The scene is made
    const purr_entity dock = depot_at(1.0f), yard = depot_at(2.0f);
    PURR_REQUIRE(purr_has_Depot(&world, dock) && purr_has_Depot(&world, yard));
    // Each Depot's Start makes its pool and its Lamp, off, once a tick has passed with it
    for (int t = 0; t < 4 && cargos().all < 6; t++) tick();
    PURR_REQUIRE(cargos().all == 6);
    tick();
    PURR_CHECK(cargos().off == 6 && cargos().held == 6 && cargos().awoken == 6 && cargos().started == 0);
    const int before = alive(); // The scene's, the Depots and their Cargos
    const EitherPoolHeard *heard = &local.EitherPoolHeard;
    for (int ticks = 0; purr_get_Depot(&world, dock).ticks < 3; ticks++) {
        PURR_REQUIRE(ticks < 6);
        PURR_CHECK(heard->puffs == 0 && embers() == 0);
        tick();
    }
    for (size_t k = 0; k < sizeof after / sizeof after[0]; k++) {
        if (k > 0) tick();
        PURR_CHECK(purr_get_Depot(&world, dock).ticks == 3 + (int)k && purr_get_Depot(&world, yard).ticks == 3 + (int)k);
        PURR_CHECK(purr_get_Depot(&world, dock).puffs == after[k].puffs && purr_get_Depot(&world, yard).puffs == after[k].puffs);
        PURR_CHECK(heard->puffs == after[k].heard && heard->others == 0);
        PURR_CHECK(embers() == after[k].embers && alive() == before + after[k].embers);
        // ...each heard from Dock, at its place
        PURR_CHECK(purr_entity_equal(heard->by, dock) && heard->at.x == 1.0f && heard->at.y == 0.0f && heard->at.z == 0.0f);
        // The first Crate of each is on from the end of the fourth tick, and has heard its Start; the rest stay as they
        // were made, off with their Start held
        const bool turned = k >= 1;
        PURR_CHECK(cargos().all == 6 && cargos().off == (turned ? 4 : 6) && cargos().held == cargos().off);
        PURR_CHECK(cargos().awoken == 6 && cargos().started == (turned ? 2 : 0));
    }
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
