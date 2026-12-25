// Classes under classes, for a game written in C# (compiler/csharp/tests/identity-inherit, whose lowered Purr this
// is): each class is a component, an entity has its class's and those of the classes above it, and which body runs
// is known where the code is compiled, never asked per entity but where C# asks (a call or a property through a
// reference, `is`, `as`). Every number below is worked out by hand from the C#. The same checks run the twin, the
// same game written by hand in static methods with a component a class and filters (compiler/csharp/tests/inherit),
// and both end the twelve ticks with the same world hash.
//
// The scene, in the order it is made: an Aura (radius 3) and a Blade (level 2), both Weapons; `a`, a Unit (health
// 20) holding the Blade; `h`, a Harvester (health 15, carried 2) holding the Aura and aiming at `a`; `u`, a Unit
// (health 30) aiming at `h`; `e`, an Elite (health 40, rank 2) aiming at `h`; `x`, a Unit (health 50) aiming at `e`;
// a Tally; a Crate; a Chest (gold 5); a Knocker holding the Chest. The schedule: Harvester_Tick (Harvesters that
// aren't Elites), Elite_Tick, Tally_Count, Unit_Tick (Units that aren't Harvesters), then the Weapons' two systems.
//
// Every third tick each Unit with a target hits it for 2 through `target.TakeDamage(2, this)`, less the target's
// Armor: 0 for a Unit, 1 for a Harvester, 1 + rank = 3 for an Elite, whose health goes up. A Harvester's own
// TakeDamage counts the hit and empties what it carries; its Tick carries its Armor more each tick.

#include "game.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world world;

typedef struct Seen {
    Unit a, h, u, e, x;
    Harvester hh, eh;
    Weapon aura, blade;
    Aura auraOwn;
    Blade bladeOwn;
    Tally tally;
    Crate crate, chestCrate, knockerCrate;
    Chest chest, knockerChest;
    Knocker knocker;
    int crates, chests, knockers;
    int units, harvesters, elites, weapons, tallies;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Tally(&world, e)) {
            s.tally = purr_get_Tally(&world, e);
            s.tallies++;
        }
        if (purr_has_Weapon(&world, e)) {
            s.weapons++;
            if (purr_has_Aura(&world, e)) {
                s.aura = purr_get_Weapon(&world, e);
                s.auraOwn = purr_get_Aura(&world, e);
            }
            if (purr_has_Blade(&world, e)) {
                s.blade = purr_get_Weapon(&world, e);
                s.bladeOwn = purr_get_Blade(&world, e);
            }
        }
        if (purr_has_Crate(&world, e)) {
            s.crates++;
            const Crate crate = purr_get_Crate(&world, e);
            if (purr_has_Knocker(&world, e))
                s.knockerCrate = crate;
            else if (purr_has_Chest(&world, e))
                s.chestCrate = crate;
            else
                s.crate = crate;
        }
        if (purr_has_Chest(&world, e)) {
            s.chests++;
            if (purr_has_Knocker(&world, e))
                s.knockerChest = purr_get_Chest(&world, e);
            else
                s.chest = purr_get_Chest(&world, e);
        }
        if (purr_has_Knocker(&world, e)) {
            s.knockers++;
            s.knocker = purr_get_Knocker(&world, e);
        }
        if (!purr_has_Unit(&world, e)) continue;
        s.units++;
        const Unit unit = purr_get_Unit(&world, e);
        if (purr_has_Elite(&world, e)) {
            s.elites++;
            s.e = unit;
            s.eh = purr_get_Harvester(&world, e);
        } else if (purr_has_Harvester(&world, e)) {
            s.harvesters++;
            s.h = unit;
            s.hh = purr_get_Harvester(&world, e);
        } else if (unit.health == 30) {
            s.u = unit;
        } else if (unit.health == 50) {
            s.x = unit;
        } else {
            s.a = unit;
        }
    }
    return s;
}

static int max0(const int v) { return v > 0 ? v : 0; }

PURR_TEST(identity_inherit_each_class_runs_its_own_bodies)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Units have run once count for nothing
    for (int i = 0; i < 4 && !(s.units == 5 && s.a.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_CHECK(s.units == 5 && s.a.ticks == 1);
    // An entity is one class of a tree: a Harvester has a Unit too, an Elite a Harvester and a Unit
    PURR_CHECK(s.harvesters == 1 && s.elites == 1 && s.weapons == 2 && s.tallies == 1);
    for (int k = 1; k <= 12; k++) {
        if (k > 1) {
            purr_world_tick(&world);
            s = look();
        }
        const int d = k / 3, third = k % 3 == 0;
        PURR_CHECK(s.a.ticks == k && s.h.ticks == k && s.u.ticks == k && s.e.ticks == k && s.x.ticks == k);
        // Hit by `h` every third tick: a Unit's Armor is 0
        PURR_CHECK(s.a.health == 20 - 2 * d);
        // Hit by `u` and `e`, 2 less a Harvester's Armor of 1 each; each hit counted and what it carries emptied
        PURR_CHECK(s.h.health == 15 - 2 * d && s.hh.hits == 2 * d);
        PURR_CHECK(s.hh.carried == (third ? 0 : k < 3 ? 2 + k : k % 3));
        // Hit by `x`: an Elite's Armor is 3, so it gains 1. Its Tick is Harvester's, carrying 3 a tick
        PURR_CHECK(s.e.health == 40 + d && s.eh.hits == d);
        PURR_CHECK(s.eh.carried == (third ? 0 : 3 * (k % 3)));
        // `state`, the base's protected field, set by Harvester's Tick once it carries more than 5: an Elite at
        // its second tick, and never `h`
        PURR_CHECK(s.e.state == (k >= 2 ? 1 : 0) && s.h.state == 0 && s.a.state == 0);
        PURR_CHECK(s.u.health == 30 && s.x.health == 50);
        // Power through a reference to a Weapon: the Aura's override, `base.Power() * radius` = 3; the Blade's is
        // the base's, its level as the tick reached `a` (the Weapons tick after the Units): 2 as made, then
        // `swings / 4 + 1`
        const int bladeShotsBefore = (k - 1 + 2) / 3;
        PURR_CHECK(s.h.power == 3);
        PURR_CHECK(s.a.power == (k == 1 ? 2 : bladeShotsBefore / 4 + 1));
        PURR_CHECK(s.u.power == 0 && s.e.power == 0 && s.x.power == 0);
        // What class the target is: 100 a tick where it is a Harvester (`is`), 10 where it is one with a hit
        // counted (`as`), 1 where it is one carrying more than 3 (`is Harvester harvester`). `u` reads `h` after
        // `e` hit it (Elite_Tick runs first); `e` before its own hit, and at the third tick before anything empties
        // what `h` carries (5); `x` reads `e`. And 1000 where the target's MaxHealth, read through the reference, is
        // under 90: a Harvester's 80 and an Elite's 72, not a Unit's 100
        PURR_CHECK(s.a.seen == 0 && s.h.seen == 0);
        PURR_CHECK(s.u.seen == 1100 * k + 10 * max0(k - 2) + (k >= 2 ? 1 : 0));
        PURR_CHECK(s.e.seen == 1100 * k + 10 * max0(k - 3) + (k >= 2 ? 1 : 0) + (k >= 3 ? 1 : 0));
        PURR_CHECK(s.x.seen == 1100 * k + 10 * max0(k - 3) + (k - (k + 2) / 3));
        // MaxHealth on the entity's own, in Tick: the system of each class, and each class's copy of the base's
        // Tick, read its own class's
        PURR_CHECK(s.a.cap == 100 && s.u.cap == 100 && s.x.cap == 100 && s.h.cap == 80 && s.e.cap == 72);
        // ...and the target's, read through `Previous()`: the target's class as the tick started
        PURR_CHECK(s.a.prior == 0 && s.h.prior == 100 && s.u.prior == 80 && s.e.prior == 80 && s.x.prior == 72);
        // The Weapons' Tick is one system per class, each calling its own Fire: they fire at ticks 1, 4, 7, 10
        const int shots = (k + 2) / 3;
        PURR_CHECK(s.aura.shots == shots && s.auraOwn.pulses == 3 * shots && s.aura.level == 1);
        PURR_CHECK(s.blade.shots == shots && s.bladeOwn.swings == shots && s.blade.level == shots / 4 + 1);
        // ...and reading its own Range, an abstract property: the Aura's radius, the Blade's 1
        PURR_CHECK(s.aura.reach == 3 * k && s.blade.reach == k);
        // The Tally, between Elite_Tick and Unit_Tick: every Unit's health, the Harvesters among them and what
        // they carry, before `u` and `x` hit
        PURR_CHECK(s.tally.total == 155 - 3 * d);
        PURR_CHECK(s.tally.harvesters == 2);
        PURR_CHECK(s.tally.carried == (third ? 9 : (k < 3 ? 2 + k : k % 3) + 3 * (k % 3)));
        // ...and the ones that aren't (`is not`)
        PURR_CHECK(s.tally.plain == 3);
        // The Crate alone runs Crate's Update; the Chest runs Chest's, which runs the base's first. The Knock the
        // Knocker sends the Chest each tick, `times` its tick, is handled in that tick by Chest's Knocked, which
        // runs the base's too
        const int knocks = k * (k + 1) / 2;
        PURR_CHECK(s.crate.opened == k && s.crate.knocks == 0);
        PURR_CHECK(s.chestCrate.opened == k && s.chestCrate.knocks == knocks && s.chest.gold == 5 + 2 * k + 10 * knocks);
        // The Knocker gains a Chest at the end of its fourth tick, and the Crate above it with it; it runs Chest's
        // Update from the fifth; it loses the Crate at the end of its eighth, and the Chest under it with it
        const int holds = k >= 4 && k < 8;
        PURR_CHECK(s.knockers == 1 && s.knocker.ticks == k);
        PURR_CHECK(s.crates == 2 + holds && s.chests == 1 + holds);
        if (holds)
            PURR_CHECK(s.knockerCrate.opened == k - 4 && s.knockerCrate.knocks == 0 && s.knockerChest.gold == 2 * (k - 4));
    }
    // The world as the twelfth tick ends, the same bits in this game and in its twin
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0x27f670280bfb9032ull) printf("    the world's hash is 0x%016llxull\n", (unsigned long long)hash);
    PURR_CHECK(hash == 0x27f670280bfb9032ull);
    purr_world_free(&world);
}
