// Effect prefabs as the C# front end lowers them (compiler/csharp/tests/identity-effects, whose expected Purr this
// game is): `Instantiate(explosionPrefab, transform.position, Quaternion.identity)` of a field whose prefab holds no
// simulated class is in a View, heard by each machine once as the simulation's method runs, handed the place, and
// the simulation makes no entity of it (identity_effects_heard.purr counts what is heard).
//
// The scene, as its Setup spawns it after the Main scene: a Barrel (fuse 3, a step right a tick), a Bullet (2 a tick,
// hits at x 6), a Turret (fires every fourth tick: a Bullet of speed 3 spawned, a flash, three impacts in a loop, a
// spark) and a Crate (hp 2, a point a tick). Every number below is worked out by hand from the C#.
#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_event_log events;

static purr_entity BARREL, BULLET, TURRET, CRATE;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    BARREL = purr_entity_in_slot(&world.entities, 1);
    BULLET = purr_entity_in_slot(&world.entities, 2);
    TURRET = purr_entity_in_slot(&world.entities, 3);
    CRATE = purr_entity_in_slot(&world.entities, 4);
}

static void stop(void)
{
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

// A tick, with what this machine hears of it: the Views its local handlers count
static void tick(void)
{
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// The entities alive: an effect adds none
static int alive(const purr_world *w)
{
    int count = 0;
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++)
        count += purr_entity_slot_of(&w->entities, i)->state == PURR_ENTITY_ALIVE;
    return count;
}

static bool at(const purr_float3 p, const float x) { return p.x == x && p.y == 0.0f && p.z == 0.0f; }

// Each effect is heard once, in the tick its line runs, handed where its maker was: the Crate's dust in the second
// tick, the Barrel's explosion and the Bullet's hit in the third (the Barrel 3 steps right, its first blast; the
// Bullet at 6), the Turret's flash, its three impacts (handed 1, 2 and 3) and its spark (handed the shots) in the
// fourth and the eighth, and the hit of each Bullet the Turret fired two ticks after it: 3 then 6.
PURR_TEST(identity_effects_each_is_heard_once_as_its_line_runs)
{
    start();
    PURR_REQUIRE(purr_has_Barrel(&world, BARREL) && purr_has_Bullet(&world, BULLET) && purr_has_Turret(&world, TURRET)
                 && purr_has_Crate(&world, CRATE));
    tick();
    const EffectsHeard *heard = &local.EffectsHeard;
    PURR_CHECK(heard->explosions == 0 && heard->hits == 0 && heard->dusts == 0 && heard->flashes == 0);
    tick();
    PURR_CHECK(heard->dusts == 1 && !purr_has_Crate(&world, CRATE));
    PURR_CHECK(heard->explosions == 0 && heard->hits == 0);
    tick();
    PURR_CHECK(heard->explosions == 1 && at(heard->blastAt, 3.0f) && heard->blasts == 1);
    PURR_CHECK(purr_entity_equal(heard->blastBy, BARREL) && !purr_has_Barrel(&world, BARREL));
    PURR_CHECK(heard->hits == 1 && at(heard->hitAt, 6.0f) && !purr_has_Bullet(&world, BULLET));
    PURR_CHECK(heard->flashes == 0 && heard->impacts == 0 && heard->sparks == 0);
    tick();
    PURR_CHECK(heard->flashes == 1 && heard->impacts == 3 && heard->impactSum == 1 + 2 + 3);
    PURR_CHECK(heard->sparks == 1 && heard->sparkShots == 4);
    tick();
    PURR_CHECK(heard->hits == 1);
    tick();
    PURR_CHECK(heard->hits == 2 && at(heard->hitAt, 6.0f));
    tick();
    PURR_CHECK(heard->flashes == 1 && heard->sparks == 1);
    tick();
    PURR_CHECK(heard->flashes == 2 && heard->impacts == 6 && heard->impactSum == 12);
    PURR_CHECK(heard->sparks == 2 && heard->sparkShots == 8);
    tick();
    tick();
    PURR_CHECK(heard->hits == 3);
    // ...and each once: the dust, the explosion and the first hit not again
    PURR_CHECK(heard->dusts == 1 && heard->explosions == 1 && heard->others == 0);
    stop();
}

// An effect is no entity of the match's: the entities alive are the scene's and the spawns', whatever is heard
PURR_TEST(identity_effects_make_no_entity)
{
    start();
    const int first = alive(&world); // The Main scene's and the four Setup spawned
    PURR_REQUIRE(first >= 4);
    tick();
    PURR_CHECK(alive(&world) == first);
    tick();
    PURR_CHECK(alive(&world) == first - 1); // The Crate gone, its dust heard
    tick();
    PURR_CHECK(alive(&world) == first - 3); // The Barrel and the Bullet gone, their explosion and hit heard
    tick();
    PURR_CHECK(alive(&world) == first - 2); // The Turret's Bullet: its flash, impacts and spark no entity
    PURR_CHECK(purr_get_Turret(&world, TURRET).shots == 4);
    tick();
    tick();
    PURR_CHECK(alive(&world) == first - 3); // That Bullet's hit
    stop();
}
