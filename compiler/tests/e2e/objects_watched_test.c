#include "game.h"
#include "purr_test.h"

static purr_views views;

static Hero hero(const purr_world *w, const int id)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Hero(w, e) && purr_get_Hero(w, e).id == id) return purr_get_Hero(w, e);
    }
    PURR_CHECK(false);
    return (Hero){0};
}

PURR_TEST(objects_watched)
{
    static purr_world world, quiet, kept;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&quiet, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int tick = 0; tick < 14; tick++) {
        if (tick == 7) purr_world_copy(&kept, &world);
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        if (tick < 3) PURR_CHECK(hero(&world, 1).heard == 0); // The chest has the bag too now: nothing in it changed
    }
    // 1 to 6 by the chest's name, then a coin of 7, which its handler answers with 2 gold: another change
    const Hero first = hero(&world, 1), second = hero(&world, 2);
    PURR_CHECK(first.heard == 3 && first.was == 106067 && first.now == 606727);
    // Another object that has the same is no change
    PURR_CHECK(second.heard == 0);
    PURR_CHECK(second.purses == 2 && second.pairs == 3); // An object in a struct, and in an array of them
    PURR_CHECK(second.maybes == 96); // null, an object, null
    PURR_CHECK(world.Bank.heard == 1 && world.Bank.sum == 53); // 3 to 5: both heroes put one in, and then another object had the same
    // This machine is told the object as the match's handlers of the change left it: 2 gold, twice
    PURR_CHECK(local.Seen.bags == 3 && local.Seen.sum == 166262 && local.Seen.coins == 14);
    PURR_CHECK(local.Seen.vaults == 1 && local.Seen.vault == 35);
    // From a copy of the match it goes the same
    for (int tick = 7; tick < 14; tick++) purr_world_tick(&kept);
    PURR_CHECK(purr_world_hash(&kept) == purr_world_hash(&world));
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
    purr_world_free(&kept);
}

// A debugger's edit of the match: what its watched objects have now that they hadn't is heard
PURR_TEST(objects_watched_edited)
{
    static purr_world world, had;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int tick = 0; tick < 3; tick++) purr_world_tick(&world);
    purr_world_copy(&had, &world);
    for (int tick = 3; tick < 6; tick++) purr_world_tick(&world);
    purr_game_api.hear_changed(&world, &had, &events);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.bags == 1 && local.Seen.vaults == 0);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&had);
}
