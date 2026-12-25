// Coroutines that reach another entity, as the C# front end lowers them (compiler/csharp/tests/identity-coroutine-reach,
// whose expected Purr this game is), run: each is an async function that takes the World,
// so what it reaches of another entity it asks for again each time it goes on. A tick is a
// tenth of a second and `age` counts them, so a stamp is the tick the code ran in.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity FOE, DOOMED, BURNER; // As the scene's Setup spawns them

static void start(void)
{
    purr_world_init(&world, 0.1f);
    FOE = purr_entity_in_slot(&world.entities, 1);
    DOOMED = purr_entity_in_slot(&world.entities, 2);
    BURNER = purr_entity_in_slot(&world.entities, 3);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Burner burner(void)
{
    return purr_get_Burner(&world, BURNER);
}

static int hp(void)
{
    return purr_get_Foe(&world, FOE).hp;
}

// `target.hp -= 2;` after each WaitForSeconds(0.2f), and `target.TakeDamage(1);` a tick after the last.
PURR_TEST(identity_coroutine_reach_another_entity_is_changed_after_each_wait)
{
    start();
    PURR_REQUIRE(purr_has_Foe(&world, FOE) && purr_has_Foe(&world, DOOMED) && purr_has_Burner(&world, BURNER));
    ticks(1);
    PURR_CHECK(hp() == 100 && burner().burned == 0); // Nothing of the other entity before the first wait
    ticks(2); // Tick 2's Scorch took 10 inside its call; the first round goes on at the end of tick 3
    PURR_CHECK(hp() == 88 && burner().burned == 1);
    ticks(2);
    PURR_CHECK(hp() == 86 && burner().burned == 2);
    ticks(2);
    PURR_CHECK(hp() == 84 && burner().burned == 3);
    ticks(1); // `yield return null;` then the other's own method, handed the other's component to change
    PURR_CHECK(hp() == 83);
    ticks(8);
    PURR_CHECK(hp() == 83 && burner().burned == 3);
    purr_world_free(&world);
}

// A coroutine that changes another entity before its first `yield` does so inside the call that starts it, here a
// plain method's that reads the other entity itself; what it reads after the wait is the entity as it is then.
PURR_TEST(identity_coroutine_reach_what_comes_before_the_first_wait_runs_in_the_call)
{
    start();
    ticks(1);
    PURR_CHECK(hp() == 100 && burner().scorchedAt == 0);
    ticks(1); // Kindle in the second Update: `if (target.hp > 0) StartCoroutine(Scorch());`
    PURR_CHECK(hp() == 90 && burner().scorchedAt == 2 && burner().seen == 0);
    ticks(1); // Tasks go on in the order they started: Burn, of tick 1, took its 2 before Scorch read
    PURR_CHECK(burner().seen == 88);
    purr_world_free(&world);
}

// `yield return new WaitUntil(() => target.hp < 88);` is tested each tick against the other entity as it is then.
PURR_TEST(identity_coroutine_reach_a_wait_is_made_by_another_entitys_field)
{
    start();
    ticks(4);
    PURR_CHECK(hp() == 88 && burner().watchedAt == 0);
    ticks(1); // Burn's second round, earlier in the same pass
    PURR_CHECK(hp() == 86 && burner().watchedAt == 5);
    purr_world_free(&world);
}

// What a method reads of another entity where it starts a coroutine is a value the coroutine keeps.
PURR_TEST(identity_coroutine_reach_a_value_read_at_the_start_is_kept)
{
    start();
    ticks(5);
    PURR_CHECK(burner().kept == 0);
    ticks(1); // Share in the third Update read 90, before that tick's tasks; WaitForSeconds(0.3f)
    PURR_CHECK(burner().kept == 90 && burner().keptAt == 6);
    purr_world_free(&world);
}

// A reference a coroutine holds across its waits is its entity or nothing: the other destroys itself in its sixth
// Update, and the coroutine, going on at the end of that tick, finds `doomed != null` false.
PURR_TEST(identity_coroutine_reach_a_reference_names_nothing_once_its_entity_is_gone)
{
    start();
    ticks(5);
    PURR_CHECK(purr_entity_alive(&world.entities, DOOMED) && burner().goneAt == 0 && burner().lastSeen == 5);
    ticks(1);
    PURR_CHECK(!purr_entity_alive(&world.entities, DOOMED));
    PURR_CHECK(burner().goneAt == 6 && burner().lastSeen == 5);
    ticks(4);
    PURR_CHECK(burner().goneAt == 6 && burner().age == 10);
    PURR_CHECK(purr_entity_alive(&world.entities, FOE) && purr_get_Foe(&world, FOE).age == 10);
    purr_world_free(&world);
}
