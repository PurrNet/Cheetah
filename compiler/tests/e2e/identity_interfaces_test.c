// Interfaces on simulated classes, for a game written in C# (compiler/csharp/tests/identity-interfaces, whose lowered
// Purr this is): a value of an interface is the entity, whether it names one is whether the entity has a class that
// implements the interface, and a call or a property through it runs the entity's class's, picked by a test of the
// entity's components. Every number below is worked out by hand from the C#. The same checks run the twin, the same
// game written by hand in static methods (compiler/csharp/tests/interfaces), and both end the twelve ticks with the
// same world hash.
//
// The scene, in the order it is made: a Crate (hp 50; Armor, an auto-property, 2), a Unit (health 30), a Harvester
// (health 20, carried 3; Armor 1), a Lever, and a Gunner, a Unit of health 40 whose `target` is the Crate, `other` the
// Harvester, `tool` the Lever, `ally` the Unit, `box` the Crate, and `none` nothing. Its Tick, each tick: the
// Crate's TakeDamage(1) through `target?.`, which reads the Gunner's health (40 > 35: two dents); the Harvester's
// override through a parameter, TakeDamage(3) less its Armor of 1, which empties what it carries; nothing for `none`,
// through `?.` and through the parameter's `!= null`.

#include "game.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world world;

typedef struct Seen {
    Crate crate;
    Lever lever;
    Harvester harvester;
    Unit harvesterUnit, unit, gunnerUnit;
    Gunner gunner;
    int crates, levers, harvesters, units, gunners;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Crate(&world, e)) {
            s.crates++;
            s.crate = purr_get_Crate(&world, e);
        }
        if (purr_has_Lever(&world, e)) {
            s.levers++;
            s.lever = purr_get_Lever(&world, e);
        }
        if (!purr_has_Unit(&world, e)) continue;
        s.units++;
        const Unit unit = purr_get_Unit(&world, e);
        if (purr_has_Gunner(&world, e)) {
            s.gunners++;
            s.gunner = purr_get_Gunner(&world, e);
            s.gunnerUnit = unit;
        } else if (purr_has_Harvester(&world, e)) {
            s.harvesters++;
            s.harvester = purr_get_Harvester(&world, e);
            s.harvesterUnit = unit;
        } else {
            s.unit = unit;
        }
    }
    return s;
}

PURR_TEST(identity_interfaces_each_class_runs_its_own)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Gunner has run once count for nothing
    for (int i = 0; i < 4 && s.gunner.ticks != 1; i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_CHECK(s.gunner.ticks == 1);
    PURR_CHECK(s.crates == 1 && s.levers == 1 && s.harvesters == 1 && s.gunners == 1 && s.units == 3);
    for (int k = 1; k <= 12; k++) {
        if (k > 1) {
            purr_world_tick(&world);
            s = look();
        }
        PURR_CHECK(s.gunner.ticks == k);
        // The Crate's TakeDamage through `target?.`: one off, two dents for a Unit of more than 35 handed it
        PURR_CHECK(s.crate.hp == 50 - k && s.crate.dents == 2 * k && s.crate.Armor == 2);
        // The Harvester's override, through Hit's parameter: 3 less its Armor, counted, and what it carries emptied
        PURR_CHECK(s.harvesterUnit.health == 20 - 2 * k && s.harvesterUnit.hits == k && s.harvester.carried == 0);
        // Nothing reaches the Unit or the Gunner: `none` names no entity
        PURR_CHECK(s.unit.health == 30 && s.unit.hits == 0 && s.gunnerUnit.health == 40 && s.gunnerUnit.hits == 0);
        // Health through the list, after this tick's hits: the Crate's, the Harvester's, the Unit's, the Gunner's own
        PURR_CHECK(s.gunner.sum == (50 - k) + (20 - 2 * k) + 30 + 40);
        // Armor through the list, 2 + 1 + 0 + 0, and the Crate's again through `box is IDamageable a`
        PURR_CHECK(s.gunner.armors == 5 * k);
        // A function handed the interface: the Crate's Health doubled, and 0 for `none`
        PURR_CHECK(s.gunner.weighed == 2 * (50 - k));
        // The Lever's Use gives its pulls; the Crate's, asked through `box.GetComponent<IUsable>()`, gives 4
        PURR_CHECK(s.lever.pulls == k && s.gunner.used == k * (k + 1) / 2 + 4 * k);
        // `other is Harvester h` (what it carries, 0, and 10) and `target is Crate` (100)
        PURR_CHECK(s.gunner.kinds == 110 * k);
        // TryGetComponent's Armor, 2; `ally` is no IUsable; `other as IUsable` is none, 10; `none != null` never
        PURR_CHECK(s.gunner.found == 12 * k);
    }
    // The world as the twelfth tick ends, the same bits in this game and in its twin
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0x61750419059b9f59ull) printf("    the world's hash is 0x%016llxull\n", (unsigned long long)hash);
    PURR_CHECK(hash == 0x61750419059b9f59ull);
    purr_world_free(&world);
}
