// A UnityEvent's listeners added by simulated scripts, as the C# front end lowers them (compiler/csharp/tests/
// identity-events-unity, whose expected Purr this game is): what a Unity developer's `onDeath.AddListener(OnDied)`,
// `RemoveListener`, `RemoveAllListeners` and `onDeath.Invoke()` do, run tick by tick, and through a copy and a packed
// world as a snapshot and a rollback have them.
//
// The scene: a Health (2 hp) with a Chaser on its object, and a Keeper that watches the Health through a field. The
// Chaser's Start listens to its own object's `onDeath` with OnDied, which moves its transform up. The Keeper's Start
// adds to `onHit` Hit twice, Count, and a lambda that keeps a local (7), then `RemoveListener(Hit)`, which takes off
// both of Hit's places, as Unity's does, and adds Hit again; to `onChanged`, a UnityEvent<int, int>, Changed; and to
// `onDeath` GameOver, which takes every listener off `onHit`, and a lambda. Each [Simulate] tick the Health loses 1 hp
// and invokes `onHit` and `onChanged` (handed the hp left and 2), and `onDeath` at 0. The
// methods append a digit to the static `Keeper.order`: Count 4, Hit 2, OnDied 1, GameOver 5, the `onDeath` lambda 3.
// Every number below is worked out by hand from the C#.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_event_log events;

static purr_entity HEALTH, KEEPER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    events = (purr_event_log){0};
    HEALTH = purr_entity_in_slot(&world.entities, 1);
    KEEPER = purr_entity_in_slot(&world.entities, 2);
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

static Health health(const purr_world *w) { return purr_get_Health(w, HEALTH); }
static Keeper keeper(const purr_world *w) { return purr_get_Keeper(w, KEEPER); }

// The listeners `onHit` keeps, as which (Keeper.Hit 1, Keeper.Count 2, the lambda 3, with the 7 it keeps), each the
// Keeper's
static bool hit_list(const purr_world *w, const int32_t *which, const int32_t count)
{
    const purr_list list = health(w).onHit;
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const PurrHeard_Health_onHit *heard = purr_list_at(list, i, sizeof *heard);
        if (heard == NULL || heard->which != which[i] || !purr_entity_equal(heard->who, KEEPER)) return false;
        if (heard->bonus3 != (heard->which == 3 ? 7 : 0)) return false;
    }
    return true;
}

// The listeners `onDeath` keeps, as (who, which): Chaser.OnDied 1, Keeper.GameOver 2, the Keeper's lambda 3
static bool death_list(const purr_world *w, const int32_t *which, const purr_entity *who, const int32_t count)
{
    const purr_list list = health(w).onDeath;
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const PurrHeard *heard = purr_list_at(list, i, sizeof *heard);
        if (heard == NULL || heard->which != which[i] || !purr_entity_equal(heard->who, who[i])) return false;
    }
    return true;
}

// Invoke calls each listener the simulation's code added, inside it, in the order they were added, for the object each
// was added for; RemoveListener took off every place Hit had; RemoveAllListeners in a listener of `onDeath` empties
// `onHit`; and the line after the raise sees what the listeners changed.
PURR_TEST(identity_events_unity_invoke_calls_each_listener_added_in_order)
{
    start();
    PURR_REQUIRE(purr_has_Health(&world, HEALTH) && purr_has_Chaser(&world, HEALTH) && purr_has_Keeper(&world, KEEPER));
    tick();
    // The Starts' listeners: Hit's two places went with RemoveListener, and its third is after Count and the lambda
    {
        const int32_t which[] = {2, 3, 1};
        PURR_CHECK(hit_list(&world, which, 3));
    }
    {
        const int32_t which[] = {1, 2, 3};
        const purr_entity who[] = {HEALTH, KEEPER, KEEPER};
        PURR_CHECK(death_list(&world, which, who, 3));
    }
    // The first hit: `onHit` handed 1 called Count (4), the lambda (7 kept) and Hit (2), once each
    PURR_CHECK(health(&world).hp == 1 && world.KeeperStatics.order == 42);
    PURR_CHECK(keeper(&world).counted == 1 && keeper(&world).bonusTotal == 7 && keeper(&world).last == 1);
    PURR_CHECK(purr_get_Chaser(&world, HEALTH).died == 0);
    // `onChanged`, a UnityEvent<int, int>, handed the hp left and 2
    PURR_CHECK(keeper(&world).changed == 12);
    tick();
    // The second hit: `onHit` handed 0 (424 then 4242), then `onDeath`: OnDied (1), GameOver (5) and the lambda (3)
    PURR_CHECK(health(&world).hp == 0 && world.KeeperStatics.order == 4242153);
    PURR_CHECK(keeper(&world).counted == 2 && keeper(&world).bonusTotal == 14 && keeper(&world).last == 0);
    PURR_CHECK(health(&world).seenAfter == 4242153 && keeper(&world).changed == 1202);
    // OnDied moved its own object's transform, which the raise handed it
    const Transform moved = purr_get_Transform(&world, HEALTH);
    PURR_CHECK(purr_get_Chaser(&world, HEALTH).died == 1 && moved.localPosition.x == 0 && moved.localPosition.y == 1
               && moved.localPosition.z == 0);
    // GameOver's RemoveAllListeners took every listener off `onHit`; `onDeath` keeps its three
    PURR_CHECK(purr_list_count(health(&world).onHit) == 0);
    {
        const int32_t which[] = {1, 2, 3};
        const purr_entity who[] = {HEALTH, KEEPER, KEEPER};
        PURR_CHECK(death_list(&world, which, who, 3));
    }
    // ...and nothing after: the Health invokes only while it has hp
    for (int i = 0; i < 3; i++) tick();
    PURR_CHECK(world.KeeperStatics.order == 4242153 && keeper(&world).counted == 2 && purr_get_Chaser(&world, HEALTH).died == 1);
    stop();
}

// An Invoke of a UnityEvent the simulation's code listens to is a shown line as well: the HealthBar's plain listeners
// hear each, handed what it was. `onHit` and `onChanged` (one run) handed 1, then 0, and `onDeath` once.
PURR_TEST(identity_events_unity_plain_listeners_hear_each_invoke_as_a_shown_line)
{
    start();
    tick();
    PURR_CHECK(local.ShownHeard.hits == 1 && local.ShownHeard.left == 1 && local.ShownHeard.deaths == 0);
    tick();
    PURR_CHECK(local.ShownHeard.hits == 2 && local.ShownHeard.left == 0 && local.ShownHeard.deaths == 1);
    tick();
    PURR_CHECK(local.ShownHeard.hits == 2 && local.ShownHeard.deaths == 1);
    stop();
}

// The listeners are the match's: a copy and a packed world taken in, made after the first tick, go on as the world
// does, to the same hash and the same calls, the lambda's kept 7 with them; and a rollback to the copy, run again,
// does the same.
PURR_TEST(identity_events_unity_listeners_are_in_a_snapshot_a_packed_world_and_a_rollback)
{
    static purr_world copy, decoded, saved;
    start();
    tick();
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
    {
        const int32_t which[] = {2, 3, 1};
        PURR_CHECK(hit_list(&decoded, which, 3));
    }
    ticks(&world, 1);
    ticks(&copy, 1);
    ticks(&decoded, 1);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&copy) == after && purr_world_hash(&decoded) == after);
    PURR_CHECK(copy.KeeperStatics.order == 4242153 && decoded.KeeperStatics.order == 4242153);
    PURR_CHECK(keeper(&decoded).bonusTotal == 14 && health(&decoded).seenAfter == 4242153);
    PURR_CHECK(purr_list_count(health(&decoded).onHit) == 0);
    // The rollback: back to the first tick, and the second again
    purr_world_copy(&world, &saved);
    PURR_CHECK(purr_world_hash(&world) == hash && world.KeeperStatics.order == 42);
    ticks(&world, 1);
    PURR_CHECK(purr_world_hash(&world) == after && world.KeeperStatics.order == 4242153);
    purr_world_free(&saved);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    stop();
}
