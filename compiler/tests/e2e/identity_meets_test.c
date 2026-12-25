// Where step 3b's forms (the game's data classes, statics and registries, tags and Unity's searches) meet step 3c's
// (.NET's collections, constructors, properties with code, chains, loops that wait), as the C# front end lowers them
// (compiler/csharp/tests/identity-meets, whose expected Purr this game is), run. A tick is a tenth of a second and
// each `age` counts them, so a stamp is the tick the code ran in. Three walkers of hp 1, 2 and 3: the two above 1
// give themselves the tag "Enemy" in Awake, and the third destroys itself in its fourth tick.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity WALKER[4], STALL, WATCH; // As the scene's Setup spawns them: the walkers of hp 1 to 3

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (uint32_t i = 1; i <= 3; i++) WALKER[i] = purr_entity_in_slot(&world.entities, i);
    STALL = purr_entity_in_slot(&world.entities, 4);
    WATCH = purr_entity_in_slot(&world.entities, 5);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Stall stall(void)
{
    return purr_get_Stall(&world, STALL);
}

static Watch watch(void)
{
    return purr_get_Watch(&world, WATCH);
}

static Walker walker(int hp)
{
    return purr_get_Walker(&world, WALKER[hp]);
}

// `new Order(3)` and `new Order(4, 1.5f)` of a class that is data: each constructor is a function that makes the
// value, and the field the first leaves has the value it is declared with (`time = 2f`). The values are kept in a
// Queue, taken from it every second tick into a List, which a chain counts.
PURR_TEST(identity_meets_a_data_class_is_made_by_its_constructor_and_kept_in_a_queue)
{
    start();
    PURR_REQUIRE(purr_has_Stall(&world, STALL) && purr_has_Watch(&world, WATCH) && purr_has_Walker(&world, WALKER[3]));
    ticks(1); // Three orders, of cost 3, 4 and 5
    PURR_CHECK(stall().age == 1 && stall().waiting == 12 && stall().paid == 0 && stall().big == 0);
    ticks(1); // The first is taken, after the loop over the queue: its time is the declared one
    PURR_CHECK(stall().waiting == 12 && stall().paid == 3 && stall().last.cost == 3 && stall().lastTime == 2.0f && stall().big == 0);
    ticks(1);
    PURR_CHECK(stall().waiting == 9 && stall().paid == 3);
    ticks(1); // The second, made with its time
    PURR_CHECK(stall().waiting == 9 && stall().paid == 7 && stall().last.cost == 4 && stall().lastTime == 1.5f && stall().big == 1);
    ticks(2);
    PURR_CHECK(stall().waiting == 5 && stall().paid == 12 && stall().last.cost == 5 && stall().lastTime == 2.0f && stall().big == 2);
    ticks(2); // The queue is empty: nothing is taken
    PURR_CHECK(stall().age == 8 && stall().waiting == 0 && stall().paid == 12 && stall().big == 2);
    purr_world_free(&world);
}

// A property that asks the entity's tag is handed the entity, and one that reads another class's static is handed
// that class's statics: the walkers of hp 2 and 3 have the tag from their first Update (Awake gave it), the first
// never; the stall is the one of its class from the start, and has been paid from its second tick, which the
// walkers' Update of that tick sees.
PURR_TEST(identity_meets_a_property_asks_a_tag_and_reads_a_static)
{
    start();
    ticks(1);
    PURR_CHECK(walker(1).enemyTicks == 0 && walker(2).enemyTicks == 1 && walker(3).enemyTicks == 1);
    PURR_CHECK(walker(1).served == 0 && walker(2).served == 0);
    ticks(1);
    PURR_CHECK(walker(1).enemyTicks == 0 && walker(2).enemyTicks == 2 && walker(1).served == 1 && walker(3).served == 1);
    ticks(2); // The third destroyed itself
    PURR_CHECK(!purr_entity_alive(&world.entities, WALKER[3]));
    ticks(4);
    PURR_CHECK(walker(1).age == 8 && walker(1).enemyTicks == 0 && walker(2).enemyTicks == 8 && walker(1).served == 7 && walker(2).served == 7);
    purr_world_free(&world);
}

// Unity's searches each tick: a chain from `FindObjectsOfType<Walker>()`, its `Length`, the first of a kind, a tag's
// objects counted, and the registry's `Count`, with three walkers and then with two.
PURR_TEST(identity_meets_a_search_starts_a_chain_and_a_registry_is_counted)
{
    start();
    PURR_CHECK(watch().age == 0 && watch().walkers == 0);
    ticks(1);
    Watch w = watch();
    PURR_CHECK(w.strong == 2 && w.walkers == 3 && w.tagged == 2 && w.registered == 3 && w.firstHp == 1);
    PURR_CHECK(purr_entity_equal(w.first, WALKER[1]));
    ticks(3);
    w = watch();
    PURR_CHECK(w.strong == 2 && w.walkers == 3 && w.tagged == 2 && w.registered == 3);
    ticks(1); // The walker of hp 3 is gone
    w = watch();
    PURR_CHECK(w.strong == 1 && w.walkers == 2 && w.tagged == 1 && w.registered == 2 && w.firstHp == 1);
    purr_world_free(&world);
}

// A loop over a tag's objects that waits goes over those that had the tag as it started (0.2 s in: the walkers of hp
// 2 and 3), one every 0.3 s: the second was destroyed meanwhile, and its Walker is `null` when the loop comes to it.
PURR_TEST(identity_meets_a_tags_loop_that_waits_goes_over_the_objects_it_started_with)
{
    start();
    ticks(2);
    PURR_CHECK(watch().swept == 0 && watch().sweptGone == 0);
    ticks(1);
    PURR_CHECK(watch().swept == 2 && watch().sweptGone == 0 && watch().sweptAt == 0);
    ticks(2);
    PURR_CHECK(watch().swept == 2 && watch().sweptGone == 0 && watch().sweptAt == 0);
    ticks(1);
    PURR_CHECK(watch().swept == 2 && watch().sweptGone == 1 && watch().sweptAt == 6);
    ticks(6);
    PURR_CHECK(watch().swept == 2 && watch().sweptGone == 1 && watch().sweptAt == 6);
    purr_world_free(&world);
}

// ...and so does a loop over a registry: the three walkers there were as Start ran, one every 0.3 s, the third gone
// when the loop comes to it.
PURR_TEST(identity_meets_a_registrys_loop_that_waits_goes_over_the_walkers_it_started_with)
{
    start();
    // Start's coroutine ran to its first `yield` as the scene was made
    PURR_CHECK(watch().heard == 1 && watch().heardGone == 0);
    ticks(3);
    PURR_CHECK(watch().heard == 1);
    ticks(1);
    PURR_CHECK(watch().heard == 3 && watch().heardGone == 0 && watch().heardAt == 0);
    ticks(2);
    PURR_CHECK(watch().heard == 3 && watch().heardGone == 0 && watch().heardAt == 0);
    ticks(1);
    PURR_CHECK(watch().heard == 3 && watch().heardGone == 1 && watch().heardAt == 7);
    ticks(5);
    PURR_CHECK(watch().heard == 3 && watch().heardGone == 1 && watch().heardAt == 7);
    purr_world_free(&world);
}
