// What a new object's class has from the one above it, right after its Instantiate or Spawn (compiler/csharp/tests/
// identity-made-inherited, whose lowered Purr this is, with its objects.tprefab for the prefabs and
// identity_made_inherited_scene.purr for the scene that holds the Cave). Each number is worked out by hand from the C#:
// the prefab is an Ogre with wave 1, hits 4 and rage 1, and what no line sets stays as the prefab, or the `new`, has it.
// The Cave reads the object back on the line after (`seen`), and finds what the object is once the tick is over.

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct made {
    int wave, roars, hits, rage;
    bool seen; // The Cave reads it back
} made;

PURR_TEST(identity_made_inherited_fields_and_methods_are_there_at_once)
{
    static const made want[] = {
        { 2, 0, 4, 7, true },  // ogre.rage = 7; ogre.wave = 2;
        { 3, 0, 4, 1, true },  // ogre.Begin(3);
        { 1, 1, 4, 1, true },  // ogre.Roar();
        { 1, 0, 6, 1, true },  // ogre.Attack();, Ogre's own
        { 4, 1, 6, 1, true },  // The same of a Monster, which is an Ogre
        { 6, 0, 4, 1, false }, // Instantiate(ogrePrefab).wave = 6;
        { 5, 0, 5, 1, true },  // Spawn(new Ogre { ... })
        { 6, 0, 5, 0, true },  // ...held as a Monster
    };
    enum { ROWS = sizeof want / sizeof *want };
    purr_world_init(&world, 1.0f / 30.0f);
    bool known[64] = {0};
    for (int row = 0, tick = 0; row < ROWS; tick++) {
        PURR_REQUIRE(tick < 20);
        purr_world_tick(&world);
        int ticks = 0, seen = 0, fresh = 0;
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_entity_alive(&world.entities, e) || !purr_has_Cave(&world, e)) continue;
            ticks = purr_get_Cave(&world, e).ticks;
            seen = purr_get_Cave(&world, e).seen;
        }
        if (ticks == 0) continue; // The Cave is being made
        PURR_REQUIRE(ticks == row + 1);
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_entity_alive(&world.entities, e) || !purr_has_Monster(&world, e)) continue;
            PURR_REQUIRE(i < 64);
            if (known[i]) continue;
            known[i] = true;
            fresh++;
            PURR_REQUIRE(purr_has_Ogre(&world, e));
            const Monster m = purr_get_Monster(&world, e);
            PURR_CHECK(m.wave == want[row].wave && m.roars == want[row].roars && m.hits == want[row].hits);
            PURR_CHECK(purr_get_Ogre(&world, e).rage == want[row].rage);
        }
        PURR_CHECK(fresh == 1);
        if (want[row].seen) PURR_CHECK(seen == want[row].wave * 100 + want[row].roars * 10 + want[row].hits);
        row++;
    }
    purr_world_free(&world);
}
