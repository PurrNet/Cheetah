// Code kept in fields by simulated scripts, as the C# front end lowers it (compiler/csharp/tests/identity-code-fields,
// whose expected Purr this game is): an Action, a Func, an auto-property, a parameter, a local, a method's result, a
// field of a class of the game's data, each one value that says which method or lambda it holds; and a field and an
// auto-property `+=` adds to, each a list as an event's. Run tick by tick, and through a copy and a packed world as a
// snapshot and a rollback have them.
//
// The scene: a Hero (slot 1), a Helper (2), a Door (3), a Shop (4) and an Alarm (5). The Door's Start keeps Finish in
// `onDone`, `x => x * factor` (factor 3, kept with it) in `scale`, the Helper's Wave in `wave` and `() => ticks` in
// `Bonus`. Each tick the Door calls `onDone` at its second tick and empties it, adds scale(1), hands Later Count (the
// test before it is never true), calls what Pick gives (Finish at an even tick, Count at an odd one), calls `wave` (the
// Helper is destroyed at the Door's second tick: not called after), adds Rules.Twice(v => v + 1, 0) and Bonus(). Finish
// adds 100 to `done`, Count 1000. The Shop's upgrades keep `p => p.maxHealth += bonus` (bonus 20, kept with it),
// `p => p.speed *= 2f` and nothing; each tick it applies the next to the Hero. The Alarm's `onRing` has Count (its own,
// adding 1 to `rings`) and the Hero's Alert, its `Struck` the Hero's Hit and `n => rings += n * 10`; each tick it raises
// both, then at its second tick sets `onRing = Count` and at its third `Struck = null`. Every number below is worked out
// by hand from the C#.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity HERO, HELPER, DOOR, SHOP, ALARM;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    HERO = purr_entity_in_slot(&world.entities, 1);
    HELPER = purr_entity_in_slot(&world.entities, 2);
    DOOR = purr_entity_in_slot(&world.entities, 3);
    SHOP = purr_entity_in_slot(&world.entities, 4);
    ALARM = purr_entity_in_slot(&world.entities, 5);
}

static Door door(const purr_world *w) { return purr_get_Door(w, DOOR); }
static Hero hero(const purr_world *w) { return purr_get_Hero(w, HERO); }
static Alarm alarm(const purr_world *w) { return purr_get_Alarm(w, ALARM); }

// The Shop's upgrades: three, each with how many times it was taken and the code it keeps
static bool upgrades(const purr_world *w, const int32_t taken0, const int32_t taken1, const int32_t taken2)
{
    const purr_list list = purr_get_Shop(w, SHOP).upgrades;
    if (purr_list_count(list) != 3) return false;
    const Upgrade *first = purr_list_at(list, 0, sizeof *first);
    const Upgrade *second = purr_list_at(list, 1, sizeof *second);
    const Upgrade *third = purr_list_at(list, 2, sizeof *third);
    if (first == NULL || second == NULL || third == NULL) return false;
    // Vitality's lambda (1) keeps the bonus 20; Swiftness's (2) keeps nothing; Nothing keeps none (0)
    return first->apply.which == 1 && first->apply.bonus1 == 20.0f && purr_entity_equal(first->apply.who, SHOP)
           && second->apply.which == 2 && second->apply.bonus1 == 0.0f && third->apply.which == 0
           && first->timesTaken == taken0 && second->timesTaken == taken1 && third->timesTaken == taken2;
}

// The Alarm's lists, as which: `onRing` Count (1, the Alarm's) then Alert (2, the Hero's) until its second tick, Count
// alone after; `Struck` Hit (1, the Hero's) then the lambda (2, the Alarm's) until its third tick, nothing after
static bool alarm_lists(const purr_world *w, const int ringing, const int struck)
{
    const purr_list ring = alarm(w).onRing, strike = alarm(w).Struck;
    if (purr_list_count(ring) != ringing || purr_list_count(strike) != struck) return false;
    for (int32_t i = 0; i < ringing; i++) {
        const PurrHeard *heard = purr_list_at(ring, i, sizeof *heard);
        if (heard == NULL || heard->which != i + 1 || !purr_entity_equal(heard->who, i == 0 ? ALARM : HERO)) return false;
    }
    for (int32_t i = 0; i < struck; i++) {
        const PurrHeard *heard = purr_list_at(strike, i, sizeof *heard);
        if (heard == NULL || heard->which != i + 1 || !purr_entity_equal(heard->who, i == 0 ? HERO : ALARM)) return false;
    }
    return true;
}

// A call of code kept in a field calls the method or the lambda it holds, for the object it was set for, with what a
// lambda kept; null calls nothing; a destroyed object's method is not called; `+=` lists are raised in order, and
// `= M` and `= null` make them M alone and nothing.
PURR_TEST(identity_code_fields_a_call_runs_the_code_kept)
{
    start();
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Door(&world, DOOR) && purr_has_Shop(&world, SHOP) && purr_has_Alarm(&world, ALARM) && purr_has_Helper(&world, HELPER));
    // What the Door keeps: Finish (1) in `onDone`, the lambda (1) with factor 3 in `scale`, the Helper's Wave (1) in
    // `wave`, the lambda (1) in `Bonus`
    PURR_CHECK(door(&world).onDone.which == 1 && purr_entity_equal(door(&world).onDone.who, DOOR));
    PURR_CHECK(door(&world).scale.which == 1 && door(&world).scale.factor1 == 3);
    PURR_CHECK(door(&world).wave.which == 1 && purr_entity_equal(door(&world).wave.who, HELPER));
    PURR_CHECK(door(&world).Bonus.which == 1);
    // The first tick: 3 (scale), 1000 (Later's Count), 1000 (Pick's Count at an odd tick), 2 (Twice), 1 (Bonus)
    PURR_CHECK(door(&world).ticks == 1 && door(&world).done == 2006 && world.HelperStatics.waved == 1);
    // Vitality applied: 100 + 20
    PURR_CHECK(hero(&world).maxHealth == 120.0f && hero(&world).speed == 1.0f && upgrades(&world, 1, 0, 0));
    // onRing: Count, Alert; Struck(1): Hit, the lambda (10)
    PURR_CHECK(alarm(&world).rings == 11 && hero(&world).alerts == 1 && hero(&world).hits == 1);
    PURR_CHECK(alarm_lists(&world, 2, 2));
    purr_world_tick(&world);
    // The second: `onDone` (Finish, 100) then null, 3, 1000, Finish (even, 100), Wave, 2, 2; the Helper destroyed
    PURR_CHECK(door(&world).done == 3213 && door(&world).onDone.which == 0 && world.HelperStatics.waved == 2);
    PURR_CHECK(!purr_has_Helper(&world, HELPER));
    // Swiftness: 1 * 2
    PURR_CHECK(hero(&world).maxHealth == 120.0f && hero(&world).speed == 2.0f && upgrades(&world, 1, 1, 0));
    // onRing: 12, alerts 2; Struck(2): hits 3, rings 32; then `onRing = Count`
    PURR_CHECK(alarm(&world).rings == 32 && hero(&world).alerts == 2 && hero(&world).hits == 3);
    PURR_CHECK(alarm_lists(&world, 1, 2));
    purr_world_tick(&world);
    // The third: 3, 1000, Count (odd, 1000), no Wave (the Helper is gone), 2, 3
    PURR_CHECK(door(&world).done == 5221 && world.HelperStatics.waved == 2);
    // Nothing applied: its code is null
    PURR_CHECK(hero(&world).maxHealth == 120.0f && hero(&world).speed == 2.0f && upgrades(&world, 1, 1, 1));
    // onRing: Count alone (33, alerts still 2); Struck(3): hits 6, rings 63; then `Struck = null`
    PURR_CHECK(alarm(&world).rings == 63 && hero(&world).alerts == 2 && hero(&world).hits == 6);
    PURR_CHECK(alarm_lists(&world, 1, 0));
    purr_world_tick(&world);
    // The fourth: 3, 1000, Finish (even, 100), 2, 4; Vitality again: 140; onRing 64, Struck nothing
    PURR_CHECK(door(&world).done == 6330 && world.HelperStatics.waved == 2);
    PURR_CHECK(hero(&world).maxHealth == 140.0f && hero(&world).speed == 2.0f && upgrades(&world, 2, 1, 1));
    PURR_CHECK(alarm(&world).rings == 64 && hero(&world).hits == 6);
    purr_world_tick(&world);
    PURR_CHECK(hero(&world).speed == 4.0f && alarm(&world).rings == 65 && world.HelperStatics.waved == 2);
    purr_world_free(&world);
}

// What the fields keep is the match's: a copy and a packed world taken in, made after the first tick, go on as the
// world does, to the same hash and the same calls; and a rollback to the copy, run again, does the same.
PURR_TEST(identity_code_fields_what_they_keep_is_in_a_snapshot_a_packed_world_and_a_rollback)
{
    static purr_world copy, decoded, saved;
    start();
    purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    purr_world_copy(&saved, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == hash && purr_world_hash(&decoded) == hash);
    PURR_CHECK(door(&decoded).onDone.which == 1 && door(&decoded).scale.factor1 == 3 && upgrades(&decoded, 1, 0, 0));
    PURR_CHECK(alarm_lists(&decoded, 2, 2));
    purr_world_tick(&world);
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&copy) == after && purr_world_hash(&decoded) == after);
    PURR_CHECK(door(&copy).done == 3213 && door(&decoded).done == 3213 && decoded.HelperStatics.waved == 2);
    PURR_CHECK(hero(&decoded).speed == 2.0f && alarm(&decoded).rings == 32 && alarm_lists(&decoded, 1, 2));
    // The rollback: back to the first tick, and the second again
    purr_world_copy(&world, &saved);
    PURR_CHECK(purr_world_hash(&world) == hash && door(&world).done == 2006);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == after && door(&world).done == 3213);
    purr_world_free(&saved);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}
