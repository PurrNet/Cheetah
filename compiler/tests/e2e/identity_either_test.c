// A prefab the Inspector decides, for a game written in C# (compiler/csharp/tests/identity-either, whose lowered Purr
// this is, with its objects.tprefab for what Unity's bake writes of the prefabs and identity_either_scene.purr for the
// scene): `var made = Instantiate(shot, transform.position, transform.rotation); Destroy(made, 0.1f);` of a GameObject
// field is written both ways, and each of three Guns of one class does what Unity does with what its field holds.
//
// The Guns fire at every second tick. Armed (x = 1) holds Round, a prefab of the simulation's: its line spawns a
// Bullet there, which steps a unit along z each tick and is destroyed a tenth of a second on (three ticks at thirty a
// second: what waits goes on at the end of the third tick after the one that asked). Sparks (x = 2) holds the bake's
// mark of an effect's prefab: its line is heard once each time, handed its place, and makes no entity. Unarmed
// (x = 3) holds none: `shot == null` is true and it fires nothing, as Unity's test would be.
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

// The Gun at x, and how many Bullets are alive
static purr_entity gun_at(const float x)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Gun(&world, e) && purr_get_Transform(&world, e).localPosition.x == x) return e;
    }
    return (purr_entity){0};
}

static int bullets(void)
{
    int count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++)
        count += purr_has_Bullet(&world, purr_entity_in_slot(&world.entities, i));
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

// The Bullet spawned last: the one furthest back along z
static purr_float3 newest(void)
{
    purr_float3 at = {0, 0, 1000};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Bullet(&world, e) && purr_get_Transform(&world, e).localPosition.z < at.z) at = purr_get_Transform(&world, e).localPosition;
    }
    return at;
}

// From the tick a Gun first fires (T), each after it: what each Gun fired, the lines heard, the Bullets alive.
PURR_TEST(identity_either_each_gun_does_what_its_field_holds)
{
    static const struct { int fired, heard, bullets; } after[] = {
        {1, 1, 1}, // T: Armed's Bullet made, Sparks' line heard, Unarmed nothing
        {1, 1, 1}, // T+1: no Gun fires at an odd tick
        {2, 2, 2}, // T+2
        {2, 2, 1}, // T+3: the first Bullet destroyed, its tenth of a second (three ticks) gone
        {3, 3, 2}, // T+4
        {3, 3, 1}, // T+5
    };
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    tick(); // The scene is made
    const purr_entity armed = gun_at(1.0f), sparks = gun_at(2.0f), unarmed = gun_at(3.0f);
    PURR_REQUIRE(purr_has_Gun(&world, armed) && purr_has_Gun(&world, sparks) && purr_has_Gun(&world, unarmed));
    const int guns = alive();
    const EitherHeard *heard = &local.EitherHeard;
    for (int ticks = 0; purr_get_Gun(&world, armed).fired == 0; ticks++) {
        PURR_REQUIRE(ticks < 4);
        PURR_CHECK(heard->shots == 0 && bullets() == 0);
        tick();
    }
    for (size_t k = 0; k < sizeof after / sizeof after[0]; k++) {
        if (k > 0) tick();
        PURR_CHECK(purr_get_Gun(&world, armed).fired == after[k].fired && purr_get_Gun(&world, sparks).fired == after[k].fired);
        PURR_CHECK(purr_get_Gun(&world, unarmed).fired == 0);
        PURR_CHECK(heard->shots == after[k].heard && heard->others == 0);
        PURR_CHECK(bullets() == after[k].bullets && alive() == guns + after[k].bullets);
        // ...each heard from Sparks, at its place; each Bullet made at Armed's
        PURR_CHECK(purr_entity_equal(heard->by, sparks) && heard->at.x == 2.0f && heard->at.y == 0.0f && heard->at.z == 0.0f);
        PURR_CHECK(newest().x == 1.0f && newest().z == (k % 2 == 0 ? 0.0f : 1.0f));
    }
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
