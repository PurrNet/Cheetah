// C# events between simulated scripts, as the C# front end lowers them (compiler/csharp/tests/identity-events, whose
// expected Purr this game is): what a Unity developer's `enemy.Died += OnEnemyDied;` and `Died?.Invoke(this);` do,
// run tick by tick, and through a copy and a packed world as a snapshot and a rollback have them.
//
// The scene: a Combatant (10 hp), a Watcher that destroys itself at the end of the second tick, an Echo, and a
// TurnManager, whose Start subscribes to the Combatant's `Died`, in this order, its own `Tally`, the Watcher's `Seen`,
// the Echo's `Heard`, its own `OnEnemyDied`, and `Heard` again, then takes the last `Heard` off; and to `Hurt` and the
// static `Combatant.AnyDied` (its own `Counted` and the static `Record`). Each [Simulate] tick it hits the Combatant
// for 3 while it has hp: it dies in the fourth tick. Every number below is worked out by hand from the C#.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_event_log events;

static purr_entity ENEMY, WATCHER, ECHO, MANAGER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    ENEMY = purr_entity_in_slot(&world.entities, 1);
    WATCHER = purr_entity_in_slot(&world.entities, 2);
    ECHO = purr_entity_in_slot(&world.entities, 3);
    MANAGER = purr_entity_in_slot(&world.entities, 4);
}

static void stop(void)
{
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

// A tick, with what this machine hears of it: the shown lines its local handlers count
static void tick(void)
{
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

static void ticks(purr_world *w, int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static Combatant enemy(const purr_world *w) { return purr_get_Combatant(w, ENEMY); }
static TurnManager manager(const purr_world *w) { return purr_get_TurnManager(w, MANAGER); }

// The subscriptions the Combatant's `Died` keeps, as (who, which): which is the method, numbered in the files' order
// (Combatant.OnOwnDeath 1, TurnManager.Tally 2, Watcher.Seen 3, Echo.Heard 4, TurnManager.OnEnemyDied 5)
static bool died_list(const purr_world *w, const int32_t *which, const purr_entity *who, const int32_t count)
{
    const purr_list list = enemy(w).Died;
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const PurrHeard *heard = purr_list_at(list, i, sizeof *heard);
        if (heard == NULL || heard->which != which[i] || !purr_entity_equal(heard->who, who[i])) return false;
    }
    return true;
}

// A raise calls each method subscribed, inside it, in the order they were subscribed, for the object each was
// subscribed for: a destroyed one isn't called, a method taken off while it goes on is called (C# raises to the
// list as it was when the raise began), and the lines after it see what they changed.
PURR_TEST(identity_events_a_raise_calls_each_method_subscribed_in_order)
{
    start();
    PURR_REQUIRE(purr_has_Combatant(&world, ENEMY) && purr_has_Watcher(&world, WATCHER) && purr_has_Echo(&world, ECHO)
                 && purr_has_TurnManager(&world, MANAGER));
    tick();
    // Start's subscriptions: subscribed twice is twice, and `-=` took the last of the two off
    {
        const int32_t which[] = {2, 3, 4, 5};
        const purr_entity who[] = {MANAGER, WATCHER, ECHO, MANAGER};
        PURR_CHECK(died_list(&world, which, who, 4));
    }
    PURR_CHECK(purr_list_count(enemy(&world).Hurt) == 1 && purr_list_count(world.CombatantStatics.AnyDied) == 2);
    // The first hit: `Hurt` raised, handed 3, and the TurnManager's OnHurt ran inside it
    PURR_CHECK(enemy(&world).hp == 7 && manager(&world).hurt == 3);
    tick();
    PURR_CHECK(enemy(&world).hp == 4 && manager(&world).hurt == 6);
    PURR_CHECK(!purr_has_Watcher(&world, WATCHER));
    tick();
    // The third hit subscribed the Combatant's own OnOwnDeath at the end, and the `+=` took off the Watcher's
    // subscription, whose object is gone
    {
        const int32_t which[] = {2, 4, 5, 1};
        const purr_entity who[] = {MANAGER, ECHO, MANAGER, ENEMY};
        PURR_CHECK(died_list(&world, which, who, 4));
    }
    PURR_CHECK(enemy(&world).hp == 1 && world.TurnManagerStatics.Order == 0 && manager(&world).deaths == 0);
    tick();
    // The fourth hit: `Died?.Invoke(this)` called Tally (1), Heard (4), OnEnemyDied (2) and OnOwnDeath (9), which
    // OnEnemyDied took off while the raise went on; then `AnyDied?.Invoke(hits)` called Counted and Record (5)
    const Combatant dead = enemy(&world);
    PURR_CHECK(dead.hp == -2 && dead.hits == 4);
    PURR_CHECK(world.TurnManagerStatics.Order == 14295 && world.TurnManagerStatics.Recorded == 4);
    PURR_CHECK(dead.ownHeard == 1);
    // The line after the raises read what the methods they called changed
    PURR_CHECK(dead.seenAfter == 14295);
    const TurnManager m = manager(&world);
    PURR_CHECK(m.phase == 2 && m.deaths == 1 + 10 * 4 && m.hurt == 12);
    // Heard was handed the Combatant as it was at the raise, its hp already -2, and called though its object is off
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, ECHO));
    PURR_CHECK(purr_get_Echo(&world, ECHO).heard == 1 && purr_get_Echo(&world, ECHO).hpSeen == -2);
    {
        const int32_t which[] = {2, 4, 5};
        const purr_entity who[] = {MANAGER, ECHO, MANAGER};
        PURR_CHECK(died_list(&world, which, who, 3));
    }
    // ...and nothing after: the TurnManager hits only while there is hp
    for (int i = 0; i < 3; i++) tick();
    PURR_CHECK(world.TurnManagerStatics.Order == 14295 && enemy(&world).hp == -2 && manager(&world).deaths == 41);
    stop();
}

// A raise of an event the simulation's code subscribes to is a shown line as well: a HUD's plain C# subscriber hears
// each, handed what it was, as before. `Hurt` four times, handed 3, then `Died` and `AnyDied` as one run, handed the
// hits (4).
PURR_TEST(identity_events_plain_subscribers_hear_each_raise_as_a_shown_line)
{
    start();
    for (int t = 1; t <= 3; t++) {
        tick();
        PURR_CHECK(local.ShownHeard.played == t && local.ShownHeard.sum == 3 * t);
    }
    tick();
    PURR_CHECK(local.ShownHeard.played == 5 && local.ShownHeard.sum == 12 + 4 && local.ShownHeard.last == 4);
    tick();
    PURR_CHECK(local.ShownHeard.played == 5);
    stop();
}

// The subscriptions are the match's: a copy and a packed world taken in, made after the third tick (before the
// raise), go on as the world does, to the same hash and the same calls; and a rollback to the copy, run again, does
// the same.
PURR_TEST(identity_events_subscriptions_are_in_a_snapshot_a_packed_world_and_a_rollback)
{
    static purr_world copy, decoded, saved;
    start();
    for (int i = 0; i < 3; i++) tick();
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
    PURR_CHECK(purr_list_count(enemy(&decoded).Died) == 4 && purr_list_count(decoded.CombatantStatics.AnyDied) == 2);
    ticks(&world, 2);
    ticks(&copy, 2);
    ticks(&decoded, 2);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&copy) == after && purr_world_hash(&decoded) == after);
    PURR_CHECK(copy.TurnManagerStatics.Order == 14295 && decoded.TurnManagerStatics.Order == 14295);
    PURR_CHECK(enemy(&decoded).seenAfter == 14295 && purr_get_Echo(&decoded, ECHO).hpSeen == -2 && manager(&decoded).deaths == 41);
    // The rollback: back to the third tick, and the same two ticks again
    purr_world_copy(&world, &saved);
    PURR_CHECK(purr_world_hash(&world) == hash && world.TurnManagerStatics.Order == 0);
    ticks(&world, 2);
    PURR_CHECK(purr_world_hash(&world) == after && world.TurnManagerStatics.Order == 14295);
    purr_world_free(&saved);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    stop();
}
