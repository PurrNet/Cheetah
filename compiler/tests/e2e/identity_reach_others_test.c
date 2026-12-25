// A method of another object that uses that object's own components, for a game written in C#
// (compiler/csharp/tests/identity-reach-others, whose lowered Purr this is): `target.TakeDamage(5)` where TakeDamage
// reads the target's Armor and moves the target's own transform. Every number below is worked out by hand from the C#.
//
// The scene, in the order it is made: `a`, an Enemy (hp 100) with an Armor of 1; `b`, an Enemy (hp 50) with an Armor of
// 2; a Barrel; a Crate; a Safe (a Crate under it, weight 4); an Attacker (power 5) at `a`, marking `b`, shoving the
// Crate; an Attacker (power 3) at `b`, marking the Barrel, shoving the Safe; a Watcher of `a`; a Sweeper; a Bell; an
// Echo of the Bell; a Ringer of both. The schedule: Attacker_Attack, Enemy_Rise, then Ringer_Go and Sweeper_Sweep,
// then Watcher_Watch.

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Enemy a, b;
    Armor aArmor, bArmor;
    Transform aAt, bAt, barrelAt, crateAt, safeAt, bellAt, echoAt;
    Barrel barrel;
    Crate crate, safe;
    Attacker first;
    Watcher watcher;
    Sweeper sweeper;
    Bell bell;
    Echo echo;
    int enemies, attackers;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Enemy(&world, e)) {
            s.enemies++;
            const Armor armor = purr_get_Armor(&world, e);
            if (armor.value == 1) {
                s.a = purr_get_Enemy(&world, e);
                s.aArmor = armor;
                s.aAt = purr_get_Transform(&world, e);
            } else {
                s.b = purr_get_Enemy(&world, e);
                s.bArmor = armor;
                s.bAt = purr_get_Transform(&world, e);
            }
        }
        if (purr_has_Barrel(&world, e)) {
            s.barrel = purr_get_Barrel(&world, e);
            s.barrelAt = purr_get_Transform(&world, e);
        }
        if (purr_has_Crate(&world, e)) {
            if (purr_has_Safe(&world, e)) {
                s.safe = purr_get_Crate(&world, e);
                s.safeAt = purr_get_Transform(&world, e);
            } else {
                s.crate = purr_get_Crate(&world, e);
                s.crateAt = purr_get_Transform(&world, e);
            }
        }
        if (purr_has_Attacker(&world, e)) {
            s.attackers++;
            const Attacker attacker = purr_get_Attacker(&world, e);
            if (attacker.power == 5)
                s.first = attacker;
        }
        if (purr_has_Watcher(&world, e))
            s.watcher = purr_get_Watcher(&world, e);
        if (purr_has_Sweeper(&world, e))
            s.sweeper = purr_get_Sweeper(&world, e);
        if (purr_has_Bell(&world, e)) {
            s.bell = purr_get_Bell(&world, e);
            s.bellAt = purr_get_Transform(&world, e);
        }
        if (purr_has_Echo(&world, e)) {
            s.echo = purr_get_Echo(&world, e);
            s.echoAt = purr_get_Transform(&world, e);
        }
    }
    return s;
}

PURR_TEST(identity_reach_others_each_call_reaches_the_other_entitys_own)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Attackers have run once count for nothing
    for (int i = 0; i < 4 && !(s.attackers == 2 && s.first.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_CHECK(s.attackers == 2 && s.first.ticks == 1 && s.enemies == 2);
    for (int k = 1; k <= 12; k++) {
        if (k > 1) {
            purr_world_tick(&world);
            s = look();
        }
        // The ticks the Attackers hit their targets, and the sweeps (each third tick)
        const int hits = (k + 1) / 2, hitsBefore = k / 2, sweeps = k / 3;
        PURR_CHECK(s.first.ticks == k && s.sweeper.swept == k);
        // `a.TakeDamage(5)` every other tick: 5 less its Armor of 1 taken off, and its own transform knocked up by it.
        // The sweeps move it along z and wear its Armor
        PURR_CHECK(s.a.hp == 100 - 4 * hits && s.a.hits == hits);
        // Each Enemy's own Rise, after the Attackers: the highest its place in the world has been, by Ground, which
        // others call too
        PURR_CHECK(s.a.peak == 4 * hits && s.b.peak == hits);
        PURR_CHECK(s.aAt.localPosition.x == 0 && s.aAt.localPosition.y == 4 * hits && s.aAt.localPosition.z == sweeps);
        PURR_CHECK(s.aArmor.value == 1 && s.aArmor.worn == sweeps);
        // `b` is the first Attacker's mark (IHittable.Hit, Enemy's: TakeDamage(2), all of it stopped by its Armor of
        // 2, a hit counted) every tick, and the second's target (3, 1 through) every other tick
        PURR_CHECK(s.b.hp == 50 - hits && s.b.hits == k + hits);
        PURR_CHECK(s.bAt.localPosition.x == 0 && s.bAt.localPosition.y == hits && s.bAt.localPosition.z == sweeps);
        PURR_CHECK(s.bArmor.value == 2 && s.bArmor.worn == sweeps);
        // The second Attacker's mark, the Barrel's Hit: 1 a tick, and moved by it along x
        PURR_CHECK(s.barrel.struck == k && s.barrelAt.localPosition.x == k && s.barrelAt.localPosition.y == 0);
        // Crate.Shove through a reference to a Crate: the Crate's own body moves it 2 along x; the Safe's override runs
        // the base's with 0 and moves it 2 / 4 along z
        PURR_CHECK(s.crate.shoved == k && s.crateAt.localPosition.x == 2 * k && s.crateAt.localPosition.z == 0);
        PURR_CHECK(s.safe.shoved == k && s.safeAt.localPosition.x == 0 && s.safeAt.localPosition.z == 0.5f * k);
        // The Sweeper, at its last sweep: the Enemies' heights as each row's Height read them, after its Mark
        const int last = 3 * sweeps, lastHits = (last + 1) / 2;
        PURR_CHECK(s.sweeper.heights == (sweeps == 0 ? 0 : 4 * lastHits + lastHits));
        // The Watcher, after the Attackers and the Sweeper: `a`'s height now and as the tick started, and its Guard,
        // a property that reads its Armor
        PURR_CHECK(s.watcher.height == 4 * hits && s.watcher.before == 4 * hitsBefore);
        PURR_CHECK(s.watcher.guard == 10 + sweeps);
        // ...and `a`'s place in the world, by Ground, which asks the World for it: Purr's `position` places a Transform
        // held with its entity, and a read through a reference is handed a copy
        PURR_CHECK(s.watcher.ground == 4 * hits);
        // Ring(3) rings the Bell (1 along x), whose Echo answers (10 along y), which rings the Bell, whose Echo answers:
        // each twice a tick, each moving its own transform, a call through a reference inside another
        PURR_CHECK(s.bell.rung == 2 * k && s.bellAt.localPosition.x == 2 * k && s.bellAt.localPosition.y == 0);
        PURR_CHECK(s.echo.answered == 2 * k && s.echoAt.localPosition.y == 20 * k && s.echoAt.localPosition.x == 0);
    }
    purr_world_free(&world);
}
