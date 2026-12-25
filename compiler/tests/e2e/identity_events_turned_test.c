// C# events between simulated scripts where they meet objects and scripts turned off, as the C# front end lowers them
// (compiler/csharp/tests/identity-events-turned, whose expected Purr this game is), run tick by tick.
//
// The scene: a Bell that rings every tick, handing the tick; a Lamp that subscribes in its `OnEnable` and takes it off
// in its `OnDisable`; a Sleeper that subscribes in its `Awake` and turns its own script off there (`enabled = false`);
// and a Switcher that turns the Lamp's object off in its third tick and on in its sixth. A Glimmer on the Lamp's object
// counts its `Enabled` and takes one at its `Disabled`, heard through `IOnEnabled` and `IOnDisabled`. Every number
// below is worked out by hand from the C#.
#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity BELL, LAMP, SLEEPER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    BELL = purr_entity_in_slot(&world.entities, 1);
    LAMP = purr_entity_in_slot(&world.entities, 2);
    SLEEPER = purr_entity_in_slot(&world.entities, 3);
}

// The subscriptions the Bell's `Rang` keeps, as (who, which): Lamp.Count is 1, Sleeper.Count 2
static bool rang_list(const purr_entity *who, const int32_t *which, const int32_t count)
{
    const purr_list list = purr_get_Bell(&world, BELL).Rang;
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const PurrHeard *heard = purr_list_at(list, i, sizeof *heard);
        if (heard == NULL || heard->which != which[i] || !purr_entity_equal(heard->who, who[i])) return false;
    }
    return true;
}

// `OnEnable` and `OnDisable` run as the Lamp's object is turned, each copy with the `+=` or the `-=` its first copy has:
// off, it hears nothing; on again, it is subscribed again, now after the Sleeper
PURR_TEST(identity_events_a_subscription_in_on_enable_goes_as_the_object_is_turned_off_and_comes_back_on)
{
    start();
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Bell(&world, BELL) && purr_has_Lamp(&world, LAMP) && purr_has_Sleeper(&world, SLEEPER));
    {
        const purr_entity who[] = {LAMP, SLEEPER};
        const int32_t which[] = {1, 2};
        PURR_CHECK(rang_list(who, which, 2));
    }
    PURR_CHECK(purr_get_Lamp(&world, LAMP).heard == 1 && purr_get_Lamp(&world, LAMP).lastTick == 1);
    PURR_CHECK(purr_get_Glimmer(&world, LAMP).lit == 1); // `Enabled` as it is made on
    // The third tick rings before the Switcher turns the Lamp off, at that tick's end: it hears ticks 1 to 3
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Lamp(&world, LAMP).heard == 3 && purr_get_Lamp(&world, LAMP).lastTick == 3);
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, LAMP));
    PURR_CHECK(purr_get_Glimmer(&world, LAMP).lit == 0); // `Disabled` as it is turned off
    {
        const purr_entity who[] = {SLEEPER};
        const int32_t which[] = {2};
        PURR_CHECK(rang_list(who, which, 1));
    }
    // Ticks 4 to 6 ring with the Lamp off and not subscribed; the sixth turns it on at its end
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(purr_get_Lamp(&world, LAMP).heard == 3 && purr_get_Lamp(&world, LAMP).lastTick == 3);
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, LAMP));
    PURR_CHECK(purr_get_Glimmer(&world, LAMP).lit == 1); // `Enabled` again as it is turned on
    {
        const purr_entity who[] = {SLEEPER, LAMP};
        const int32_t which[] = {2, 1};
        PURR_CHECK(rang_list(who, which, 2));
    }
    // From the seventh it hears again
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Lamp(&world, LAMP).heard == 4 && purr_get_Lamp(&world, LAMP).lastTick == 7);
    purr_world_free(&world);
}

// A script whose `enabled` is false: its Update isn't run, and the Bell calls the method it subscribed every tick, as
// C# calls it
PURR_TEST(identity_events_a_script_turned_off_still_hears_its_events)
{
    start();
    for (int i = 0; i < 7; i++) purr_world_tick(&world);
    PURR_CHECK(purr_has_Sleeper_Disabled(&world, SLEEPER));
    PURR_CHECK(purr_get_Sleeper(&world, SLEEPER).updates == 0);
    PURR_CHECK(purr_get_Sleeper(&world, SLEEPER).heard == 7);
    PURR_CHECK(purr_get_Bell(&world, BELL).ticks == 7);
    purr_world_free(&world);
}
